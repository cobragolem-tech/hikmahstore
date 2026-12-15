#ifndef HIKMAH_CAMERA_H
#define HIKMAH_CAMERA_H

#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <linux/videodev2.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define HCAM_VER            "1.0.1"
#define HCAM_DEFAULT_ACCENT "#0078d7"
#define HCAM_MAX_DEVS       8
#define HCAM_V4L2_BUFS      4

typedef struct {
    char path[64];
    char name[96];
} CamDev;

typedef struct {
    void *start;
    size_t length;
} MmapBuf;

typedef struct {
    GtkWidget *win;
    GtkWidget *view_area;
    GtkWidget *btn_mode_photo;
    GtkWidget *btn_mode_video;
    GtkWidget *btn_shutter;
    GtkWidget *btn_grid;
    GtkWidget *btn_mirror;
    GtkWidget *btn_timer;
    GtkWidget *lbl_timer;
    GtkWidget *btn_switch;
    GtkWidget *btn_thumb;
    GtkWidget *thumb_img;
    GtkWidget *lbl_status;
    GtkCssProvider *css_prov;

    char home_dir[512];
    char sys_conf[640];
    char pic_dir[640];
    char vid_dir[640];
    bool sys_dark;
    char accent_hex[16];
    double acc_r, acc_g, acc_b;
    bool accent_is_light;

    CamDev devs[HCAM_MAX_DEVS];
    int dev_cnt;
    int cur_dev;

    int v4l_fd;
    MmapBuf bufs[HCAM_V4L2_BUFS];
    int buf_cnt;
    uint32_t pixfmt;
    int cap_w, cap_h;
    bool streaming;
    volatile bool stop_req;
    pthread_t cap_thread;
    bool thread_alive;

    pthread_mutex_t frame_mtx;
    unsigned char *frame_bgra;
    int frame_w, frame_h;
    uint64_t frame_seq;
    uint64_t drawn_seq;
    bool has_frame;
    char cam_err[160];

    bool video_mode;
    bool show_grid;
    bool mirror_x;
    int timer_sec;

    int cd_remain;
    guint cd_tid;
    double flash_alpha;
    guint anim_tid;

    char toast_msg[200];
    double toast_alpha;
    int toast_hold_ticks;

    bool recording;
    pid_t rec_pid;
    int rec_pipe_fd;
    time_t rec_start;
    char rec_path[768];
    pthread_mutex_t rec_mtx;
    pthread_t rec_thread;
    bool rec_thread_alive;
    int rec_w, rec_h;

    char last_file[768];
    bool last_is_video;
} CamApp;

void hcam_load_theme(CamApp *app);
int  hcam_scan_devices(CamApp *app);
bool hcam_start_stream(CamApp *app, int dev_idx);
void hcam_stop_stream(CamApp *app);
bool hcam_save_photo(CamApp *app, char *out_path, size_t n);
bool hcam_start_recording(CamApp *app, char *out_err, size_t err_n);
void hcam_stop_recording(CamApp *app);
void hcam_open_file(const char *path);
void hcam_open_folder(const char *dir);

#endif
