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
#define HIKMAH_OS_VER        "2.0 (Zahida)"
#define HIKMAH_SHELL_VER     "2.8.6"
#define HIKMAH_SET_VER       "2.1.3"

#define MAX_XFCE_MODS        32
#define MAX_NAV_ITEMS        64
#define MAX_PACKS            96
#define MAX_GUI_APPS         220

typedef struct {
    char id[128];
    char name[128];
    char comment[256];
    char exec[256];
    char icon[128];
    bool pluggable;
    bool requires_pass;
    bool claimed;
} XfceModule;

typedef struct {
    char key[128];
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
    char pkg_size_kb[32];
    char avail_ver[64];
    bool has_update;
    bool is_core_protected;
} GuiAppInfo;

typedef struct {
    char user_name[64];
    char home_dir[512];
    char os_id[64];
    char os_name[96];
    char os_pretty[128];
    char os_version[96];
    char os_logo[128];
    char debian_ver[64];
    int theme_ping_pong;

    bool dark_theme;
    char accent_color[16];
    bool use_custom_color;
    char custom_color[16];
    bool locked;
    bool enable_hover_peek;
    bool dnd_enabled;
    int power_mode;
    bool eye_comfort_on;
    bool airplane_on;
    bool location_on;
    bool use_24h;
    bool dim_wallpaper_dark;
    int screen_timeout_sec;
    int screensaver_mode;
    int desktop_icon_size;
    int display_zoom_pct;
    int brightness_pct;
    char hotspot_ssid[64];
    char hotspot_pass[64];
    char hotspot_sec[32];

    char icon_theme_pref[128];
    char icon_theme_active[128];
    char cursor_theme[128];
    int cursor_size;
    char font_family[96];
    int font_size;
    char font_name[128];
    char wallpaper[512];
    char lock_wallpaper[512];
    int wallpaper_style;

    bool has_wifi;
    bool has_bt;
    bool has_battery;
    bool has_brightness;
    char backlight_dir[256];

    GtkCssProvider *css_provider;
    GtkWidget *win;
    GtkWidget *root_box;
    GtkWidget *top_bar;
    GtkWidget *back_btn;
    GtkWidget *top_title_lbl;
    GtkWidget *content_split;
    GtkWidget *sidebar_wrap;
    GtkWidget *search_entry;
    GtkWidget *search_clear_btn;
    GtkWidget *hr_rows[16];
    int hr_count;
    GtkWidget *nav_list;
    GtkWidget *right_wrap;
    GtkWidget *page_stack;

    bool narrow_mode;
    bool mobile_in_detail;
    char active_key[128];
    char active_title[128];

    NavEntry navs[MAX_NAV_ITEMS];
    int nav_count;
    XfceModule xfce_mods[MAX_XFCE_MODS];
    int xfce_count;

    int idx_display;
    int idx_power;
    int idx_access;
    int idx_mouse;
    int idx_keyboard;

    GtkWidget *xfce_page_box;
    GtkWidget *xfce_hdr_lbl;
    GtkWidget *xfce_back_btn;
    char xfce_return_page[64];
    GtkWidget *xfce_lock_box;
    GtkWidget *xfce_pass_entry;
    GtkWidget *xfce_pass_err_lbl;
    GtkWidget *xfce_socket_wrap;
    GtkWidget *xfce_cur_socket;
    GPid xfce_child_pid;
    int pending_locked_mod;
    bool wm_unlocked;

    GtkWidget *pwr_xfce_wrap;
    GtkWidget *pwr_cur_socket;
    GPid pwr_child_pid;

    GtkWidget *conn_stack;
    GtkWidget *conn_wifi_sub;
    GtkWidget *conn_bt_sub;
    GtkWidget *conn_eth_sub;
    GtkWidget *conn_hs_sub;
    GtkWidget *wifi_sw;
    GtkWidget *wifi_status_lbl;
    GtkWidget *wifi_list_box;
    GtkWidget *bt_sw;
    GtkWidget *bt_status_lbl;
    GtkWidget *bt_list_box;
    GtkWidget *eth_status_lbl;
    GtkWidget *eth_ip_lbl;
    GtkWidget *hs_sw;
    GtkWidget *hs_ssid_entry;
    GtkWidget *hs_pass_entry;
    GtkWidget *hs_sec_combo;
    GtkWidget *hs_status_lbl;

    GtkWidget *disp_stack;
    GtkWidget *disp_dark_btn;
    GtkWidget *disp_light_btn;
    GtkWidget *disp_bright_scale;
    GtkWidget *disp_bright_lbl;
    GtkWidget *disp_res_combo;
    GtkWidget *disp_zoom_combo;
    GtkWidget *disp_timeout_sub;
    GtkWidget *disp_saver_sub;
    GtkWidget *disp_font_sub;
    GtkWidget *font_fam_combo;
    GtkWidget *font_step_btns[5];
    GtkWidget *font_cnt_lbl;
    GtkWidget *pal_btns[6];
    GtkWidget *wall_home_lbl;
    GtkWidget *wall_lock_lbl;
    GtkWidget *wall_style_combo;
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

    GtkWidget *apps_stack;
    GuiAppInfo gui_apps[MAX_GUI_APPS];
    int gui_app_count;
    int sel_gui_app;
    GtkWidget *apps_search_entry;
    GtkWidget *apps_refresh_btn;
    GtkWidget *apps_spinner;
    GtkWidget *apps_upd_status_lbl;
    bool apps_checking;
    GtkWidget *apps_list_box;
    GtkWidget *app_info_icon;
    GtkWidget *app_info_name;
    GtkWidget *app_info_status;
    GtkWidget *app_info_pkg;
    GtkWidget *app_info_ver;
    GtkWidget *app_info_size;
    GtkWidget *app_info_cat;
    GtkWidget *app_info_exec;
    GtkWidget *app_info_path;
    GtkWidget *app_btn_open;
    GtkWidget *app_btn_remove;
    GtkWidget *app_btn_update;
    GtkWidget *def_browser_combo;
    GtkWidget *def_fm_combo;
    GtkWidget *def_term_combo;
    GtkWidget *def_editor_combo;
    char def_br_ids[24][128]; int def_br_cnt;
    char def_fm_ids[24][128]; int def_fm_cnt;
    char def_tm_ids[24][128]; int def_tm_cnt;
    char def_ed_ids[24][128]; int def_ed_cnt;

    GtkWidget *gen_stack;
    GtkWidget *about_stack;
    GtkWidget *vol_scale;
    GtkWidget *vol_pct_lbl;
    GtkWidget *mic_scale;
    GtkWidget *mic_pct_lbl;
    GtkWidget *time_live_lbl;
    GtkWidget *tz_combo;
    GtkWidget *lang_os_combo;
    GtkWidget *lang_app_combo;
    GtkWidget *lang_app_loc_combo;
    GtkWidget *upd_status_lbl;
    GtkWidget *upd_spinner;
    GtkWidget *upd_check_btn;
    GtkWidget *upd_install_btn;
    bool upd_checking;
    GtkWidget *pwr_mode_btns[3];
    GtkWidget *privacy_status_lbl;

    bool updating_ui;
} HikmahSettings;

