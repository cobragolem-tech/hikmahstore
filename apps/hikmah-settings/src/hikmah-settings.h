#ifndef HIKMAH_SETTINGS_H
#define HIKMAH_SETTINGS_H

#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <gtk/gtkx.h>
#include <gdk/gdkx.h>
#include <gdk/gdkkeysyms.h>

#include <ctype.h>
#include <dirent.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define START_ICON_PATH      "/usr/share/hikmah/icons/hikmah-start.png"
#define DEFAULT_ICON_THEME   "Tango"
#define DEFAULT_CURSOR_THEME "Adwaita"
#define DEFAULT_WALLPAPER    "/usr/share/hikmah/wallpapers/hikmah-dark.png"
#define DEFAULT_ACCENT       "#3b82f6"
#define MAX_XFCE_MODS        32
#define MAX_NAV_ITEMS        64
#define MAX_PACKS            96
#define MAX_GUI_APPS         180

typedef struct {
    char id[128];
    char name[128];
    char comment[256];
    char exec[256];
    char icon[128];
    bool pluggable;
    bool requires_pass; /* True for Window Manager & Window Manager Tweaks */
    bool claimed;       /* True if already promoted into primary nav slots (Display/Power/Access) */
} XfceModule;

typedef struct {
    char key[128];      /* "network", "appearance", ..., or "xfce:<id>" */
    char title[128];
    char subtitle[192];
    char keywords[256];
    GtkWidget *row;
    bool is_xfce;
    int xfce_idx;
} NavEntry;

typedef struct {
    char name[128];
    char path[512];
    bool is_default;
    bool is_custom;
} PackEntry;

typedef struct {
    char id[128];
    char name[128];
    char comment[256];
    char exec[512];
    char icon[128];
    char categories[160];
    char desktop_path[512];
    char pkg_name[128];
    char pkg_ver[64];
    bool is_core_protected;
} GuiAppInfo;

typedef struct {
    /* User & OS Info */
    char user_name[64];
    char home_dir[512];
    char os_pretty[96];

    /* Persistent Settings (~/.config/hikmah/taskbar.conf + GTK + XFCE + XFWM4) */
    bool dark_theme;            /* Strictly Adwaita (false) or Adwaita-dark (true) */
    char accent_color[16];      /* Global System Accent Color (default #3b82f6) */
    bool use_custom_color;
    char custom_color[16];
    bool locked;
    bool enable_hover_peek;
    bool dnd_enabled;
    int power_mode;
    bool eye_comfort_on;
    bool airplane_on;
    bool location_on;
    char hotspot_ssid[64];
    char hotspot_pass[64];
    char hotspot_sec[32];

    char icon_theme_pref[128];
    char icon_theme_active[128];
    char cursor_theme[128];
    int cursor_size;
    char font_name[128];
    char wallpaper[512];
    int wallpaper_style;

    /* Hardware presence */
    bool has_wifi;
    bool has_bt;
    bool has_battery;
    bool has_brightness;
    bool has_location;

    /* Core Responsive Window & Navigation */
    GtkCssProvider *css_provider;
    GtkWidget *win;
    GtkWidget *root_box;
    GtkWidget *top_bar;
    GtkWidget *back_btn;
    GtkWidget *top_title_lbl;
    GtkWidget *content_split;
    GtkWidget *sidebar_wrap;
    GtkWidget *search_entry;
    GtkWidget *nav_list;
    GtkWidget *right_wrap;
    GtkWidget *page_stack;

    bool narrow_mode;
    bool mobile_in_detail;
    char active_key[128];
    char active_title[128];

    /* Navigation items & XFCE Embedded Modules */
    NavEntry navs[MAX_NAV_ITEMS];
    int nav_count;
    XfceModule xfce_mods[MAX_XFCE_MODS];
    int xfce_count;

    /* Embedded XFCE GtkSocket host + Password Lock Gate */
    GtkWidget *xfce_page_box;
    GtkWidget *xfce_hdr_lbl;
    GtkWidget *xfce_sub_bar;      /* Optional quick controls (e.g. Brightness/Eye Comfort on Display) */
    GtkWidget *xfce_lock_box;     /* Password gate for Window Manager settings */
    GtkWidget *xfce_pass_entry;
    GtkWidget *xfce_pass_err_lbl;
    GtkWidget *xfce_socket_wrap;
    GtkWidget *xfce_cur_socket;
    GPid xfce_child_pid;
    int pending_locked_mod;
    bool wm_unlocked;

    /* Power page embedded XFCE power-manager socket */
    GtkWidget *pwr_xfce_wrap;
    GtkWidget *pwr_cur_socket;
    GPid pwr_child_pid;
    int pwr_xfce_idx;

    /* Appearance page widgets */
    GtkWidget *dark_card_btn;
    GtkWidget *light_card_btn;
    GtkWidget *wall_path_lbl;
    GtkWidget *wall_style_combo;
    GtkWidget *font_combo;
    GtkWidget *icon_list_box;
    GtkWidget *icon_status_lbl;
    GtkWidget *icon_del_btn;
    GtkWidget *cursor_list_box;
    GtkWidget *cursor_status_lbl;
    GtkWidget *cursor_del_btn;
    GtkWidget *cursor_size_combo;
    PackEntry icon_packs[MAX_PACKS];
    int icon_pack_count;
    char sel_icon_pack[128];
    PackEntry cursor_packs[MAX_PACKS];
    int cursor_pack_count;
    char sel_cursor_pack[128];

    /* Applications Manager page widgets */
    GuiAppInfo gui_apps[MAX_GUI_APPS];
    int gui_app_count;
    int sel_gui_app;
    GtkWidget *apps_search_entry;
    GtkWidget *apps_list_box;
    GtkWidget *app_det_box;
    GtkWidget *app_det_icon;
    GtkWidget *app_det_name;
    GtkWidget *app_det_desc;
    GtkWidget *app_det_meta;
    GtkWidget *app_btn_open;
    GtkWidget *app_btn_update;
    GtkWidget *app_btn_remove;

    /* System, Sound & Network live widgets */
    GtkWidget *vol_scale;
    GtkWidget *vol_pct_lbl;
    GtkWidget *mic_scale;
    GtkWidget *mic_pct_lbl;
    GtkWidget *net_status_lbl;
    GtkWidget *net_ip_lbl;
    GtkWidget *bt_status_lbl;
    GtkWidget *time_live_lbl;
    GtkWidget *tz_combo;
    GtkWidget *upd_status_lbl;
    GtkWidget *privacy_status_lbl;
    bool updating_ui;
} HikmahSettings;

