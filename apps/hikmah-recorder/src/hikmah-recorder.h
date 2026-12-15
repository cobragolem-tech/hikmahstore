#ifndef HIKMAH_RECORDER_H
#define HIKMAH_RECORDER_H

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

#define HR_VER            "2.0.2"
#define HR_DEFAULT_ACCENT "#0078d7"
#define WAVE_BARS         110
#define MAX_PINS          64
#define MAX_RECS          512

typedef enum {
    VIEW_RECORD = 0,
    VIEW_PLAYER = 1
} ViewMode;

typedef struct {
    char filename[256];
    char fullpath[1024];
    time_t mtime;
    off_t size;
    double duration_sec;
    uint32_t sample_rate;
    uint16_t channels;
} RecItem;

typedef struct {
    GtkWidget *win;
    GtkWidget *overlay;
    GtkWidget *main_hbox;
    GtkWidget *left_spacer;
    GtkWidget *drawer_scrim;
    GtkWidget *sidebar_revealer;
    GtkWidget *sidebar_box;
    GtkWidget *btn_drawer_close;
    GtkWidget *right_box;
    GtkWidget *btn_menu;
    GtkWidget *search_entry;
    GtkWidget *rec_list_box;
    GtkWidget *lbl_rec_count;

    GtkWidget *lbl_header_title;
    GtkWidget *lbl_timer;
    GtkWidget *lbl_subtitle;
    GtkWidget *wave_area;
    GtkWidget *pins_wrap;
    GtkWidget *play_seek_box;
    GtkWidget *play_scale;
    GtkWidget *lbl_play_cur;
    GtkWidget *lbl_play_tot;

    GtkWidget *rec_ctrl_box;
    GtkWidget *btn_pin;
    GtkWidget *btn_rec_main;
    GtkWidget *img_rec_main;
    GtkWidget *btn_save_rec;

    GtkWidget *play_ctrl_box;
    GtkWidget *btn_rew10;
    GtkWidget *btn_play_main;
    GtkWidget *img_play_main;
    GtkWidget *btn_fwd10;
    GtkWidget *btn_new_rec_pill;

    GtkCssProvider *css_prov;

    ViewMode view_mode;
    bool is_wide;
    bool is_maximized;
    bool ignore_scale;

    char home_dir[512];
    char rec_dir[640];
    char conf_path[640];
    char sys_conf[640];
    time_t sys_mtime;
    bool sys_dark;
    char accent_hex[16];

    int quality_idx;
    bool noise_block;
    bool play_continuous;

    RecItem recs[MAX_RECS];
    int rec_count;
    int selected_idx;

    volatile bool is_recording;
    volatile bool rec_paused;
    volatile bool rec_stop_req;
    volatile bool rec_open_failed;
    pthread_t rec_thread;
    bool rec_thread_active;
    pid_t arecord_pid;
    char temp_rec_path[1024];
    char default_rec_name[256];
    double rec_elapsed;

    volatile bool is_playing;
    volatile bool play_paused;
    volatile bool play_stop_req;
    volatile bool play_finished_flag;
    pthread_t play_thread;
    bool play_thread_active;
    pid_t aplay_pid;
    char play_path[1024];
    double play_pos;
    double play_dur;
    double play_seek_target;
    volatile bool play_seek_req;
    int playing_idx;

    double pins[MAX_PINS];
    int pin_count;

    float wave_target[WAVE_BARS];
    float wave_disp[WAVE_BARS];
    float live_level;
    float smooth_level;
    double scroll_phase;
    int wave_head;
    pthread_mutex_t mtx;
} RecApp;

extern volatile sig_atomic_t g_reload_sys;

void hr_ensure_dirs(RecApp *app);
int  hr_quality_to_rate(int q);
void hr_read_sys_theme(RecApp *app);
void hr_load_prefs(RecApp *app);
void hr_save_prefs(RecApp *app);
void hr_fmt_mmss(double sec, char *out, size_t n);
void hr_fmt_mmsscc(double sec, char *out, size_t n);
void hr_scan_recordings(RecApp *app);
void hr_load_wave_from_wav(RecApp *app, const char *path);
void hr_save_pins(const char *wav_path, const double *pins, int count);
int  hr_load_pins(const char *wav_path, double *pins, int max_pins);

bool hr_check_microphone(char *err_msg, size_t err_sz);
bool hr_rec_start(RecApp *app);
void hr_rec_stop_and_join(RecApp *app);
bool hr_rec_finalize_save(RecApp *app, const char *custom_name, char *final_path_out, size_t out_sz);
void hr_rec_discard(RecApp *app);

void hr_play_start(RecApp *app, int idx, double start_sec);
void hr_play_toggle_pause(RecApp *app);
void hr_play_seek(RecApp *app, double new_sec);
void hr_play_stop(RecApp *app);

void hr_copy_file_to_clipboard(RecApp *app, const char *path);
void hr_open_in_folder(RecApp *app, const char *path);
bool hr_rename_recording(RecApp *app, int idx, const char *new_base_name);
void hr_delete_recording(RecApp *app, int idx);

#endif
