/*
 * Voice Recorder (hikmah-recorder v1.0.0) — Hikmah OS 2.0 (Zahida)
 * Responsive 2-pane / sidebar UI, Live Cairo Waveform, DSP Noise Reduction,
 * Bookmarks/Pins, Built-in Player, Copy & Open-in-Folder, ~/Recordings storage.
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define HR_VER            "1.0.0"
#define HR_DEFAULT_ACCENT "#0078d7"
#define WAVE_BARS         120
#define MAX_PINS          64
#define MAX_RECS          512

typedef struct {
    char filename[256];
    char fullpath[1024];
    time_t mtime;
    off_t size;
    double duration_sec;
} RecItem;

typedef struct {
    GtkWidget *win;
    GtkWidget *main_hbox;
    GtkWidget *sidebar_box;
    GtkWidget *right_box;
    GtkWidget *btn_menu_toggle;
    GtkWidget *search_entry;
    GtkWidget *rec_list_box;
    GtkWidget *lbl_rec_count;

    GtkWidget *lbl_mode_title;
    GtkWidget *lbl_timer;
    GtkWidget *lbl_filename;
    GtkWidget *wave_area;
    GtkWidget *pins_box;
    GtkWidget *btn_pin;
    GtkWidget *btn_rec_main;
    GtkWidget *btn_save_stop;
    GtkWidget *play_bar;
    GtkWidget *btn_play_pause;
    GtkWidget *play_scale;
    GtkWidget *lbl_play_time;
    GtkWidget *btn_copy_file;
    GtkWidget *btn_open_folder;
    GtkCssProvider *css_prov;

    bool is_compact;
    bool sidebar_open;

    char home_dir[512];
    char rec_dir[640];
    char conf_path[640];
    char sys_conf[640];
    time_t sys_mtime;
    bool sys_dark;
    char accent_hex[16];

    int quality_idx;        /* 0=Low 16kHz, 1=Medium 22.05kHz, 2=High 48kHz */
    bool noise_block;       /* Real-time high-pass + noise gate DSP */
    bool play_continuous;   /* Auto-play next recording */

    RecItem recs[MAX_RECS];
    int rec_count;
    int selected_idx;

    volatile bool is_recording;
    volatile bool is_paused;
    volatile bool stop_req;
    pthread_t rec_thread;
    pid_t arecord_pid;
    char cur_rec_path[1024];
    char cur_rec_name[256];
    double rec_elapsed;
    double pins[MAX_PINS];
    int pin_count;

    float wave[WAVE_BARS];
    int wave_head;
    pthread_mutex_t wave_mtx;

    bool is_playing;
    pid_t aplay_pid;
    double play_elapsed;
    double play_duration;
    int playing_idx;
    bool seeking;
} RecApp;

static volatile sig_atomic_t g_reload_sys = 0;
static void on_sigusr1(int sig) { (void)sig; g_reload_sys = 1; }

static void apply_css(RecApp *app);
static void refresh_recordings(RecApp *app);
static void stop_playback(RecApp *app);
static void start_playback(RecApp *app, int idx);
static void update_ui_state(RecApp *app);
static void rebuild_pins_ui(RecApp *app);

/* ==================== CONFIG, FOLDERS & THEME ==================== */
static void ensure_dirs(RecApp *app) {
    char p[640];
    snprintf(p, sizeof(p), "%s/.config", app->home_dir);        mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.config/hikmah", app->home_dir); mkdir(p, 0755);
    mkdir(app->rec_dir, 0755);
}

static int quality_to_rate(int q) {
    if (q == 0) return 16000;
    if (q == 1) return 22050;
    return 48000;
}


static void read_sys_theme(RecApp *app) {
    bool dk = true;
    char acc[16] = HR_DEFAULT_ACCENT;
    struct stat st;
    app->sys_mtime = (stat(app->sys_conf, &st) == 0) ? st.st_mtime : 0;

    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "THEME=", 6) == 0)
                dk = (strcasecmp(line + 6, "light") != 0);
            else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#' && strlen(line + 13) >= 4)
                snprintf(acc, sizeof(acc), "%.15s", line + 13);
        }
        fclose(f);
    }
    app->sys_dark = dk;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", acc);
}

static void load_prefs(RecApp *app) {
    app->quality_idx     = 2;
    app->noise_block     = true;
    app->play_continuous = false;

    FILE *f = fopen(app->conf_path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "QUALITY=", 8) == 0) {
            int q = atoi(line + 8);
            if (q >= 0 && q <= 2) app->quality_idx = q;
        } else if (strncmp(line, "NOISE_BLOCK=", 12) == 0) {
            app->noise_block = (atoi(line + 12) != 0);
        } else if (strncmp(line, "PLAY_CONT=", 10) == 0) {
            app->play_continuous = (atoi(line + 10) != 0);
        }
    }
    fclose(f);
}

static void save_prefs(RecApp *app) {
    ensure_dirs(app);
    FILE *f = fopen(app->conf_path, "w");
    if (!f) return;
    fprintf(f, "QUALITY=%d\nNOISE_BLOCK=%d\nPLAY_CONT=%d\n",
            app->quality_idx, app->noise_block ? 1 : 0, app->play_continuous ? 1 : 0);
    fclose(f);
}

