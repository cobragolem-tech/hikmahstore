#ifndef HIKMAH_GREETER_H
#define HIKMAH_GREETER_H

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <lightdm.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define HG_VER              "1.0.4"
#define HG_DEFAULT_WALL     "/usr/share/hikmah/wallpapers/hikmah-lock-default.svg"
#define HG_MAX_USERS        16
#define HG_MAX_SESSIONS     16

typedef enum {
    HG_IC_POWER    = 0,
    HG_IC_RESTART  = 1,
    HG_IC_SLEEP    = 2,
    HG_IC_KEYBOARD = 3,
    HG_IC_WIFI     = 4,
    HG_IC_ETH      = 5,
    HG_IC_OFFLINE  = 6,
    HG_IC_BATTERY  = 7,
    HG_IC_USER     = 8,
    HG_IC_EYE      = 9,
    HG_IC_ARROW    = 10,
    HG_IC_BACK     = 11,
    HG_IC_SESSION  = 12,
    HG_IC_CHEV_UP  = 13
} HgIconKind;

typedef enum {
    HG_NET_OFFLINE = 0,
    HG_NET_ETH     = 1,
    HG_NET_WIFI    = 2
} HgNetType;

typedef struct {
    char username[64];
    char display_name[96];
    char image_path[256];
    char bg_path[256];
    char session_key[64];
} HgUserInfo;

typedef struct {
    char key[64];
    char name[96];
} HgSessionInfo;

typedef struct {
    LightDMGreeter *greeter;
    GtkWidget *win;
    GtkWidget *overlay;
    GtkWidget *bg_canvas;

    /* Stage 2: Sign-in Center Card */
    GtkWidget *auth_box;
    GtkWidget *avatar_da;
    GtkWidget *lbl_user_name;
    GtkWidget *lbl_user_sub;
    GtkWidget *pass_row;
    GtkWidget *pass_entry;
    GtkWidget *btn_eye;
    GtkWidget *btn_submit;
    GtkWidget *lbl_caps;
    GtkWidget *lbl_error;
    GtkWidget *spinner;

    /* Floating Popovers & Built-In Dark OSK */
    GtkWidget *osk_box;
    GtkWidget *power_pop;
    GtkWidget *user_pop;
    GtkWidget *sess_pop;
    bool osk_visible;
    bool osk_shift;
    bool osk_sym;
    GtkWidget *osk_letter_btns[26];

    /* Bottom Bar */
    GtkWidget *bottom_bar;
    GtkWidget *btn_users;
    GtkWidget *lbl_users_btn;
    GtkWidget *btn_session;
    GtkWidget *lbl_sess_btn;
    GtkWidget *lbl_net_tip;
    GtkWidget *ic_net;
    GtkWidget *box_bat;
    GtkWidget *lbl_bat;
    GtkWidget *btn_osk;
    GtkWidget *btn_power;
    GtkWidget *btn_back;

    GtkCssProvider *css_prov;

    /* Pre-rendered Wallpaper Surfaces (60fps zero-lag crossfade) */
    cairo_surface_t *wall_sharp;
    cairo_surface_t *wall_blur;
    cairo_surface_t *avatar_surf;
    int scr_w, scr_h;

    /* Users & Sessions */
    HgUserInfo users[HG_MAX_USERS];
    int user_cnt;
    int cur_user;

    HgSessionInfo sessions[HG_MAX_SESSIONS];
    int sess_cnt;
    int cur_sess;

    /* Animation & Interaction State */
    double curtain_prog;
    double curtain_target;
    bool dragging;
    double drag_start_y;
    double drag_start_prog;
    double shake_phase;
    double lock_fade;
    double unlock_fade;
    bool unlocking;
    bool auth_busy;
    bool pass_visible;
    bool waiting_prompt;
    bool entry_ready;
    time_t last_activity;

    /* Live System Status */
    HgNetType net_type;
    char net_iface[64];
    bool has_battery;
    int bat_pct;
    bool bat_charging;
} GreeterApp;

cairo_surface_t *hg_load_wallpaper_surface(const char *path, int w, int h);
cairo_surface_t *hg_make_blurred_surface(cairo_surface_t *src, int radius);
cairo_surface_t *hg_load_avatar_surface(const char *path, int size);
void hg_draw_icon_path(cairo_t *cr, HgIconKind kind, double x, double y, double sz, int bat_pct, bool bat_chg);
GtkWidget *hg_make_icon_widget(HgIconKind kind, int px, GreeterApp *app);
void hg_poll_system_status(GreeterApp *app);
void hg_find_best_wallpaper(const HgUserInfo *u, char *out, size_t n);

/* hg_osk.c */
void hg_add_cls(GtkWidget *w, const char *c);
GtkWidget *hg_build_osk(GreeterApp *a);
GtkWidget *hg_make_pop_item(HgIconKind ic, const char *tx, bool danger, GreeterApp *a);
GtkWidget *hg_make_bar_icon_btn(HgIconKind ic, int px, const char *tip, GreeterApp *a);
void hg_load_users_and_sessions(GreeterApp *a, bool preview_mode);

/* hg_greeter.c */
void hg_submit_password(GreeterApp *a);

#endif