/* Core utility & whole-system theme enforcement API (hikmah-settings.c) */
void hs_spawn_bg(const char *cmd);
void hs_run_capture(const char *cmd, char *out, size_t out_sz);
void hs_ensure_dirs(HikmahSettings *hs);
void hs_load_config(HikmahSettings *hs);
void hs_save_and_enforce(HikmahSettings *hs);
void hs_apply_app_css(HikmahSettings *hs);
void hs_resolve_smart_icon_theme(HikmahSettings *hs);
void hs_show_alert(HikmahSettings *hs, GtkMessageType type, const char *title, const char *msg);
void hs_spawn_xfce_into_box(HikmahSettings *hs, int mod_idx, GtkWidget *wrap, GtkWidget **out_sock, GPid *out_pid);
void hs_stop_child_in_box(GtkWidget *wrap, GtkWidget **sock_ptr, GPid *pid_ptr);

/* Shared UI Builders (hikmah-settings.c) */
GtkWidget *hs_wrap_page(const char *title, const char *subtitle, GtkWidget **out_inner);
GtkWidget *hs_make_group_lbl(const char *text);
GtkWidget *hs_make_card(void);
void hs_add_card_sep(GtkWidget *card);
GtkWidget *hs_make_row_text(const char *title, const char *sub);
GtkWidget *hs_make_switch_row(const char *title, const char *sub, bool active, GCallback cb, gpointer data);
GtkWidget *hs_make_icon(const char *name, int px);

/* Page Builders */
GtkWidget *hs_build_appearance_page(HikmahSettings *hs);
void hs_refresh_icon_and_cursor_lists(HikmahSettings *hs);

GtkWidget *hs_build_apps_page(HikmahSettings *hs);
void hs_refresh_apps_list(HikmahSettings *hs);

GtkWidget *hs_build_network_page(HikmahSettings *hs);
GtkWidget *hs_build_taskbar_page(HikmahSettings *hs);
GtkWidget *hs_build_sound_page(HikmahSettings *hs);
GtkWidget *hs_build_power_page(HikmahSettings *hs);
void hs_activate_power_embed(HikmahSettings *hs);
GtkWidget *hs_build_accounts_page(HikmahSettings *hs);
GtkWidget *hs_build_time_page(HikmahSettings *hs);
GtkWidget *hs_build_updates_page(HikmahSettings *hs);
GtkWidget *hs_build_about_page(HikmahSettings *hs);

#endif /* HIKMAH_SETTINGS_H */