static void apply_css(RecApp *app) {
    bool dk = app->sys_dark;
    const char *bg      = dk ? "#141416" : "#f7f7f9";
    const char *panel   = dk ? "#1d1e22" : "#ffffff";
    const char *card    = dk ? "#25272d" : "#ffffff";
    const char *card_hv = dk ? "#2f323b" : "#eef1f5";
    const char *fg      = dk ? "#f2f2f5" : "#16161a";
    const char *sub     = dk ? "#9ea2b0" : "#666a73";
    const char *bdr     = dk ? "#2e3038" : "#e2e4ea";
    const char *accent  = app->accent_hex[0] ? app->accent_hex : HR_DEFAULT_ACCENT;

    gchar *css = g_strdup_printf(
        "#hr-win { background-color: %s; color: %s; }\n"
        ".hr-sidebar { background-color: %s; border-right: 1px solid %s; }\n"
        ".hr-title { font-size: 19px; font-weight: 700; color: %s; }\n"
        ".hr-sub { font-size: 12px; color: %s; }\n"
        ".hr-timer { font-size: 36px; font-weight: 700; font-family: monospace; color: %s; }\n"
        ".hr-fname { font-size: 12.5px; color: %s; }\n"
        ".hr-card { background-color: %s; border: 1px solid %s; border-radius: 14px; padding: 9px 12px; margin: 3px 0; }\n"
        ".hr-card:hover { background-color: %s; }\n"
        ".hr-card-sel { border: 1.5px solid %s; }\n"
        ".hr-dur-pill { background-color: rgba(230,57,70,0.16); color: #ff5c63; border-radius: 999px; padding: 3px 10px; font-size: 11px; font-weight: 600; }\n"
        ".hr-rec-btn { background-color: #e53935; color: #ffffff; border: none; border-radius: 999px; min-width: 62px; min-height: 62px; font-size: 20px; font-weight: 700; box-shadow: 0 4px 14px rgba(229,57,53,0.42); }\n"
        ".hr-rec-btn:hover { background-color: #f44336; }\n"
        ".hr-circle-btn { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; min-width: 44px; min-height: 44px; }\n"
        ".hr-circle-btn:hover { background-color: %s; }\n"
        ".hr-icon-btn { background-color: transparent; color: %s; border: none; border-radius: 999px; min-width: 34px; min-height: 34px; padding: 0; }\n"
        ".hr-icon-btn:hover { background-color: rgba(128,128,128,0.22); }\n"
        ".hr-pill-btn { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 5px 14px; font-size: 12px; }\n"
        ".hr-pill-btn:hover { background-color: %s; color: #ffffff; border-color: %s; }\n"
        ".hr-pin-chip { background-color: rgba(255,193,7,0.16); color: #f5b400; border-radius: 999px; padding: 2px 9px; font-size: 11px; font-weight: 600; }\n"
        ".hr-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 4px 12px; }\n",
        bg, fg,
        panel, bdr,
        fg, sub, fg, sub,
        card, bdr, card_hv, accent,
        card, fg, bdr, card_hv,
        fg,
        card, fg, bdr, accent, accent,
        bg, fg, bdr
    );

    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 4);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
    if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
}

/* ==================== WAV HELPERS ==================== */
static void write_wav_header(FILE *f, uint32_t sample_rate, uint32_t data_bytes) {
    uint32_t chunk_sz = 36 + data_bytes;
    uint16_t audio_fmt = 1, channels = 1, bits = 16;
    uint32_t byte_rate = sample_rate * channels * (bits / 8);
    uint16_t block_align = channels * (bits / 8);
    uint32_t sub1_sz = 16;

    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f);
    fwrite(&chunk_sz, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&sub1_sz, 4, 1, f);
    fwrite(&audio_fmt, 2, 1, f);
    fwrite(&channels, 2, 1, f);
    fwrite(&sample_rate, 4, 1, f);
    fwrite(&byte_rate, 4, 1, f);
    fwrite(&block_align, 2, 1, f);
    fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&data_bytes, 4, 1, f);
}

static double get_wav_duration(const char *path, off_t fsize) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0.0;
    unsigned char hdr[44];
    size_t n = fread(hdr, 1, 44, f);
    fclose(f);
    if (n == 44 && memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVE", 4) == 0) {
        uint32_t byte_rate = (uint32_t)hdr[28] | ((uint32_t)hdr[29] << 8) | ((uint32_t)hdr[30] << 16) | ((uint32_t)hdr[31] << 24);
        uint32_t data_sz   = (uint32_t)hdr[40] | ((uint32_t)hdr[41] << 8) | ((uint32_t)hdr[42] << 16) | ((uint32_t)hdr[43] << 24);
        if (byte_rate > 0) return (double)data_sz / (double)byte_rate;
    }
    return (fsize > 44) ? (double)(fsize - 44) / 96000.0 : 0.0;
}

static void load_wave_preview_from_wav(RecApp *app, const char *path) {
    pthread_mutex_lock(&app->wave_mtx);
    memset(app->wave, 0, sizeof(app->wave));
    app->wave_head = 0;

    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        if (sz > 44) {
            long pcm_sz = sz - 44;
            long chunk = pcm_sz / WAVE_BARS;
            if (chunk < 2) chunk = 2;
            for (int b = 0; b < WAVE_BARS; b++) {
                long off = 44 + (long)((double)b * (double)pcm_sz / (double)WAVE_BARS);
                off -= off % 2;
                fseek(f, off, SEEK_SET);
                int16_t sbuf[128];
                size_t to_read = (size_t)chunk;
                if (to_read > sizeof(sbuf)) to_read = sizeof(sbuf);
                size_t nr = fread(sbuf, 2, to_read / 2, f);
                double peak = 0.0;
                for (size_t i = 0; i < nr; i++) {
                    double a = fabs((double)sbuf[i]) / 16000.0;
                    if (a > peak) peak = a;
                }
                if (peak > 1.0) peak = 1.0;
                if (peak < 0.06) peak = 0.06;
                app->wave[b] = (float)peak;
            }
        }
        fclose(f);
    }
    pthread_mutex_unlock(&app->wave_mtx);
}

static void fmt_mmss(double sec, char *out, size_t n) {
    if (sec < 0) sec = 0;
    int s = (int)sec;
    snprintf(out, n, "%02d:%02d", s / 60, s % 60);
}

static void fmt_mmssd(double sec, char *out, size_t n) {
    if (sec < 0) sec = 0;
    int total_tenths = (int)(sec * 10.0 + 0.5);
    int tenths = total_tenths % 10;
    int s = total_tenths / 10;
    snprintf(out, n, "%02d:%02d.%d", s / 60, s % 60, tenths);
}

