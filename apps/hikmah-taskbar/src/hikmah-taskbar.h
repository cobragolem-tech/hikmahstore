#ifndef HIKMAH_TASKBAR_H
#define HIKMAH_TASKBAR_H

#define _GNU_SOURCE
#define WNCK_I_KNOW_THIS_IS_UNSTABLE

#include <gtk/gtk.h>
#include <gtk/gtkx.h>
#include <gdk/gdkx.h>
#include <gdk/gdkkeysyms.h>
#include <glib-unix.h>
#include <libwnck/libwnck.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/Xcomposite.h>

#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define START_ICON_PATH  "/usr/share/hikmah/icons/hikmah-start.png"
#define MARKAZ_ICON_PNG  "/usr/share/hikmah/icons/markaz.png"
#define MAX_APPS         160
#define MAX_PINS         48
#define MAX_GROUPS       64
#define MAX_GROUP_WINS   32
#define MAX_NOTIFS       24
#define MAX_TOASTS       4
#define MAX_RECENTS      32

typedef enum {
    SM_VIEW_DEFAULT = 0,
    SM_VIEW_ALL_AZ  = 1,
    SM_VIEW_AZ_GRID = 2,
    SM_VIEW_SEARCH  = 3
} StartViewMode;

typedef struct {
    char id[128];
    char name[128];
    char exec[512];
    char icon[128];
    char wm_class[128];
    char category[128];
    char desktop_path[512];
    bool is_settings;
} AppEntry;

typedef struct {
    char key[128];
    char display_name[128];
    char exec_cmd[512];
    char icon_name[128];
    bool pinned;
    WnckWindow *wins[MAX_GROUP_WINS];
    int win_count;
    bool has_active;
    bool all_minimized;
} TaskGroup;

typedef struct {
    guint32 id;
    char app_name[96];
    char summary[160];
    char body[320];
    char time_str[16];
} NotifItem;

typedef struct {
    guint32 id;
    char app_name[96];
    char app_icon[128];
    char summary[160];
    char body[320];
    char time_str[16];
    guint expire_timer;
    bool swiping;
    double swipe_start_x;
} ToastItem;

typedef struct {
    char key[128];
    GtkWidget *btn;
    double cur_x;
    double target_x;
    int width;
} DockAnimSlot;

typedef struct {
    char app_id[128];
    int count;
    long last_used;
} RecentEntry;