void hs_spawn_bg(const char *cmd);
void hs_run_capture(const char *cmd, char *out, size_t out_sz);
void hs_ensure_dirs(HikmahSettings *hs);
void hs_load_config(HikmahSettings *hs);
void hs_save_and_enforce(HikmahSettings *hs);
void hs_apply_app_css(HikmahSettings *hs);
void hs_resolve_smart_icon_theme(HikmahSettings *hs);
void hs_show_alert(HikmahSettings *hs, GtkMessageType type, const char *title, const char *msg);
bool hs_verify_sudo_pass(const char *pass);
bool hs_prompt_password(HikmahSettings *hs, const char *title, const char *prompt, char *out_pw, size_t sz);
void hs_spawn_xfce_into_box(HikmahSettings *hs, int mod_idx, GtkWidget *wrap, GtkWidget **out_sock, GPid *out_pid);
void hs_stop_child_in_box(GtkWidget *wrap, GtkWidget **sock_ptr, GPid *pid_ptr);
void hs_open_embedded_xfce(HikmahSettings *hs, int mod_idx, const char *return_page_key);

GtkWidget *hs_wrap_page(const char *title, const char *subtitle, GtkWidget **out_inner);
GtkWidget *hs_wrap_subpage(const char *title, GCallback back_cb, gpointer back_data, GtkWidget **out_inner);
GtkWidget *hs_make_group_lbl(const char *text);
GtkWidget *hs_make_card(void);
void hs_add_card_sep(GtkWidget *card);
GtkWidget *hs_make_row_text(const char *title, const char *sub);
GtkWidget *hs_make_switch_row(const char *title, const char *sub, bool active, GCallback cb, gpointer data);
GtkWidget *hs_make_icon_switch_row(const char *icon_name, const char *title, const char *sub, bool active, GCallback cb, gpointer data);
GtkWidget *hs_make_drill_row(const char *icon_name, const char *title, const char *sub, GtkWidget **out_sub_lbl, GCallback cb, gpointer data);
GtkWidget *hs_make_icon(const char *name, int px);
GtkWidget *hs_make_nav_badge_icon(const char *icon_name, const char *bg_css_class);

GtkWidget *hs_build_connections_page(HikmahSettings *hs);
void hs_connections_on_enter(HikmahSettings *hs);

GtkWidget *hs_build_sound_page(HikmahSettings *hs);
GtkWidget *hs_build_notifications_page(HikmahSettings *hs);
GtkWidget *hs_build_display_page(HikmahSettings *hs);
GtkWidget *hs_build_wallpaper_page(HikmahSettings *hs);
void hs_wallpaper_on_enter(HikmahSettings *hs);
void hs_palette_refresh_ui(HikmahSettings *hs);
GtkWidget *hs_build_themes_page(HikmahSettings *hs);
void hs_refresh_icon_and_cursor_lists(HikmahSettings *hs);
GtkWidget *hs_build_desktop_page(HikmahSettings *hs);

GtkWidget *hs_build_apps_page(HikmahSettings *hs);
void hs_apps_on_enter(HikmahSettings *hs);

GtkWidget *hs_build_power_page(HikmahSettings *hs);
void hs_activate_power_embed(HikmahSettings *hs);
void hs_power_refresh_ui(HikmahSettings *hs);
GtkWidget *hs_build_general_page(HikmahSettings *hs);
GtkWidget *hs_build_advanced_page(HikmahSettings *hs);
GtkWidget *hs_build_accounts_page(HikmahSettings *hs);
GtkWidget *hs_build_updates_page(HikmahSettings *hs);
GtkWidget *hs_build_about_page(HikmahSettings *hs);

#endif /* HIKMAH_SETTINGS_H */