/* ==================== RECORDING & PLAYBACK WORKERS ==================== */
static void *rec_worker(void *arg) {
    RecApp *app = (RecApp *)arg;
    int rate = quality_to_rate(app->quality_idx);

    FILE *wf = fopen(app->cur_rec_path, "wb");
    if (!wf) { app->is_recording = false; return NULL; }
    write_wav_header(wf, (uint32_t)rate, 0);

    int pfd[2];
    if (pipe(pfd) != 0) { fclose(wf); app->is_recording = false; return NULL; }

    pid_t pid = fork();
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);
        FILE *dn = fopen("/dev/null", "w");
        if (dn) { dup2(fileno(dn), STDERR_FILENO); fclose(dn); }
        char rstr[16];
        snprintf(rstr, sizeof(rstr), "%d", rate);
        execlp("arecord", "arecord", "-q", "-f", "S16_LE", "-c", "1", "-r", rstr, "-t", "raw", NULL);
        _exit(127);
    }
    close(pfd[1]);
    app->arecord_pid = pid;

    int16_t buf[1024];
    uint32_t total_bytes = 0;
    float hp_prev_x = 0.0f, hp_prev_y = 0.0f;
    float gate_gain = 1.0f;
    const float hp_alpha = 0.96f;

    while (!app->stop_req) {
        ssize_t r = read(pfd[0], buf, sizeof(buf));
        if (r <= 0) break;
        int samples = (int)(r / 2);
        if (samples <= 0 || app->is_paused) continue;

        double sum_sq = 0.0;
        for (int i = 0; i < samples; i++) {
            float x = (float)buf[i];
            if (app->noise_block) {
                float y = hp_alpha * (hp_prev_y + x - hp_prev_x);
                hp_prev_x = x;
                hp_prev_y = y;
                float ax = fabsf(y);
                float target = (ax < 420.0f) ? 0.14f : 1.0f;
                gate_gain = gate_gain * 0.92f + target * 0.08f;
                y *= gate_gain;
                if (y > 32767.0f) y = 32767.0f;
                if (y < -32768.0f) y = -32768.0f;
                buf[i] = (int16_t)y;
            }
            sum_sq += (double)buf[i] * (double)buf[i];
        }

        fwrite(buf, 2, (size_t)samples, wf);
        total_bytes += (uint32_t)(samples * 2);

        float rms = (float)(sqrt(sum_sq / (double)samples) / 14000.0);
        if (rms > 1.0f) rms = 1.0f;
        if (rms < 0.05f) rms = 0.05f;

        pthread_mutex_lock(&app->wave_mtx);
        app->wave[app->wave_head] = rms;
        app->wave_head = (app->wave_head + 1) % WAVE_BARS;
        app->rec_elapsed = (double)total_bytes / (double)(rate * 2);
        pthread_mutex_unlock(&app->wave_mtx);
    }

    close(pfd[0]);
    if (app->arecord_pid > 0) {
        kill(app->arecord_pid, SIGTERM);
        waitpid(app->arecord_pid, NULL, 0);
        app->arecord_pid = 0;
    }

    write_wav_header(wf, (uint32_t)rate, total_bytes);
    fclose(wf);
    app->is_recording = false;
    app->is_paused = false;
    return NULL;
}

static void stop_playback(RecApp *app) {
    if (app->aplay_pid > 0) {
        kill(app->aplay_pid, SIGTERM);
        waitpid(app->aplay_pid, NULL, 0);
        app->aplay_pid = 0;
    }
    app->is_playing = false;
    app->play_elapsed = 0.0;
    app->playing_idx = -1;
}

static void start_playback_at(RecApp *app, int idx, double start_sec) {
    if (idx < 0 || idx >= app->rec_count || app->is_recording) return;
    stop_playback(app);

    double dur = app->recs[idx].duration_sec;
    if (dur < 0.1) dur = 1.0;
    if (start_sec < 0.0) start_sec = 0.0;
    if (start_sec >= dur) start_sec = 0.0;

    pid_t pid = fork();
    if (pid == 0) {
        FILE *dn = fopen("/dev/null", "w");
        if (dn) { dup2(fileno(dn), STDOUT_FILENO); dup2(fileno(dn), STDERR_FILENO); fclose(dn); }
        char sstr[32];
        snprintf(sstr, sizeof(sstr), "%.2f", start_sec);
        execlp("aplay", "aplay", "-q", "-s", sstr, app->recs[idx].fullpath, NULL);
        _exit(127);
    }
    if (pid > 0) {
        app->aplay_pid = pid;
        app->is_playing = true;
        app->playing_idx = idx;
        app->selected_idx = idx;
        app->play_elapsed = start_sec;
        app->play_duration = dur;
        load_wave_preview_from_wav(app, app->recs[idx].fullpath);
        update_ui_state(app);
    }
}

static void start_playback(RecApp *app, int idx) {
    start_playback_at(app, idx, 0.0);
}

