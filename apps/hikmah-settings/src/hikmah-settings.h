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
#include <time.h>
#include <unistd.h>

#define START_ICON_PATH      "/usr/share/hikmah/icons/hikmah-start.png"
#define DEFAULT_ICON_THEME   "Tango"
#define DEFAULT_CURSOR_THEME "Adwaita"
#define DEFAULT_WALLPAPER    "/usr/share/hikmah/wallpapers/hikmah-dark.png"
#define MAX_XFCE_MODS        32
#define MAX_NAV_ITEMS        64
#define MAX_PACKS            96

typedef struct {
    char id[128];
    char name[128];
    char comment[256];
    char exec[256];
    char icon[128];
    bool pluggable;
} XfceModule;

typedef struct {
    char key[128];      /* "appearance", "taskbar", ..., or "xfce:<id>" */
    char title[128];
    char subtitle[192];
    char keywords[256];
    GtkWidget *row;
    bool is_xfce;
    int xfce_idx;
} NavEntry;

typedef struct {
    char name[128];     /* Directory name under /usr/share/icons or ~/.local/share/icons */
    char path[512];
    bool is_default;    /* Tango (icons) or Adwaita (cursors) — cannot be deleted */
    bool is_custom;     /* Installed in ~/.local/share/icons or marked custom */
} PackEntry;

typedef struct {
    /* User & OS Info */
    char user_name[64];
    char home_dir[512];
    char os_pretty[96];

    /* Persistent Settings (~/.config/hikmah/taskbar.conf + gtk-3.0 + xfconf) */
    bool dark_theme;            /* Strictly Adwaita (false) or Adwaita-dark (true) */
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

    char icon_theme_pref[128];  /* User's preferred icon pack base name (default: Tango) */
    char icon_theme_active[128];/* Resolved active pack (after auto Light/Dark pairing) */
    char cursor_theme[128];     /* Default: Adwaita */
    int cursor_size;            /* 24, 32, or 48 */
    char font_name[128];        /* e.g., "DejaVu Sans 10" */
    char wallpaper[512];
    int wallpaper_style;        /* 5=Zoom, 4=Scaled, 3=Stretched, 1=Centered, 2=Tiled */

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

    bool narrow_mode;           /* TRUE when width < 720px (Android vertical single-pane) */
    bool mobile_in_detail;      /* TRUE when narrow_mode is showing right pane with Back bar */
    char active_key[128];
    char active_title[128];

    /* Navigation items & XFCE Embedded Modules */
    NavEntry navs[MAX_NAV_ITEMS];
    int nav_count;
    XfceModule xfce_mods[MAX_XFCE_MODS];
    int xfce_count;

    /* Embedded XFCE GtkSocket host */
    GtkWidget *xfce_page_box;
    GtkWidget *xfce_hdr_lbl;
    GtkWidget *xfce_socket_wrap;
    GtkWidget *xfce_cur_socket;
    GPid xfce_child_pid;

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

    /* System & Network live labels/controls */
    GtkWidget *res_combo;
    GtkWidget *vol_scale;
    GtkWidget *vol_pct_lbl;
    GtkWidget *bright_scale;
    GtkWidget *bright_pct_lbl;
    GtkWidget *net_status_lbl;
    GtkWidget *net_ip_lbl;
    GtkWidget *wifi_list_box;
    GtkWidget *bt_list_box;
    GtkWidget *time_live_lbl;
    GtkWidget *tz_combo;
    GtkWidget *upd_status_lbl;
    GtkWidget *privacy_status_lbl;
    bool updating_ui;
} HikmahSettings;

/* Core utility & theme enforcement API (hikmah-settings.c) */
void hs_spawn_bg(const char *cmd);
void hs_run_capture(const char *cmd, char *out, size_t out_sz);
void hs_ensure_dirs(HikmahSettings *hs);
void hs_load_config(HikmahSettings *hs);
void hs_save_and_enforce(HikmahSettings *hs);
void hs_apply_app_css(HikmahSettings *hs);
void hs_resolve_smart_icon_theme(HikmahSettings *hs);
void hs_show_alert(HikmahSettings *hs, GtkMessageType type, const char *title, const char *msg);

/* Shared UI Builders (hikmah-settings.c) */
GtkWidget *hs_wrap_page(const char *title, const char *subtitle, GtkWidget **out_inner);
GtkWidget *hs_make_group_lbl(const char *text);
GtkWidget *hs_make_card(void);
void hs_add_card_sep(GtkWidget *card);
GtkWidget *hs_make_row_text(const char *title, const char *sub);
GtkWidget *hs_make_switch_row(const char *title, const char *sub, bool active, GCallback cb, gpointer data);
GtkWidget *hs_make_icon(const char *name, int px);

/* Page Builders (page_appearance.c & page_system.c) */
GtkWidget *hs_build_appearance_page(HikmahSettings *hs);
void hs_refresh_icon_and_cursor_lists(HikmahSettings *hs);

GtkWidget *hs_build_taskbar_page(HikmahSettings *hs);
GtkWidget *hs_build_network_page(HikmahSettings *hs);
GtkWidget *hs_build_bluetooth_page(HikmahSettings *hs);
GtkWidget *hs_build_display_sound_page(HikmahSettings *hs);
GtkWidget *hs_build_power_page(HikmahSettings *hs);
GtkWidget *hs_build_accessibility_page(HikmahSettings *hs);
GtkWidget *hs_build_accounts_page(HikmahSettings *hs);
GtkWidget *hs_build_time_page(HikmahSettings *hs);
GtkWidget *hs_build_updates_page(HikmahSettings *hs);
GtkWidget *hs_build_about_page(HikmahSettings *hs);

#endif /* HIKMAH_SETTINGS_H */
