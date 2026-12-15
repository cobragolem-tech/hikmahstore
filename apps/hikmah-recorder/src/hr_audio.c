#include "hikmah-recorder.h"

volatile sig_atomic_t g_reload_sys = 0;

static void hr_spawn_detached(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

void hr_ensure_dirs(RecApp *app) {
    char p[640];
    snprintf(p, sizeof(p), "%s/.config", app->home_dir);        mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.config/hikmah", app->home_dir); mkdir(p, 0755);
    mkdir(app->rec_dir, 0755);
}

int hr_quality_to_rate(int q) {
    if (q == 0) return 16000;
    if (q == 1) return 22050;
    return 48000;
}

void hr_read_sys_theme(RecApp *app) {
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

void hr_load_prefs(RecApp *app) {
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

void hr_save_prefs(RecApp *app) {
    hr_ensure_dirs(app);
    FILE *f = fopen(app->conf_path, "w");
    if (!f) return;
    fprintf(f, "QUALITY=%d\nNOISE_BLOCK=%d\nPLAY_CONT=%d\n",
            app->quality_idx, app->noise_block ? 1 : 0, app->play_continuous ? 1 : 0);
    fclose(f);
}

void hr_fmt_mmss(double sec, char *out, size_t n) {
    if (sec < 0.0) sec = 0.0;
    int s = (int)sec;
    snprintf(out, n, "%02d:%02d", s / 60, s % 60);
}

void hr_fmt_mmsscc(double sec, char *out, size_t n) {
    if (sec < 0.0) sec = 0.0;
    int cs = (int)(sec * 100.0 + 0.5);
    int c  = cs % 100;
    int s  = cs / 100;
    snprintf(out, n, "%02d:%02d.%02d", s / 60, s % 60, c);
}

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

static bool parse_wav_info(const char *path, off_t fsize, uint32_t *rate_out, uint16_t *ch_out, uint32_t *data_off_out, uint32_t *data_sz_out, double *dur_out) {
    uint32_t rate = 48000, data_off = 44, data_sz = (fsize > 44) ? (uint32_t)(fsize - 44) : 0;
    uint16_t ch = 1, bits = 16;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    unsigned char hdr[44];
    size_t n = fread(hdr, 1, 44, f);
    fclose(f);
    if (n == 44 && memcmp(hdr, "RIFF", 4) == 0 && memcmp(hdr + 8, "WAVE", 4) == 0) {
        ch   = (uint16_t)(hdr[22] | (hdr[23] << 8));
        rate = (uint32_t)hdr[24] | ((uint32_t)hdr[25] << 8) | ((uint32_t)hdr[26] << 16) | ((uint32_t)hdr[27] << 24);
        bits = (uint16_t)(hdr[34] | (hdr[35] << 8));
        data_sz = (uint32_t)hdr[40] | ((uint32_t)hdr[41] << 8) | ((uint32_t)hdr[42] << 16) | ((uint32_t)hdr[43] << 24);
        if (ch < 1 || ch > 2) ch = 1;
        if (rate < 8000 || rate > 192000) rate = 48000;
        if (bits != 16) bits = 16;
    }
    uint32_t byte_rate = rate * ch * (bits / 8);
    if (rate_out)     *rate_out = rate;
    if (ch_out)       *ch_out = ch;
    if (data_off_out) *data_off_out = data_off;
    if (data_sz_out)  *data_sz_out = data_sz;
    if (dur_out)      *dur_out = (byte_rate > 0) ? ((double)data_sz / (double)byte_rate) : 0.0;
    return true;
}

static void pins_path_for(const char *wav_path, char *out, size_t n) {
    snprintf(out, n, "%s.pins", wav_path);
}

void hr_save_pins(const char *wav_path, const double *pins, int count) {
    char pp[1080];
    pins_path_for(wav_path, pp, sizeof(pp));
    if (count <= 0) { unlink(pp); return; }
    FILE *f = fopen(pp, "w");
    if (!f) return;
    for (int i = 0; i < count; i++) fprintf(f, "%.2f\n", pins[i]);
    fclose(f);
}

int hr_load_pins(const char *wav_path, double *pins, int max_pins) {
    char pp[1080];
    pins_path_for(wav_path, pp, sizeof(pp));
    FILE *f = fopen(pp, "r");
    if (!f) return 0;
    int cnt = 0;
    char line[64];
    while (cnt < max_pins && fgets(line, sizeof(line), f)) {
        double v = atof(line);
        if (v >= 0.0) pins[cnt++] = v;
    }
    fclose(f);
    return cnt;
}

static int cmp_rec_desc(const void *a, const void *b) {
    const RecItem *ra = (const RecItem *)a;
    const RecItem *rb = (const RecItem *)b;
    if (rb->mtime != ra->mtime) return (rb->mtime > ra->mtime) ? 1 : -1;
    return strcmp(rb->filename, ra->filename);
}

void hr_scan_recordings(RecApp *app) {
    hr_ensure_dirs(app);
    app->rec_count = 0;
    DIR *d = opendir(app->rec_dir);
    if (!d) return;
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
        it->size  = st.st_size;
        parse_wav_info(fp, st.st_size, &it->sample_rate, &it->channels, NULL, NULL, &it->duration_sec);
    }
    closedir(d);
    qsort(app->recs, (size_t)app->rec_count, sizeof(RecItem), cmp_rec_desc);
}

void hr_load_wave_from_wav(RecApp *app, const char *path) {
    float tmp[WAVE_BARS];
    for (int i = 0; i < WAVE_BARS; i++) tmp[i] = 0.06f;

    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        if (sz > 44) {
            long pcm = sz - 44;
            for (int b = 0; b < WAVE_BARS; b++) {
                long off = 44 + (long)((double)b * (double)pcm / (double)WAVE_BARS);
                off -= off % 2;
                fseek(f, off, SEEK_SET);
                int16_t sbuf[256];
                size_t nr = fread(sbuf, 2, 256, f);
                double sum = 0.0;
                for (size_t i = 0; i < nr; i++) sum += (double)sbuf[i] * (double)sbuf[i];
                double rms = (nr > 0) ? (sqrt(sum / (double)nr) / 11000.0) : 0.05;
                if (rms > 1.0) rms = 1.0;
                if (rms < 0.06) rms = 0.06;
                tmp[b] = (float)rms;
            }
        }
        fclose(f);
    }

    pthread_mutex_lock(&app->mtx);
    memcpy(app->wave_target, tmp, sizeof(tmp));
    app->wave_head = 0;
    pthread_mutex_unlock(&app->mtx);
}

static void *rec_worker(void *arg) {
    RecApp *app = (RecApp *)arg;
    int rate = hr_quality_to_rate(app->quality_idx);

    FILE *wf = fopen(app->temp_rec_path, "wb");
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

    int16_t buf[512];
    uint32_t total_bytes = 0;
    float hp_prev_x = 0.0f, hp_prev_y = 0.0f;
    float gate_gain = 1.0f;
    const float hp_alpha = 0.96f;
    double bar_accum_sec = 0.0;
    float bar_peak = 0.05f;

    while (!app->rec_stop_req) {
        ssize_t r = read(pfd[0], buf, sizeof(buf));
        if (r <= 0) break;
        int samples = (int)(r / 2);
        if (samples <= 0) continue;

        if (app->rec_paused) {
            pthread_mutex_lock(&app->mtx);
            app->live_level = 0.03f;
            pthread_mutex_unlock(&app->mtx);
            continue;
        }

        double sum_sq = 0.0;
        for (int i = 0; i < samples; i++) {
            float x = (float)buf[i];
            if (app->noise_block) {
                float y = hp_alpha * (hp_prev_y + x - hp_prev_x);
                hp_prev_x = x;
                hp_prev_y = y;
                float ax = fabsf(y);
                float target = (ax < 380.0f) ? 0.12f : 1.0f;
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

        float rms = (float)(sqrt(sum_sq / (double)samples) / 10000.0);
        if (rms > 1.0f) rms = 1.0f;
        if (rms < 0.04f) rms = 0.04f;
        if (rms > bar_peak) bar_peak = rms;

        double dt = (double)samples / (double)rate;
        bar_accum_sec += dt;

        pthread_mutex_lock(&app->mtx);
        app->live_level  = rms;
        app->rec_elapsed = (double)total_bytes / (double)(rate * 2);
        if (bar_accum_sec >= 0.055) {
            app->wave_target[app->wave_head] = bar_peak;
            app->wave_disp[app->wave_head]   = bar_peak * 0.30f;
            app->wave_head = (app->wave_head + 1) % WAVE_BARS;
            app->scroll_phase = 0.0;
            bar_accum_sec = 0.0;
            bar_peak = 0.04f;
        }
        pthread_mutex_unlock(&app->mtx);
    }

    close(pfd[0]);
    if (app->arecord_pid > 0) {
        kill(app->arecord_pid, SIGTERM);
        waitpid(app->arecord_pid, NULL, 0);
        app->arecord_pid = 0;
    }

    if (total_bytes == 0 && !app->rec_stop_req) app->rec_open_failed = true;
    write_wav_header(wf, (uint32_t)rate, total_bytes);
    fclose(wf);
    app->is_recording = false;
    app->rec_paused = false;
    return NULL;
}


bool hr_check_microphone(char *err_msg, size_t err_sz) {
    if (err_msg && err_sz > 0) err_msg[0] = '\0';

    if (system("command -v arecord >/dev/null 2>&1") != 0) {
        if (err_msg && err_sz > 0)
            snprintf(err_msg, err_sz, "Audio capture tool (alsa-utils) is missing.\nPlease install alsa-utils and connect a microphone.");
        return false;
    }

    /* 1. Check PulseAudio / PipeWire sources (handles desktop PC jack unplugging) */
    FILE *pf = popen("LC_ALL=C pactl list sources 2>/dev/null", "r");
    if (pf) {
        char line[512];
        bool saw_pa = false;
        bool in_src = false;
        bool is_mon = false;
        bool has_port = false;
        bool port_unavail = false;
        int real_sources = 0;
        int usable_sources = 0;
        char active_port[128] = "";

        while (fgets(line, sizeof(line), pf)) {
            saw_pa = true;
            if (strncmp(line, "Source #", 8) == 0) {
                if (in_src && !is_mon) {
                    real_sources++;
                    if (!has_port || !port_unavail) usable_sources++;
                }
                in_src = true;
                is_mon = false;
                has_port = false;
                port_unavail = false;
                active_port[0] = '\0';
            } else if (in_src) {
                if (strstr(line, "Name:") && strstr(line, ".monitor")) {
                    is_mon = true;
                } else if (strstr(line, "Active Port:")) {
                    const char *p = strstr(line, "Active Port:");
                    if (p) {
                        p += 12;
                        while (*p == ' ' || *p == '\t') p++;
                        snprintf(active_port, sizeof(active_port), "%.127s", p);
                        active_port[strcspn(active_port, "\r\n")] = '\0';
                    }
                } else if (strstr(line, "Ports:")) {
                    has_port = true;
                } else if (active_port[0] && strstr(line, active_port) && strstr(line, "not available")) {
                    port_unavail = true;
                }
            }
        }
        if (in_src && !is_mon) {
            real_sources++;
            if (!has_port || !port_unavail) usable_sources++;
        }
        int rc = pclose(pf);
        if (rc == 0 && saw_pa) {
            if (real_sources == 0) {
                if (err_msg && err_sz > 0)
                    snprintf(err_msg, err_sz, "Microphone not detected.\nPlease connect a microphone and try again.");
                return false;
            }
            if (usable_sources == 0) {
                if (err_msg && err_sz > 0)
                    snprintf(err_msg, err_sz, "Microphone is not connected (unplugged).\nPlease plug in a microphone and try again.");
                return false;
            }
            return true;
        }
    }

    /* 2. Pure ALSA fallback (minimal Hikmah OS without PulseAudio) */
    FILE *af = popen("LC_ALL=C arecord -l 2>/dev/null", "r");
    bool has_alsa_cap = false;
    if (af) {
        char line[256];
        while (fgets(line, sizeof(line), af)) {
            if (strncmp(line, "card ", 5) == 0) { has_alsa_cap = true; break; }
        }
        pclose(af);
    }
    if (!has_alsa_cap) {
        if (err_msg && err_sz > 0)
            snprintf(err_msg, err_sz, "Microphone not detected.\nPlease connect a microphone and try again.");
        return false;
    }
    return true;
}

bool hr_rec_start(RecApp *app) {
    if (app->is_recording) return false;
    hr_play_stop(app);
    hr_ensure_dirs(app);

    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    snprintf(app->default_rec_name, sizeof(app->default_rec_name),
             "Voice_%04d%02d%02d_%02d%02d%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    snprintf(app->temp_rec_path, sizeof(app->temp_rec_path),
             "%s/.tmp_%s.wav", app->rec_dir, app->default_rec_name);

    pthread_mutex_lock(&app->mtx);
    for (int i = 0; i < WAVE_BARS; i++) {
        app->wave_target[i] = 0.04f;
        app->wave_disp[i]   = 0.04f;
    }
    app->wave_head = 0;
    app->rec_elapsed = 0.0;
    app->live_level = 0.04f;
    app->smooth_level = 0.04f;
    app->scroll_phase = 0.0;
    pthread_mutex_unlock(&app->mtx);

    app->pin_count = 0;
    app->rec_stop_req = false;
    app->rec_open_failed = false;
    app->rec_paused = false;
    app->is_recording = true;

    if (pthread_create(&app->rec_thread, NULL, rec_worker, app) != 0) {
        app->is_recording = false;
        return false;
    }
    app->rec_thread_active = true;
    return true;
}

void hr_rec_stop_and_join(RecApp *app) {
    if (!app->rec_thread_active) return;
    app->rec_stop_req = true;
    if (app->arecord_pid > 0) kill(app->arecord_pid, SIGTERM);
    pthread_join(app->rec_thread, NULL);
    app->rec_thread_active = false;
    app->is_recording = false;
    app->rec_paused = false;
}

static void sanitize_base_name(const char *in, char *out, size_t n) {
    size_t j = 0;
    for (size_t i = 0; in && in[i] && j + 1 < n; i++) {
        unsigned char ch = (unsigned char)in[i];
        if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|')
            out[j++] = '_';
        else
            out[j++] = (char)ch;
    }
    while (j > 0 && isspace((unsigned char)out[j - 1])) j--;
    out[j] = '\0';
    size_t len = strlen(out);
    if (len >= 4 && strcasecmp(out + len - 4, ".wav") == 0) out[len - 4] = '\0';
}

bool hr_rec_finalize_save(RecApp *app, const char *custom_name, char *final_path_out, size_t out_sz) {
    char clean[220];
    sanitize_base_name(custom_name, clean, sizeof(clean));
    if (!clean[0]) snprintf(clean, sizeof(clean), "%s", app->default_rec_name);

    char dst[1024];
    snprintf(dst, sizeof(dst), "%s/%s.wav", app->rec_dir, clean);
    int suffix = 1;
    while (access(dst, F_OK) == 0 && suffix < 1000) {
        snprintf(dst, sizeof(dst), "%s/%s_%d.wav", app->rec_dir, clean, suffix++);
    }

    if (rename(app->temp_rec_path, dst) != 0) return false;
    hr_save_pins(dst, app->pins, app->pin_count);
    if (final_path_out && out_sz > 0) snprintf(final_path_out, out_sz, "%s", dst);
    return true;
}

void hr_rec_discard(RecApp *app) {
    if (app->temp_rec_path[0]) unlink(app->temp_rec_path);
    app->temp_rec_path[0] = '\0';
}

static void *play_worker(void *arg) {
    RecApp *app = (RecApp *)arg;

    struct stat st;
    if (stat(app->play_path, &st) != 0) {
        app->is_playing = false;
        return NULL;
    }

    uint32_t rate = 48000, data_off = 44, data_sz = 0;
    uint16_t ch = 1;
    double dur = 0.0;
    parse_wav_info(app->play_path, st.st_size, &rate, &ch, &data_off, &data_sz, &dur);
    uint32_t byte_rate = rate * ch * 2;
    if (byte_rate == 0 || data_sz == 0) {
        app->is_playing = false;
        return NULL;
    }

    FILE *f = fopen(app->play_path, "rb");
    if (!f) { app->is_playing = false; return NULL; }

    int pfd[2] = { -1, -1 };
    pid_t pid = 0;

    uint32_t cur_byte = (uint32_t)(app->play_pos * (double)byte_rate);
    cur_byte -= cur_byte % (ch * 2);
    if (cur_byte >= data_sz) cur_byte = 0;
    fseek(f, (long)(data_off + cur_byte), SEEK_SET);

    unsigned char chunk[4096];
    bool reached_eof = false;

    while (!app->play_stop_req) {
        if (app->play_seek_req) {
            pthread_mutex_lock(&app->mtx);
            double t = app->play_seek_target;
            app->play_seek_req = false;
            pthread_mutex_unlock(&app->mtx);

            if (t < 0.0) t = 0.0;
            if (t > dur) t = dur;
            cur_byte = (uint32_t)(t * (double)byte_rate);
            cur_byte -= cur_byte % (ch * 2);
            if (cur_byte > data_sz) cur_byte = data_sz;
            fseek(f, (long)(data_off + cur_byte), SEEK_SET);

            if (pfd[1] >= 0) { close(pfd[1]); pfd[1] = -1; }
            if (pid > 0) { kill(pid, SIGTERM); waitpid(pid, NULL, 0); pid = 0; app->aplay_pid = 0; }

            pthread_mutex_lock(&app->mtx);
            app->play_pos = (double)cur_byte / (double)byte_rate;
            pthread_mutex_unlock(&app->mtx);
        }

        if (app->play_paused) {
            if (pfd[1] >= 0) { close(pfd[1]); pfd[1] = -1; }
            if (pid > 0) { kill(pid, SIGTERM); waitpid(pid, NULL, 0); pid = 0; app->aplay_pid = 0; }
            usleep(20000);
            continue;
        }

        if (pid == 0) {
            if (pipe(pfd) != 0) break;
            pid = fork();
            if (pid == 0) {
                close(pfd[1]);
                dup2(pfd[0], STDIN_FILENO);
                close(pfd[0]);
                FILE *dn = fopen("/dev/null", "w");
                if (dn) { dup2(fileno(dn), STDOUT_FILENO); dup2(fileno(dn), STDERR_FILENO); fclose(dn); }
                char rstr[16], cstr[8];
                snprintf(rstr, sizeof(rstr), "%u", rate);
                snprintf(cstr, sizeof(cstr), "%u", ch);
                execlp("aplay", "aplay", "-q", "-t", "raw", "-f", "S16_LE", "-c", cstr, "-r", rstr, NULL);
                _exit(127);
            }
            close(pfd[0]);
            pfd[0] = -1;
            app->aplay_pid = pid;
        }

        uint32_t rem = (cur_byte < data_sz) ? (data_sz - cur_byte) : 0;
        if (rem == 0) { reached_eof = true; break; }
        size_t want = sizeof(chunk);
        if (want > rem) want = rem;
        size_t nr = fread(chunk, 1, want, f);
        if (nr == 0) { reached_eof = true; break; }

        ssize_t w = write(pfd[1], chunk, nr);
        if (w <= 0) break;
        cur_byte += (uint32_t)w;

        pthread_mutex_lock(&app->mtx);
        app->play_pos = (double)cur_byte / (double)byte_rate;
        pthread_mutex_unlock(&app->mtx);
    }

    fclose(f);
    if (pfd[1] >= 0) close(pfd[1]);
    if (pid > 0) {
        if (!reached_eof || app->play_stop_req) kill(pid, SIGTERM);
        waitpid(pid, NULL, 0);
        app->aplay_pid = 0;
    }

    app->is_playing = false;
    app->play_paused = false;
    if (reached_eof && !app->play_stop_req) {
        app->play_finished_flag = true;
    }
    return NULL;
}

void hr_play_stop(RecApp *app) {
    if (!app->play_thread_active) {
        app->is_playing = false;
        app->play_paused = false;
        return;
    }
    app->play_stop_req = true;
    app->play_paused = false;
    if (app->aplay_pid > 0) kill(app->aplay_pid, SIGTERM);
    pthread_join(app->play_thread, NULL);
    app->play_thread_active = false;
    app->is_playing = false;
    app->play_paused = false;
    app->play_finished_flag = false;
}

void hr_play_start(RecApp *app, int idx, double start_sec) {
    if (idx < 0 || idx >= app->rec_count || app->is_recording) return;
    hr_play_stop(app);

    snprintf(app->play_path, sizeof(app->play_path), "%.1023s", app->recs[idx].fullpath);
    app->playing_idx = idx;
    app->selected_idx = idx;
    app->play_dur = app->recs[idx].duration_sec;
    if (app->play_dur < 0.05) app->play_dur = 0.5;
    if (start_sec < 0.0 || start_sec >= app->play_dur) start_sec = 0.0;
    app->play_pos = start_sec;
    app->play_seek_req = false;
    app->play_stop_req = false;
    app->play_paused = false;
    app->play_finished_flag = false;
    app->is_playing = true;

    app->pin_count = hr_load_pins(app->play_path, app->pins, MAX_PINS);
    hr_load_wave_from_wav(app, app->play_path);

    if (pthread_create(&app->play_thread, NULL, play_worker, app) != 0) {
        app->is_playing = false;
        return;
    }
    app->play_thread_active = true;
}

void hr_play_toggle_pause(RecApp *app) {
    if (!app->is_playing) {
        if (app->selected_idx >= 0 && app->selected_idx < app->rec_count)
            hr_play_start(app, app->selected_idx, app->play_pos);
        return;
    }
    app->play_paused = !app->play_paused;
}

void hr_play_seek(RecApp *app, double new_sec) {
    if (new_sec < 0.0) new_sec = 0.0;
    if (app->play_dur > 0.0 && new_sec > app->play_dur) new_sec = app->play_dur;

    if (app->is_playing) {
        pthread_mutex_lock(&app->mtx);
        app->play_seek_target = new_sec;
        app->play_seek_req = true;
        app->play_pos = new_sec;
        pthread_mutex_unlock(&app->mtx);
    } else if (app->selected_idx >= 0 && app->selected_idx < app->rec_count) {
        app->play_pos = new_sec;
    }
}

void hr_copy_file_to_clipboard(RecApp *app, const char *path) {
    (void)app;
    if (!path || !path[0] || access(path, F_OK) != 0) return;
    char *uri = g_filename_to_uri(path, NULL, NULL);
    if (uri) {
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), uri, -1);
        g_free(uri);
    }
    char cmd[1500];
    snprintf(cmd, sizeof(cmd),
        "printf 'copy\\nfile://%s\\n' | xclip -sel clip -t x-special/gnome-copied-files 2>/dev/null || true",
        path);
    hr_spawn_detached(cmd);
}

void hr_open_in_folder(RecApp *app, const char *path) {
    if (!path || !path[0]) return;
    char cmd[1600];
    snprintf(cmd, sizeof(cmd),
        "(dbus-send --session --dest=org.freedesktop.FileManager1 --type=method_call "
        "/org/freedesktop/FileManager1 org.freedesktop.FileManager1.ShowItems "
        "array:string:\"file://%s\" string:\"\" 2>/dev/null || thunar \"%s\" 2>/dev/null || xdg-open \"%s\") >/dev/null 2>&1 &",
        path, path, app->rec_dir);
    hr_spawn_detached(cmd);
}

bool hr_rename_recording(RecApp *app, int idx, const char *new_base_name) {
    if (idx < 0 || idx >= app->rec_count) return false;
    char clean[220];
    sanitize_base_name(new_base_name, clean, sizeof(clean));
    if (!clean[0]) return false;

    char dst[1024];
    snprintf(dst, sizeof(dst), "%s/%s.wav", app->rec_dir, clean);
    if (strcmp(dst, app->recs[idx].fullpath) == 0) return true;
    if (access(dst, F_OK) == 0) return false;

    if (app->playing_idx == idx) hr_play_stop(app);
    if (rename(app->recs[idx].fullpath, dst) != 0) return false;

    char old_p[1080], new_p[1080];
    pins_path_for(app->recs[idx].fullpath, old_p, sizeof(old_p));
    pins_path_for(dst, new_p, sizeof(new_p));
    if (access(old_p, F_OK) == 0) rename(old_p, new_p);

    hr_scan_recordings(app);
    for (int i = 0; i < app->rec_count; i++) {
        if (strcmp(app->recs[i].fullpath, dst) == 0) { app->selected_idx = i; break; }
    }
    return true;
}

void hr_delete_recording(RecApp *app, int idx) {
    if (idx < 0 || idx >= app->rec_count) return;
    if (app->playing_idx == idx) hr_play_stop(app);
    char pp[1080];
    pins_path_for(app->recs[idx].fullpath, pp, sizeof(pp));
    unlink(pp);
    unlink(app->recs[idx].fullpath);
    if (app->selected_idx == idx) app->selected_idx = -1;
    hr_scan_recordings(app);
}