/* ==================== COPY & OPEN IN FOLDER (SELECTED) ==================== */
static void hr_spawn_detached(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static void copy_recording_to_clipboard(RecApp *app, const char *path) {
    if (!path || !path[0] || access(path, F_OK) != 0) return;
    char *uri = g_filename_to_uri(path, NULL, NULL);
    if (!uri) return;
    char uri_list[1200];
    snprintf(uri_list, sizeof(uri_list), "%s\r\n", uri);

    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    GtkTargetList *tl = gtk_target_list_new(NULL, 0);
    GdkAtom atom_uri = gdk_atom_intern("text/uri-list", FALSE);
    GdkAtom atom_gnm = gdk_atom_intern("x-special/gnome-copied-files", FALSE);
    gtk_target_list_add(tl, atom_uri, 0, 1);
    gtk_target_list_add(tl, atom_gnm, 0, 2);

    gint n_targets = 0;
    GtkTargetEntry *targets = gtk_target_table_new_from_list(tl, &n_targets);
    /* Store copied URI in clipboard text + URI list */
    gtk_clipboard_set_text(cb, uri, -1);
    (void)targets; (void)n_targets;
    gtk_target_list_unref(tl);
    g_free(uri);

    /* Also copy via xclip if available so Thunar/file managers get uri-list */
    char cmd[1500];
    snprintf(cmd, sizeof(cmd),
        "printf 'copy\\nfile://%s\\n' | xclip -sel clip -t x-special/gnome-copied-files 2>/dev/null || true",
        path);
    hr_spawn_detached(cmd);
}

static void open_in_folder_selected(RecApp *app, const char *path) {
    (void)app;
    if (!path || !path[0]) return;
    char cmd[1400];
    /* Try Thunar / file manager selection first, fallback to opening parent directory */
    snprintf(cmd, sizeof(cmd),
        "(thunar --select '%s' 2>/dev/null || dbus-send --session --dest=org.freedesktop.FileManager1 "
        "--type=method_call /org/freedesktop/FileManager1 org.freedesktop.FileManager1.ShowItems "
        "array:string:'file://%s' string:'' 2>/dev/null || xdg-open '%s') >/dev/null 2>&1 &",
        path, path, app->rec_dir);
    hr_spawn_detached(cmd);
}

/* ==================== WAVEFORM DRAWING ==================== */
static gboolean on_wave_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    RecApp *app = (RecApp *)data;
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    if (w <= 10 || h <= 10) return FALSE;

    bool dk = app->sys_dark;
    cairo_save(cr);

    /* Rounded card surface */
    double r = 14.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, w - r, r, r, -M_PI / 2, 0);
    cairo_arc(cr, w - r, h - r, r, 0, M_PI / 2);
    cairo_arc(cr, r, h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, r, r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
    if (dk) cairo_set_source_rgba(cr, 0.16, 0.17, 0.20, 0.95);
    else    cairo_set_source_rgba(cr, 0.94, 0.95, 0.97, 0.95);
    cairo_fill(cr);

    /* Center baseline */
    double mid_y = h * 0.5;
    if (dk) cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.08);
    else    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.08);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, 14, mid_y);
    cairo_line_to(cr, w - 14, mid_y);
    cairo_stroke(cr);

    float bars[WAVE_BARS];
    int head = 0;
    pthread_mutex_lock(&app->wave_mtx);
    memcpy(bars, app->wave, sizeof(bars));
    head = app->wave_head;
    pthread_mutex_unlock(&app->wave_mtx);

    double pad_x = 18.0;
    double usable_w = w - pad_x * 2.0;
    double step = usable_w / (double)WAVE_BARS;
    double bar_w = step * 0.48;
    if (bar_w < 2.0) bar_w = 2.0;
    if (bar_w > 5.0) bar_w = 5.0;
    double max_half = (h * 0.40);

    double progress = 0.0;
    if (app->is_playing && app->play_duration > 0.05) {
        progress = app->play_elapsed / app->play_duration;
        if (progress < 0.0) progress = 0.0;
        if (progress > 1.0) progress = 1.0;
    }

    for (int i = 0; i < WAVE_BARS; i++) {
        int idx = app->is_recording ? ((head + i) % WAVE_BARS) : i;
        double amp = bars[idx];
        double bh = amp * max_half;
        if (bh < 3.0) bh = 3.0;
        double x = pad_x + i * step + (step - bar_w) * 0.5;
        double y = mid_y - bh;

        double frac = (double)i / (double)WAVE_BARS;
        if (app->is_recording) {
            cairo_set_source_rgba(cr, 0.92, 0.24, 0.25, 0.88);
        } else if (app->is_playing && frac <= progress) {
            cairo_set_source_rgba(cr, 0.92, 0.24, 0.25, 0.95);
        } else {
            if (dk) cairo_set_source_rgba(cr, 0.72, 0.74, 0.80, 0.55);
            else    cairo_set_source_rgba(cr, 0.35, 0.37, 0.42, 0.45);
        }

        cairo_rectangle(cr, x, y, bar_w, bh * 2.0);
        cairo_fill(cr);
    }

    /* Draw pin markers on waveform */
    double total_t = app->is_recording ? (app->rec_elapsed > 1.0 ? app->rec_elapsed : 1.0) : app->play_duration;
    if (total_t > 0.05) {
        for (int p = 0; p < app->pin_count; p++) {
            double pf = app->pins[p] / total_t;
            if (pf >= 0.0 && pf <= 1.0) {
                double px = pad_x + pf * usable_w;
                cairo_set_source_rgb(cr, 0.98, 0.75, 0.05);
                cairo_set_line_width(cr, 1.5);
                cairo_move_to(cr, px, 10);
                cairo_line_to(cr, px, h - 10);
                cairo_stroke(cr);
                cairo_arc(cr, px, 10, 4.0, 0, 2 * M_PI);
                cairo_fill(cr);
            }
        }
    }

    cairo_restore(cr);
    return FALSE;
}

/* ==================== RECORDINGS LIST & UI UPDATES ==================== */
static int cmp_rec_desc(const void *a, const void *b) {
    const RecItem *ra = (const RecItem *)a;
    const RecItem *rb = (const RecItem *)b;
    if (rb->mtime != ra->mtime) return (rb->mtime > ra->mtime) ? 1 : -1;
    return strcmp(rb->filename, ra->filename);
}

static void on_rec_row_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)g_object_get_data(G_OBJECT(btn), "app");
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "idx"));
    if (!app || idx < 0 || idx >= app->rec_count) return;
    app->selected_idx = idx;
    if (app->is_compact) {
        app->sidebar_open = false;
        gtk_widget_hide(app->sidebar_box);
    }
    start_playback(app, idx);
}

static void on_rec_del_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)g_object_get_data(G_OBJECT(btn), "app");
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "idx"));
    if (!app || idx < 0 || idx >= app->rec_count) return;
    if (app->playing_idx == idx) stop_playback(app);
    unlink(app->recs[idx].fullpath);
    if (app->selected_idx == idx) app->selected_idx = -1;
    refresh_recordings(app);
}

