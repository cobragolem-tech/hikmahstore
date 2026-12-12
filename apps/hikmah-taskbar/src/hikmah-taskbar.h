#ifndef HIKMAH_TASKBAR_H
#define HIKMAH_TASKBAR_H

#define _GNU_SOURCE
#define WNCK_I_KNOW_THIS_IS_UNSTABLE

#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <gdk/gdkkeysyms.h>
#include <glib-unix.h>
#include <libwnck/libwnck.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/Xcomposite.h>
#include <cairo/cairo-xlib.h>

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
#define MAX_RECENTS      32

typedef enum {
    SM_VIEW_DEFAULT = 0,   /* Top 4 Recent + Separator + Pinned Start Apps */
    SM_VIEW_ALL_AZ  = 1,   /* A-Z Grouped All Programs */
    SM_VIEW_AZ_GRID = 2,   /* Alphabet Jump Grid (#, A-Z) */
    SM_VIEW_SEARCH  = 3    /* Universal Search: Programs + Divider + Files */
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
    char app_id[128];
    int count;
    long last_used;
} RecentEntry;

typedef struct {
    /* Screen & responsive metrics */
    int mon_x, mon_y, mon_w, mon_h;
    int bar_h;
    int icon_px;
    bool has_xcomposite;

    /* Persistent settings (~/.config/hikmah/taskbar.conf) */
    bool dark_theme;
    bool use_custom_color;
    char custom_color[16];
    bool locked;
    bool enable_hover_peek;
    bool dnd_enabled;

    /* Dynamic CSS provider */
    GtkCssProvider *css_provider;

    /* Taskbar widgets */
    GtkWidget *bar_win;
    GtkWidget *bar_root;
    GtkWidget *start_btn;
    GtkWidget *dock_box;
    GtkWidget *clk_time_lbl;
    GtkWidget *clk_date_lbl;
    GtkWidget *notif_badge_lbl;
    GtkWidget *peek_btn;
    guint peek_hover_timer;
    bool peek_hover_active;

    /* Live Direct-Slide Drag State (Taskbar only) */
    bool drag_pressed;
    bool drag_active;
    bool drag_just_finished;
    double drag_start_x;
    GtkWidget *drag_btn;
    char drag_key[128];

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

    /* Calendar + Notification Center flyout */
    GtkWidget *cal_win;
    GtkWidget *cal_big_time;
    GtkWidget *cal_big_date;
    GtkWidget *notif_list_box;
    GtkWidget *dnd_switch;
    gint64 last_cal_close_us;
    int cal_target_x, cal_target_y;
    NotifItem notifs[MAX_NOTIFS];
    int notif_count;
    guint32 next_notif_id;
    guint dbus_owner_id;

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
    GtkWidget *sm_all_btn;
    GtkWidget *sm_all_lbl;
    StartViewMode sm_view;
    bool sm_ctx_open;
    gint64 last_menu_close_us;
    int sm_target_x, sm_target_y;
    GtkWidget *az_letter_headers[27]; /* 0='#', 1..26='A'..'Z' */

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
} HikmahShell;

/* Shared utility & sync API (hikmah-taskbar.c) */
void hikmah_ensure_config_dir(HikmahShell *sh);
void hikmah_spawn_detached(const char *cmd);
void hikmah_open_folder(const char *path);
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

/* Start Menu module API (hikmah-startmenu.c) */
void hikmah_startmenu_init(HikmahShell *sh);
void hikmah_startmenu_toggle(HikmahShell *sh);
void hikmah_startmenu_hide(HikmahShell *sh);
void hikmah_startmenu_record_launch(HikmahShell *sh, const char *app_id);

#endif /* HIKMAH_TASKBAR_H */