typedef struct {
    /* Screen & responsive metrics */
    int mon_x, mon_y, mon_w, mon_h;
    int bar_h;
    int actual_bar_h;
    int icon_px;
    bool has_xcomposite;

    /* Global Super key keycodes */
    KeyCode super_l_kc;
    KeyCode super_r_kc;

    /* Persistent settings (~/.config/hikmah/taskbar.conf) */
    bool dark_theme;
    char accent_color[16];
    bool use_custom_color;
    char custom_color[16];
    bool locked;
    bool enable_hover_peek;
    bool dnd_enabled;
    bool use_24h;

    /* Dynamic CSS provider */
    GtkCssProvider *css_provider;

    /* Taskbar widgets */
    GtkWidget *bar_win;
    GtkWidget *bar_root;
    GtkWidget *start_btn;
    GtkWidget *dock_box;
    GtkWidget *tray_box;
    GtkWidget *overflow_btn;
    GtkWidget *overflow_win;
    GtkWidget *overflow_box;
    GtkWidget *overflow_hdr_lbl;
    int overflow_start_idx;
    bool overflow_ctx_open;
    guint overflow_focus_hide_timer;
    gint64 last_overflow_close_us;
    gint64 overflow_opened_us;
    int ov_last_w, ov_last_h;
    GtkWidget *clk_time_lbl;
    GtkWidget *clk_date_lbl;
    GtkWidget *notif_badge_lbl;
    GtkWidget *peek_btn;
    guint peek_hover_timer;
    bool peek_hover_active;

    /* Smooth 60 FPS Live-Slide Drag & Layout Animation (GtkFixed Dock) */
    DockAnimSlot dock_slots[MAX_GROUPS];
    int dock_slot_count;
    bool drag_pressed;
    bool drag_active;
    bool drag_just_finished;
    int drag_slot_idx;
    double drag_start_x;
    double drag_orig_slot_x;
    GtkWidget *drag_btn;
    char drag_key[128];
    guint dock_anim_timer;

    /* Debounced Dock Rebuild */
    guint rebuild_idle_id;

    /* Live Hover Preview popup */
    GtkWidget *preview_win;
    GtkWidget *preview_box;
    char preview_group_key[128];
    guint preview_show_timer;
    guint preview_hide_timer;
    bool pointer_in_preview;
    bool pointer_in_dock_btn;
    char pending_hover_key[128];
    GtkWidget *pending_hover_btn;
    int prev_x, prev_y, prev_w, prev_h;

    /* Persistent Control Center prefs */
    int power_mode;         /* 0=Power Saving, 1=Normal, 2=Performance */
    bool eye_comfort_on;
    bool airplane_on;
    bool location_on;
    char hotspot_ssid[64];
    char hotspot_pass[64];
    char hotspot_sec[32];

    /* Live Hardware Presence & Telemetry (probed by hikmah-controlcenter.c) */
    bool has_wifi;
    bool has_bt;
    bool has_battery;
    bool has_brightness;
    bool has_location;
    bool wifi_on;
    bool wifi_connected;
    char wifi_ssid[128];
    int wifi_signal;
    bool eth_connected;
    char eth_ifname[64];
    char eth_ip[64];
    bool bt_on;
    bool bt_connected;
    char bt_dev_name[128];
    bool hotspot_on;
    int volume_pct;
    bool volume_muted;
    bool has_alsa;
    int brightness_pct;
    char backlight_dir[256];
    int bat_pct;
    bool bat_charging;
    char bat_time_str[64];

    /* Taskbar Control Center Pill (Right side, left of Clock) */
    GtkWidget *cc_pill_ev;
    GtkWidget *cc_pill_bt_ev;
    GtkWidget *cc_pill_bt_img;
    GtkWidget *cc_pill_eth_ev;
    GtkWidget *cc_pill_eth_img;
    GtkWidget *cc_pill_wifi_ev;
    GtkWidget *cc_pill_wifi_img;
    GtkWidget *cc_pill_air_ev;
    GtkWidget *cc_pill_air_img;
    GtkWidget *cc_pill_vol_ev;
    GtkWidget *cc_pill_vol_img;
    GtkWidget *cc_pill_bat_ev;
    GtkWidget *cc_pill_bat_img;
    GtkWidget *cc_pill_bat_lbl;

    /* Custom Above-Taskbar Ghost Tooltip (ALWAYS opens cleanly above taskbar top edge!) */
    GtkWidget *cc_tip_win;
    GtkWidget *cc_tip_lbl;
    GtkWidget *cc_tip_anchor;
    guint cc_tip_timer;

    /* Control Center Popup Window (Windows 10 Metro Classic) */
    GtkWidget *cc_win;
    GtkWidget *cc_stack;
    GtkWidget *cc_tiles_grid;
    GtkWidget *cc_bright_row;
    GtkWidget *cc_bright_scale;
    GtkWidget *cc_bright_pct_lbl;
    GtkWidget *cc_vol_icon_btn;
    GtkWidget *cc_vol_img;
    GtkWidget *cc_vol_scale;
    GtkWidget *cc_vol_pct_lbl;
    GtkWidget *cc_foot_bat_box;
    GtkWidget *cc_foot_bat_img;
    GtkWidget *cc_foot_bat_lbl;
    GtkWidget *cc_foot_pwr_btn;
    GtkWidget *cc_wifi_list;
    GtkWidget *cc_wifi_sw;
    GtkWidget *cc_wifi_status_lbl;
    GtkWidget *cc_bt_list;
    GtkWidget *cc_bt_sw;
    GtkWidget *cc_bt_status_lbl;
    GtkWidget *cc_hs_sw;
    GtkWidget *cc_hs_ssid_entry;
    GtkWidget *cc_hs_pass_entry;
    GtkWidget *cc_hs_sec_combo;
    GtkWidget *cc_hs_status_lbl;
    GtkWidget *cc_pwr_cards[3];
    bool cc_updating_ui;
    bool cc_ctx_open;
    guint cc_focus_hide_timer;
    gint64 cc_opened_us;
    gint64 last_cc_close_us;
    int cc_last_w, cc_last_h;

    /* Hidden Status Tray (Up Arrow — Persistent XEmbed Background Apps + Scroll!) */
    GtkWidget *tray_arrow_btn;
    GtkWidget *tray_popup_win;
    GtkWidget *tray_scroll;
    GtkWidget *tray_grid;
    GtkWidget *tray_empty_lbl;
    gint64 last_tray_close_us;
    gint64 tray_opened_us;
    guint tray_focus_hide_timer;
    int tray_last_w, tray_last_h;
    Window xtray_clients[64];
    GtkWidget *xtray_cells[64];
    GtkWidget *xtray_socks[64];
    int xtray_count;
    bool tray_shutting_down;
    Atom atom_tray_sel;
    Atom atom_tray_opcode;

    /* Calendar + Notification Center flyout */
    gint64 cal_opened_us;
    GtkWidget *cal_win;
    GtkWidget *cal_big_time;
    GtkWidget *cal_big_date;
    GtkWidget *notif_list_box;
    GtkWidget *dnd_switch;
    gint64 last_cal_close_us;
    guint cal_focus_hide_timer;
    int cal_last_placed_w, cal_last_placed_h;
    NotifItem notifs[MAX_NOTIFS];
    int notif_count;
    guint32 next_notif_id;
    guint dbus_owner_id;

    /* Android-style Compact Bottom-Right Notification Toast Stack (Max 4) */
    GtkWidget *toast_win;
    GtkWidget *toast_box;
    ToastItem toasts[MAX_TOASTS];
    int toast_count;
    int toast_last_w, toast_last_h;

    /* Taskbar Settings & User Profile dialogs */
    GtkWidget *settings_win;
    GtkWidget *set_dark_btn;
    GtkWidget *set_light_btn;
    GtkWidget *profile_win;

    /* Start Menu widgets (implemented in hikmah-startmenu.c) */
    GtkWidget *menu_win;
    GtkWidget *sm_scroll;
    GtkWidget *sm_list_box;
    GtkWidget *sm_search_entry;
    GtkWidget *sm_search_ph_lbl;
    GtkWidget *sm_all_btn;
    GtkWidget *sm_all_lbl;
    StartViewMode sm_view;
    bool sm_ctx_open;
    guint sm_focus_hide_timer;
    gint64 last_menu_close_us;
    int sm_last_placed_w, sm_last_placed_h;
    GtkWidget *az_letter_headers[27];

    /* Start Menu Full Keyboard Navigation (Tab Zones + Arrows + Enter) */
    int sm_kb_zone;         /* 0=Search, 1=AppList, 2=AllBtn, 3=RightPane, 4=ShutDown, 5=PowerArrow */
    GtkWidget *sm_rows[MAX_APPS];
    int sm_row_count;
    int sm_sel_idx;
    GtkWidget *sm_right_items[24];
    int sm_right_count;
    int sm_right_idx;
    GtkWidget *sm_sd_main_btn;
    GtkWidget *sm_sd_arr_btn;
    gint64 sm_opened_us;

    /* Start Menu Persistent Pins & Auto-Recent Apps */
    char sm_pins[MAX_PINS][128];
    int sm_pin_count;
    RecentEntry recents[MAX_RECENTS];
    int recent_count;

    /* Core Data */
    WnckScreen *wnck_screen;
    AppEntry apps[MAX_APPS];
    int app_count;

    char tb_pins[MAX_PINS][128];
    int tb_pin_count;

    char group_order[MAX_GROUPS][128];
    int group_order_count;
    TaskGroup groups[MAX_GROUPS];
    int group_count;

    char user_name[64];
    char home_dir[512];
    char os_pretty[64];
} HikmahShell;