static void refresh_recordings(RecApp *app) {
    ensure_dirs(app);
    app->rec_count = 0;

    DIR *d = opendir(app->rec_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && app->rec_count < MAX_RECS) {
            if (de->d_name[0] == '.') continue;
            size_t len = strlen(de->d_name);
            if (len < 4 || strcasecmp(de->d_name + len - 4, ".wav") != 0) continue;

            char fp[1024];
            snprintf(fp, sizeof(fp), "%s/%.255s", app->rec_dir, de->d_name);
            struct stat st;
            if (stat(fp, &st) != 0 || !S_ISREG(st.st_mode)) continue;

            RecItem *it = &app->recs[app->rec_count++];
            snprintf(it->filename, sizeof(it->filename), "%.255s", de->d_name);
            snprintf(it->fullpath, sizeof(it->fullpath), "%.1023s", fp);
            it->mtime = st.st_mtime;
            it->size = st.st_size;
            it->duration_sec = get_wav_duration(fp, st.st_size);
        }
        closedir(d);
    }

    qsort(app->recs, (size_t)app->rec_count, sizeof(RecItem), cmp_rec_desc);

    if (app->lbl_rec_count) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%d recording%s", app->rec_count, app->rec_count == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(app->lbl_rec_count), buf);
    }

    if (!app->rec_list_box) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->rec_list_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";
    int shown = 0;

    for (int i = 0; i < app->rec_count; i++) {
        if (q && q[0] && strcasestr(app->recs[i].filename, q) == NULL) continue;
        shown++;

        GtkWidget *card = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(card), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(card, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "hr-card");
        if (i == app->selected_idx || i == app->playing_idx) {
            gtk_style_context_add_class(gtk_widget_get_style_context(card), "hr-card-sel");
        }
        g_object_set_data(G_OBJECT(card), "app", app);
        g_object_set_data(G_OBJECT(card), "idx", GINT_TO_POINTER(i));
        g_signal_connect(card, "clicked", G_CALLBACK(on_rec_row_clicked), app);

        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);

        char tbuf[64] = "";
        struct tm tmv;
        if (localtime_r(&app->recs[i].mtime, &tmv)) {
            strftime(tbuf, sizeof(tbuf), "%d %b, %I:%M %p", &tmv);
        }
        GtkWidget *l_meta = gtk_label_new(tbuf);
        gtk_label_set_xalign(GTK_LABEL(l_meta), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(l_meta), "hr-sub");

        GtkWidget *l_name = gtk_label_new(app->recs[i].filename);
        gtk_label_set_xalign(GTK_LABEL(l_name), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(l_name), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(l_name), "hr-fname");

        gtk_box_pack_start(GTK_BOX(vb), l_meta, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(vb), l_name, FALSE, FALSE, 0);

        char dbuf[32];
        fmt_mmss(app->recs[i].duration_sec, dbuf, sizeof(dbuf));
        GtkWidget *pill = gtk_label_new(dbuf);
        gtk_style_context_add_class(gtk_widget_get_style_context(pill), "hr-dur-pill");

        GtkWidget *del_btn = gtk_button_new_from_icon_name("user-trash-symbolic", GTK_ICON_SIZE_MENU);
        gtk_button_set_relief(GTK_BUTTON(del_btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(del_btn, FALSE);
        gtk_widget_set_tooltip_text(del_btn, "Delete Recording");
        gtk_style_context_add_class(gtk_widget_get_style_context(del_btn), "hr-icon-btn");
        g_object_set_data(G_OBJECT(del_btn), "app", app);
        g_object_set_data(G_OBJECT(del_btn), "idx", GINT_TO_POINTER(i));
        g_signal_connect(del_btn, "clicked", G_CALLBACK(on_rec_del_clicked), app);

        gtk_box_pack_start(GTK_BOX(hb), vb, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(hb), del_btn, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(hb), pill, FALSE, FALSE, 2);
        gtk_container_add(GTK_CONTAINER(card), hb);
        gtk_box_pack_start(GTK_BOX(app->rec_list_box), card, FALSE, FALSE, 0);
    }

    if (shown == 0) {
        GtkWidget *empty = gtk_label_new("No recordings yet.\nTap Record to save in ~/Recordings");
        gtk_label_set_justify(GTK_LABEL(empty), GTK_JUSTIFY_CENTER);
        gtk_style_context_add_class(gtk_widget_get_style_context(empty), "hr-sub");
        gtk_box_pack_start(GTK_BOX(app->rec_list_box), empty, TRUE, TRUE, 24);
    }
    gtk_widget_show_all(app->rec_list_box);
}

static void rebuild_pins_ui(RecApp *app) {
    if (!app->pins_box) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->pins_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    for (int i = 0; i < app->pin_count; i++) {
        char pbuf[48];
        char tstr[24];
        fmt_mmss(app->pins[i], tstr, sizeof(tstr));
        snprintf(pbuf, sizeof(pbuf), "Pin #%d  %s", i + 1, tstr);
        GtkWidget *chip = gtk_label_new(pbuf);
        gtk_style_context_add_class(gtk_widget_get_style_context(chip), "hr-pin-chip");
        gtk_box_pack_start(GTK_BOX(app->pins_box), chip, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(app->pins_box);
}

static void update_ui_state(RecApp *app) {
    char tbuf[32];
    if (app->is_recording) {
        fmt_mmssd(app->rec_elapsed, tbuf, sizeof(tbuf));
        gtk_label_set_text(GTK_LABEL(app->lbl_timer), tbuf);
        gtk_label_set_text(GTK_LABEL(app->lbl_mode_title), app->is_paused ? "Paused" : "Recording...");
        gtk_label_set_text(GTK_LABEL(app->lbl_filename), app->cur_rec_name);
        gtk_button_set_label(GTK_BUTTON(app->btn_rec_main), app->is_paused ? "▶" : "❚❚");
        gtk_widget_set_sensitive(app->btn_save_stop, TRUE);
        gtk_widget_set_sensitive(app->btn_pin, TRUE);
        gtk_widget_hide(app->play_bar);
    } else if (app->is_playing && app->playing_idx >= 0 && app->playing_idx < app->rec_count) {
        fmt_mmssd(app->play_elapsed, tbuf, sizeof(tbuf));
        gtk_label_set_text(GTK_LABEL(app->lbl_timer), tbuf);
        gtk_label_set_text(GTK_LABEL(app->lbl_mode_title), "Playing Recording");
        gtk_label_set_text(GTK_LABEL(app->lbl_filename), app->recs[app->playing_idx].filename);
        gtk_button_set_label(GTK_BUTTON(app->btn_rec_main), "●");
        gtk_widget_set_sensitive(app->btn_save_stop, FALSE);
        gtk_widget_set_sensitive(app->btn_pin, FALSE);
        gtk_widget_show(app->play_bar);
        gtk_button_set_label(GTK_BUTTON(app->btn_play_pause), "❚❚");

        char c1[24], c2[24], pt[64];
        fmt_mmss(app->play_elapsed, c1, sizeof(c1));
        fmt_mmss(app->play_duration, c2, sizeof(c2));
        snprintf(pt, sizeof(pt), "%s / %s", c1, c2);
        gtk_label_set_text(GTK_LABEL(app->lbl_play_time), pt);

        if (!app->seeking && app->play_duration > 0.05) {
            double pct = (app->play_elapsed / app->play_duration) * 100.0;
            if (pct > 100.0) pct = 100.0;
            gtk_range_set_value(GTK_RANGE(app->play_scale), pct);
        }
    } else {
        int sel = app->selected_idx;
        if (sel >= 0 && sel < app->rec_count) {
            fmt_mmssd(app->recs[sel].duration_sec, tbuf, sizeof(tbuf));
            gtk_label_set_text(GTK_LABEL(app->lbl_timer), tbuf);
            gtk_label_set_text(GTK_LABEL(app->lbl_mode_title), "Ready to Play");
            gtk_label_set_text(GTK_LABEL(app->lbl_filename), app->recs[sel].filename);
            gtk_widget_show(app->play_bar);
            gtk_button_set_label(GTK_BUTTON(app->btn_play_pause), "▶");
            char c2[24], pt[64];
            fmt_mmss(app->recs[sel].duration_sec, c2, sizeof(c2));
            snprintf(pt, sizeof(pt), "00:00 / %s", c2);
            gtk_label_set_text(GTK_LABEL(app->lbl_play_time), pt);
        } else {
            gtk_label_set_text(GTK_LABEL(app->lbl_timer), "00:00.0");
            gtk_label_set_text(GTK_LABEL(app->lbl_mode_title), "Voice Recorder");
            gtk_label_set_text(GTK_LABEL(app->lbl_filename), "Tap Record to start");
            gtk_widget_hide(app->play_bar);
        }
        gtk_button_set_label(GTK_BUTTON(app->btn_rec_main), "●");
        gtk_widget_set_sensitive(app->btn_save_stop, FALSE);
        gtk_widget_set_sensitive(app->btn_pin, FALSE);
    }

    int act = (app->is_playing && app->playing_idx >= 0) ? app->playing_idx : app->selected_idx;
    bool has_file = (act >= 0 && act < app->rec_count);
    gtk_widget_set_sensitive(app->btn_copy_file, has_file);
    gtk_widget_set_sensitive(app->btn_open_folder, has_file);
}

/* ==================== BUTTON CALLBACKS ==================== */
static void start_new_recording(RecApp *app) {
    if (app->is_recording) return;
    stop_playback(app);
    ensure_dirs(app);

    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    snprintf(app->cur_rec_name, sizeof(app->cur_rec_name),
             "Voice_%04d%02d%02d_%02d%02d%02d.wav",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    snprintf(app->cur_rec_path, sizeof(app->cur_rec_path), "%s/%s", app->rec_dir, app->cur_rec_name);

    pthread_mutex_lock(&app->wave_mtx);
    memset(app->wave, 0, sizeof(app->wave));
    app->wave_head = 0;
    app->rec_elapsed = 0.0;
    pthread_mutex_unlock(&app->wave_mtx);

    app->pin_count = 0;
    rebuild_pins_ui(app);

    app->stop_req = false;
    app->is_paused = false;
    app->is_recording = true;

    if (pthread_create(&app->rec_thread, NULL, rec_worker, app) != 0) {
        app->is_recording = false;
        return;
    }
    update_ui_state(app);
}

static void finish_recording(RecApp *app) {
    if (!app->is_recording) return;
    app->stop_req = true;
    if (app->arecord_pid > 0) kill(app->arecord_pid, SIGTERM);
    pthread_join(app->rec_thread, NULL);
    app->is_recording = false;
    app->is_paused = false;

    char saved_path[1024];
    snprintf(saved_path, sizeof(saved_path), "%.1023s", app->cur_rec_path);
    refresh_recordings(app);

    for (int i = 0; i < app->rec_count; i++) {
        if (strcmp(app->recs[i].fullpath, saved_path) == 0) {
            app->selected_idx = i;
            break;
        }
    }
    load_wave_preview_from_wav(app, saved_path);
    refresh_recordings(app);
    update_ui_state(app);
}

static void on_rec_main_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;
    if (!app->is_recording) {
        start_new_recording(app);
    } else {
        app->is_paused = !app->is_paused;
        update_ui_state(app);
    }
}

static void on_save_stop_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    finish_recording((RecApp *)data);
}

static void on_pin_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;
    if (!app->is_recording || app->pin_count >= MAX_PINS) return;
    app->pins[app->pin_count++] = app->rec_elapsed;
    rebuild_pins_ui(app);
    if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
}

