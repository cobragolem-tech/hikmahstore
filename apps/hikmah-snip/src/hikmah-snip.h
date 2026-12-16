#ifndef HIKMAH_SNIP_H
#define HIKMAH_SNIP_H

#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>

#define HS_VER            "1.0.3"
#define HS_DEFAULT_ACCENT "#0078d7"
#define HS_MAX_WINS       128
#define HS_MAX_FREE_PTS   4096

typedef enum {
    SNIP_RECT = 0,
    SNIP_FREE = 1,
    SNIP_WIN  = 2,
    SNIP_FULL = 3
} SnipMode;

typedef struct {
    Window xwin;
    int x, y, w, h;
    char title[160];
} WinRect;

typedef struct {
    /* Overlay widgets */
    GtkWidget *ov_win;
    GtkWidget *ov_area;
    GtkWidget *bar_box;
    GtkWidget *mode_btns[4];
    GtkWidget *btn_delay;
    GtkWidget *btn_autosave;
    GtkWidget *lbl_delay;
    GtkWidget *lbl_autosave;
    GtkWidget *delay_pop;
    GtkWidget *delay_opt_btns[4];

    /* Countdown overlay widgets */
    GtkWidget *cd_win;
    GtkWidget *cd_lbl;
    int cd_remain;
    guint cd_tid;

    /* Toast notification widgets */
    GtkWidget *toast_win;
    GtkWidget *toast_lbl_sub;
    GtkWidget *toast_btn_save;
    GtkWidget *toast_btn_ocr;
    GtkWidget *toast_prog;
    guint toast_tid;
    guint grab_tid;
    int grab_tries;
    int toast_ticks;
    int toast_max_ticks;
    bool toast_hover;

    GtkCssProvider *css_prov;

    /* Theme & Config */
    char home_dir[512];
    char sys_conf[640];
    char snip_conf[640];
    bool sys_dark;
    char accent_hex[16];
    double acc_r, acc_g, acc_b;
    bool accent_is_light;

    /* Capture State */
    GdkPixbuf *screen_pb;
    GdkPixbuf *result_pb;
    int scr_w, scr_h;

    SnipMode mode;
    int delay_sec;
    bool auto_save;

    /* Interactive Dragging */
    bool dragging;
    double sx, sy, cx, cy;
    double mx, my;
    bool mouse_in;

    /* Freeform polygon points */
    double free_x[HS_MAX_FREE_PTS];
    double free_y[HS_MAX_FREE_PTS];
    int free_cnt;

    /* Detected X11 windows (top-most first) */
    WinRect wins[HS_MAX_WINS];
    int win_cnt;
    int hover_win;

    /* Saved / Temp File Paths */
    char tmp_png[256];
    char saved_path[768];
    bool is_saved;
} SnipApp;

void hs_load_config(SnipApp *app);
void hs_save_config(const SnipApp *app);
void hs_parse_hex_rgb(const char *hex, double *r, double *g, double *b);
void hs_scan_x11_windows(SnipApp *app);
int  hs_find_window_at(const SnipApp *app, double x, double y);
GdkPixbuf *hs_capture_root_screen(int *out_w, int *out_h);
bool hs_copy_png_to_clipboard(SnipApp *app, GdkPixbuf *pb);
bool hs_save_to_screenshots(SnipApp *app, char *out_path, size_t n);
bool hs_save_to_custom_path(SnipApp *app, const char *path);
void hs_open_in_gallery(const char *filepath);
void hs_open_folder(const char *filepath);
char *hs_run_ocr_on_file(const char *png_path);
void hs_copy_text_to_clipboard(const char *text);

#endif