/* Shared utility & sync API (hikmah-taskbar.c) */
int hikmah_effective_bar_h(HikmahShell *sh);
void hikmah_ensure_config_dir(HikmahShell *sh);
void hikmah_spawn_detached(const char *cmd);
void hikmah_open_folder(const char *path);
const char *hikmah_terminal_cmd(void);
GtkWidget *hikmah_make_icon(const char *icon_name, int px);
void hikmah_destroy_menu_deferred(GtkWidget *menu);
void hikmah_load_applications(HikmahShell *sh);
const AppEntry *hikmah_find_app_by_id(HikmahShell *sh, const char *id);
bool hikmah_is_taskbar_pinned(HikmahShell *sh, const char *key);
void hikmah_toggle_taskbar_pin(HikmahShell *sh, const char *key);
void hikmah_apply_theme_css(HikmahShell *sh);
void hikmah_save_config(HikmahShell *sh);
void hikmah_open_taskbar_settings(HikmahShell *sh);
void hikmah_open_user_profile(HikmahShell *sh);
void hikmah_hide_popups_except(HikmahShell *sh, const char *keep);
void hikmah_schedule_rebuild_dock(HikmahShell *sh);

/* Shared Sync Helpers (hikmah-taskbar.c) */
void hikmah_sync_dnd_ui(HikmahShell *sh);
void hikmah_run_cmd_capture(const char *cmd, char *out, size_t out_sz);

/* Control Center module API (hikmah-controlcenter.c) */
void hikmah_cc_init(HikmahShell *sh);
GtkWidget *hikmah_cc_build_pill(HikmahShell *sh);
void hikmah_cc_toggle(HikmahShell *sh);
void hikmah_cc_hide(HikmahShell *sh);
void hikmah_cc_refresh_all(HikmahShell *sh);

/* Start Menu module API (hikmah-startmenu.c) */
void hikmah_startmenu_init(HikmahShell *sh);
void hikmah_startmenu_toggle(HikmahShell *sh);
void hikmah_startmenu_hide(HikmahShell *sh);
void hikmah_startmenu_record_launch(HikmahShell *sh, const char *app_id);

#endif /* HIKMAH_TASKBAR_H */