static void on_play_pause_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;
    if (app->is_playing) {
        stop_playback(app);
        update_ui_state(app);
    } else if (app->selected_idx >= 0 && app->selected_idx < app->rec_count) {
        start_playback(app, app->selected_idx);
    }
}

static gboolean on_play_scale_change(GtkRange *range, GtkScrollType st, gdouble val, gpointer data) {
    (void)range; (void)st;
    RecApp *app = (RecApp *)data;
    int idx = (app->is_playing && app->playing_idx >= 0) ? app->playing_idx : app->selected_idx;
    if (idx < 0 || idx >= app->rec_count) return FALSE;
    double dur = app->recs[idx].duration_sec;
    if (dur < 0.1) dur = 1.0;
    if (val < 0.0) val = 0.0;
    if (val > 100.0) val = 100.0;
    double target = (val / 100.0) * dur;
    app->play_elapsed = target;
    if (app->is_playing) start_playback_at(app, idx, target);
    else update_ui_state(app);
    return FALSE;
}

static const char *active_rec_path(RecApp *app) {
    int idx = (app->is_playing && app->playing_idx >= 0) ? app->playing_idx : app->selected_idx;
    if (idx >= 0 && idx < app->rec_count) return app->recs[idx].fullpath;
    return NULL;
}

static void on_copy_file_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;
    const char *fp = active_rec_path(app);
    if (!fp) return;
    copy_recording_to_clipboard(app, fp);
    gtk_label_set_text(GTK_LABEL(app->lbl_filename), "Copied file to clipboard!");
}

static void on_open_folder_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;
    const char *fp = active_rec_path(app);
    if (!fp) return;
    open_in_folder_selected(app, fp);
}

static void on_menu_toggle_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;
    if (!app->is_compact) return;
    app->sidebar_open = !app->sidebar_open;
    if (app->sidebar_open) gtk_widget_show_all(app->sidebar_box);
    else gtk_widget_hide(app->sidebar_box);
}

static void on_search_changed(GtkSearchEntry *se, gpointer data) {
    (void)se;
    refresh_recordings((RecApp *)data);
}

/* ==================== SETTINGS DIALOG (NO STEREO!) ==================== */
static void on_settings_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Voice Recorder Settings", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Close", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 380, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    /* Recording Quality (Mono only — no stereo option) */
    GtkWidget *ql = gtk_label_new("Recording quality (Mono)");
    gtk_label_set_xalign(GTK_LABEL(ql), 0.0f);
    gtk_widget_set_name(ql, "qlabel");

    GtkWidget *combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Low — 16 kHz (Small file)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Medium — 22 kHz (Balanced)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "High — 48 kHz (Clear voice)");
    gtk_combo_box_set_active(GTK_COMBO_BOX_TEXT(combo), app->quality_idx);

    /* Extra Noise Block */
    GtkWidget *sw_noise = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw_noise), app->noise_block ? TRUE : FALSE);
    GtkWidget *r_noise = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *l_noise = gtk_label_new("Extra noise block (Filter fan & hum)");
    gtk_label_set_xalign(GTK_LABEL(l_noise), 0.0f);
    gtk_box_pack_start(GTK_BOX(r_noise), l_noise, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r_noise), sw_noise, FALSE, FALSE, 0);

    /* Play Continuously */
    GtkWidget *sw_cont = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw_cont), app->play_continuous ? TRUE : FALSE);
    GtkWidget *r_cont = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *l_cont = gtk_label_new("Play continuously");
    gtk_label_set_xalign(GTK_LABEL(l_cont), 0.0f);
    gtk_box_pack_start(GTK_BOX(r_cont), l_cont, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r_cont), sw_cont, FALSE, FALSE, 0);

    /* Storage Folder Info */
    char sinfo[700];
    snprintf(sinfo, sizeof(sinfo), "Save location: %s", app->rec_dir);
    GtkWidget *l_dir = gtk_label_new(sinfo);
    gtk_label_set_xalign(GTK_LABEL(l_dir), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(l_dir), TRUE);

    /* About Voice Recorder */
    GtkWidget *l_about = gtk_label_new("About Voice Recorder — Hikmah OS 2.0 (v" HR_VER ")");
    gtk_label_set_xalign(GTK_LABEL(l_about), 0.0f);

    gtk_box_pack_start(GTK_BOX(vb), ql, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), r_noise, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), r_cont, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vb), l_dir, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), l_about, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    gtk_dialog_run(GTK_DIALOG(dlg));

    int nq = gtk_combo_box_get_active(GTK_COMBO_BOX(combo));
    if (nq >= 0 && nq <= 2) app->quality_idx = nq;
    app->noise_block = gtk_switch_get_active(GTK_SWITCH(sw_noise)) ? true : false;
    app->play_continuous = gtk_switch_get_active(GTK_SWITCH(sw_cont)) ? true : false;
    save_prefs(app);

    gtk_widget_destroy(dlg);
}

/* ==================== RESPONSIVE RESIZE & TIMERS ==================== */
static void on_win_size_alloc(GtkWidget *w, GtkAllocation *alloc, gpointer data) {
    (void)w;
    RecApp *app = (RecApp *)data;
    if (!alloc || !app->sidebar_box || !app->btn_menu_toggle) return;

    bool compact = (alloc->width < 680);
    if (compact != app->is_compact) {
        app->is_compact = compact;
        if (compact) {
            /* Small screen: sidebar via hamburger menu toggle */
            gtk_widget_show(app->btn_menu_toggle);
            gtk_widget_set_size_request(app->sidebar_box, 260, -1);
            if (!app->sidebar_open) gtk_widget_hide(app->sidebar_box);
        } else {
            /* Large screen: permanent left sidebar + New Recording action */
            gtk_widget_hide(app->btn_menu_toggle);
            gtk_widget_set_size_request(app->sidebar_box, 290, -1);
            app->sidebar_open = true;
            gtk_widget_show_all(app->sidebar_box);
        }
    }
}

static gboolean on_tick(gpointer data) {
    RecApp *app = (RecApp *)data;

    /* Live system theme/accent sync */
    bool need_th = (g_reload_sys != 0);
    g_reload_sys = 0;
    struct stat st;
    if (!need_th && stat(app->sys_conf, &st) == 0 && st.st_mtime != app->sys_mtime) need_th = true;
    if (need_th) {
        bool old_dk = app->sys_dark;
        char old_acc[16];
        snprintf(old_acc, sizeof(old_acc), "%s", app->accent_hex);
        read_sys_theme(app);
        if (old_dk != app->sys_dark || strcasecmp(old_acc, app->accent_hex) != 0) apply_css(app);
    }

    if (app->is_recording) {
        if (app->aplay_pid == 0 && app->arecord_pid > 0) {
            int status = 0;
            if (waitpid(app->arecord_pid, &status, WNOHANG) != 0) {
                app->arecord_pid = 0;
                finish_recording(app);
                return G_SOURCE_CONTINUE;
            }
        }
        update_ui_state(app);
        if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
    } else if (app->is_playing && app->aplay_pid > 0) {
        int status = 0;
        pid_t w = waitpid(app->aplay_pid, &status, WNOHANG);
        if (w != 0) {
            int finished_idx = app->playing_idx;
            app->aplay_pid = 0;
            app->is_playing = false;
            app->play_elapsed = 0.0;
            app->playing_idx = -1;
            if (app->play_continuous && finished_idx >= 0 && finished_idx + 1 < app->rec_count) {
                start_playback(app, finished_idx + 1);
            } else {
                update_ui_state(app);
                if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
            }
        } else {
            app->play_elapsed += 0.1;
            if (app->play_elapsed > app->play_duration) app->play_elapsed = app->play_duration;
            update_ui_state(app);
            if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
        }
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_win_delete(GtkWidget *w, GdkEvent *ev, gpointer data) {
    (void)w; (void)ev;
    RecApp *app = (RecApp *)data;
    if (app->is_recording) finish_recording(app);
    stop_playback(app);
    gtk_main_quit();
    return FALSE;
}

/* ==================== MAIN WINDOW ==================== */
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    RecApp app;
    memset(&app, 0, sizeof(app));
    app.selected_idx = -1;
    app.playing_idx = -1;
    pthread_mutex_init(&app.wave_mtx, NULL);

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,  sizeof(app.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.rec_dir,   sizeof(app.rec_dir),   "%s/Recordings", app.home_dir);
    snprintf(app.conf_path, sizeof(app.conf_path), "%s/.config/hikmah/recorder.conf", app.home_dir);
    snprintf(app.sys_conf,  sizeof(app.sys_conf),  "%s/.config/hikmah/taskbar.conf", app.home_dir);

    ensure_dirs(&app);
    read_sys_theme(&app);
    load_prefs(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(app.win, "hr-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Voice Recorder");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 860, 540);
    gtk_widget_set_size_request(app.win, 360, 420);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-recorder");
    g_signal_connect(app.win, "delete-event", G_CALLBACK(on_win_delete), &app);
    g_signal_connect(app.win, "size-allocate", G_CALLBACK(on_win_size_alloc), &app);

    app.main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    /* Left Pane / Drawer: All Recordings + Quick New Recording */
    app.sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_size_request(app.sidebar_box, 290, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.sidebar_box), "hr-sidebar");
    gtk_container_set_border_width(GTK_CONTAINER(app.sidebar_box), 12);

    GtkWidget *sb_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *l_all = gtk_label_new("All recordings");
    gtk_label_set_xalign(GTK_LABEL(l_all), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l_all), "hr-title");

    GtkWidget *btn_new_sb = gtk_button_new_with_label("+ Record");
    gtk_widget_set_can_focus(btn_new_sb, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_new_sb), "hr-pill-btn");
    g_signal_connect_swapped(btn_new_sb, "clicked", G_CALLBACK(start_new_recording), &app);

    gtk_box_pack_start(GTK_BOX(sb_top), l_all, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(sb_top), btn_new_sb, FALSE, FALSE, 0);

    app.lbl_rec_count = gtk_label_new("0 recordings");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_rec_count), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_rec_count), "hr-sub");

    app.search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search recordings...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.search_entry), "hr-search");
    g_signal_connect(app.search_entry, "search-changed", G_CALLBACK(on_search_changed), &app);

    GtkWidget *list_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(list_sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app.rec_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_container_add(GTK_CONTAINER(list_sc), app.rec_list_box);

    gtk_box_pack_start(GTK_BOX(app.sidebar_box), sb_top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), app.lbl_rec_count, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), app.search_entry, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), list_sc, TRUE, TRUE, 4);

    /* Right Pane: Header, Live Waveform, Controls, Copy / Open in Folder */
    app.right_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(app.right_box), 16);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.btn_menu_toggle = gtk_button_new_from_icon_name("open-menu-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(app.btn_menu_toggle), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_menu_toggle, FALSE);
    gtk_widget_set_no_show_all(app.btn_menu_toggle, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_menu_toggle), "hr-icon-btn");
    g_signal_connect(app.btn_menu_toggle, "clicked", G_CALLBACK(on_menu_toggle_clicked), &app);

    app.lbl_mode_title = gtk_label_new("Voice Recorder");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_mode_title), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_mode_title), "hr-title");

    GtkWidget *btn_cfg = gtk_button_new_from_icon_name("emblem-system-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(btn_cfg), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn_cfg, FALSE);
    gtk_widget_set_tooltip_text(btn_cfg, "Settings");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_cfg), "hr-icon-btn");
    g_signal_connect(btn_cfg, "clicked", G_CALLBACK(on_settings_clicked), &app);

    gtk_box_pack_start(GTK_BOX(hdr), app.btn_menu_toggle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), app.lbl_mode_title, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), btn_cfg, FALSE, FALSE, 0);

    /* Timer + File name */
    GtkWidget *top_info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    app.lbl_timer = gtk_label_new("00:00.0");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_timer), "hr-timer");
    app.lbl_filename = gtk_label_new("Tap Record to start");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_filename), "hr-fname");
    gtk_box_pack_start(GTK_BOX(top_info), app.lbl_timer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top_info), app.lbl_filename, FALSE, FALSE, 0);

    /* Live Waveform */
    app.wave_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(app.wave_area, -1, 165);
    g_signal_connect(app.wave_area, "draw", G_CALLBACK(on_wave_draw), &app);

    /* Pins strip */
    app.pins_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(app.pins_box, GTK_ALIGN_CENTER);

    /* Playback Seek Bar (visible when a recording is selected/playing) */
    app.play_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_no_show_all(app.play_bar, TRUE);
    app.btn_play_pause = gtk_button_new_with_label("▶");
    gtk_widget_set_can_focus(app.btn_play_pause, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_play_pause), "hr-pill-btn");
    g_signal_connect(app.btn_play_pause, "clicked", G_CALLBACK(on_play_pause_clicked), &app);

    app.play_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 0.5);
    gtk_scale_set_draw_value(GTK_SCALE(app.play_scale), FALSE);
    gtk_widget_set_hexpand(app.play_scale, TRUE);
    g_signal_connect(app.play_scale, "change-value", G_CALLBACK(on_play_scale_change), &app);

    app.lbl_play_time = gtk_label_new("00:00 / 00:00");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_play_time), "hr-sub");

    gtk_box_pack_start(GTK_BOX(app.play_bar), app.btn_play_pause, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.play_bar), app.play_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.play_bar), app.lbl_play_time, FALSE, FALSE, 0);

    /* Main Record / Pause / Pin / Save row */
    GtkWidget *ctl_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    gtk_widget_set_halign(ctl_row, GTK_ALIGN_CENTER);

    app.btn_pin = gtk_button_new_with_label("Pin");
    gtk_widget_set_can_focus(app.btn_pin, FALSE);
    gtk_widget_set_tooltip_text(app.btn_pin, "Place Pin / Bookmark");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_pin), "hr-circle-btn");
    g_signal_connect(app.btn_pin, "clicked", G_CALLBACK(on_pin_clicked), &app);

    app.btn_rec_main = gtk_button_new_with_label("●");
    gtk_widget_set_can_focus(app.btn_rec_main, FALSE);
    gtk_widget_set_tooltip_text(app.btn_rec_main, "Record / Pause");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_rec_main), "hr-rec-btn");
    g_signal_connect(app.btn_rec_main, "clicked", G_CALLBACK(on_rec_main_clicked), &app);

    app.btn_save_stop = gtk_button_new_with_label("✓");
    gtk_widget_set_can_focus(app.btn_save_stop, FALSE);
    gtk_widget_set_tooltip_text(app.btn_save_stop, "Save Recording");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_save_stop), "hr-circle-btn");
    g_signal_connect(app.btn_save_stop, "clicked", G_CALLBACK(on_save_stop_clicked), &app);

    gtk_box_pack_start(GTK_BOX(ctl_row), app.btn_pin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ctl_row), app.btn_rec_main, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ctl_row), app.btn_save_stop, FALSE, FALSE, 0);

    /* Bottom File Actions: Copy + Open in Folder */
    GtkWidget *act_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(act_row, GTK_ALIGN_CENTER);

    app.btn_copy_file = gtk_button_new_with_label("Copy Recording");
    gtk_widget_set_can_focus(app.btn_copy_file, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_copy_file), "hr-pill-btn");
    g_signal_connect(app.btn_copy_file, "clicked", G_CALLBACK(on_copy_file_clicked), &app);

    app.btn_open_folder = gtk_button_new_with_label("Open in Folder");
    gtk_widget_set_can_focus(app.btn_open_folder, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_open_folder), "hr-pill-btn");
    g_signal_connect(app.btn_open_folder, "clicked", G_CALLBACK(on_open_folder_clicked), &app);

    gtk_box_pack_start(GTK_BOX(act_row), app.btn_copy_file, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(act_row), app.btn_open_folder, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(app.right_box), hdr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.right_box), top_info, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.wave_area, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.pins_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.play_bar, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app.right_box), ctl_row, FALSE, FALSE, 6);
    gtk_box_pack_end(GTK_BOX(app.right_box), act_row, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.sidebar_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.right_box, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(app.win), app.main_hbox);

    apply_css(&app);
    refresh_recordings(&app);
    update_ui_state(&app);

    gtk_widget_show_all(app.win);
    if (!app.is_playing && app.selected_idx < 0) gtk_widget_hide(app.play_bar);

    g_timeout_add(100, on_tick, &app);
    gtk_main();

    if (app.is_recording) finish_recording(&app);
    stop_playback(&app);
    pthread_mutex_destroy(&app.wave_mtx);
    return 0;
}
