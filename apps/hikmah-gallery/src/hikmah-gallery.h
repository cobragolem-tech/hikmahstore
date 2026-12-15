#ifndef HIKMAH_GALLERY_H
#define HIKMAH_GALLERY_H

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

#define HG_VER            "1.0.2"
#define HG_DEFAULT_ACCENT "#0078d7"
#define HG_MAX_ITEMS      4096
#define HG_MAX_ALBUMS     256
#define HG_THUMB_SZ       168

typedef enum {
    NAV_PICTURES = 0,
    NAV_ALBUMS   = 1,
    NAV_ALBUM_IN = 2,
    NAV_VIDEOS   = 3,
    NAV_FAVS     = 4,
    NAV_RECENT   = 5,
    NAV_PRIVATE  = 6,
    NAV_TRASH    = 7
} NavSection;

typedef enum {
    MEDIA_IMAGE = 0,
    MEDIA_VIDEO = 1
} MediaKind;

typedef struct {
    char filename[256];
    char fullpath[1024];
    char dirpath[768];
    char orig_path[1024];
    char format[16];
    MediaKind kind;
    time_t mtime;
    off_t size;
    int width;
    int height;
    double duration_sec;
    bool is_fav;
    bool selected;
} MediaItem;

typedef struct {
    char name[256];
    char dirpath[768];
    char cover_path[1024];
    MediaKind cover_kind;
    off_t cover_size;
    int count;
    time_t latest_mtime;
} AlbumItem;

typedef struct {
    int width;
    int height;
    char format[32];
    char date_taken[64];
    char camera[128];
    char gps[96];
    char video_codec[64];
    double duration_sec;
} MediaMeta;

typedef struct {
    int group_id;
    int item_idx;
} DupEntry;

typedef struct {
    GtkWidget *win;
    GtkWidget *overlay;
    GtkWidget *main_hbox;
    GtkWidget *left_spacer;
    GtkWidget *drawer_scrim;
    GtkWidget *sidebar_revealer;
    GtkWidget *sidebar_box;
    GtkWidget *btn_drawer_close;
    GtkWidget *nav_btns[8];

    GtkWidget *right_stack;
    GtkWidget *browse_box;
    GtkWidget *btn_menu;
    GtkWidget *btn_back_album;
    GtkWidget *lbl_header;
    GtkWidget *lbl_subcount;
    GtkWidget *search_entry;
    GtkWidget *sel_toolbar;
    GtkWidget *lbl_sel_count;
    GtkWidget *browse_scroll;
    GtkWidget *browse_event;
    GtkWidget *content_box;

    GtkWidget *viewer_overlay;
    GtkWidget *viewer_box;
    GtkWidget *lbl_view_title;
    GtkWidget *btn_view_info;
    GtkWidget *btn_view_fav;
    GtkWidget *view_scroll;
    GtkWidget *view_image_area;
    GtkWidget *info_popover;
    GtkWidget *lbl_info_body;
    GtkWidget *filmstrip_box;

    GtkCssProvider *css_prov;

    NavSection nav;
    char active_album_dir[768];
    char active_album_name[256];
    bool is_wide;
    bool is_maximized;
    bool in_viewer;
    bool select_mode;
    bool private_unlocked;
    bool slideshow_on;
    guint slideshow_tid;

    bool drag_selecting;
    double drag_x0, drag_y0, drag_x1, drag_y1;
    GtkWidget *rubber_overlay;

    int view_filtered_pos;
    GdkPixbuf *view_pixbuf;
    double view_zoom;
    int view_rot;

    char home_dir[512];
    char pic_dir[640];
    char shot_dir[640];
    char vid_dir[640];
    char data_dir[640];
    char trash_dir[640];
    char vault_dir[640];
    char thumb_dir[640];
    char conf_path[640];
    char fav_path[640];
    char sys_conf[640];
    time_t sys_mtime;
    bool sys_dark;
    char accent_hex[16];
    bool perm_granted;
    char vault_pin[32];

    MediaItem items[HG_MAX_ITEMS];
    int item_count;
    int filtered[HG_MAX_ITEMS];
    int filtered_count;
    AlbumItem albums[HG_MAX_ALBUMS];
    int album_count;

    char **clip_paths;
    int clip_count;
    bool clip_is_cut;
} GalApp;

extern volatile sig_atomic_t g_hg_reload_sys;

void hg_ensure_dirs(GalApp *app);
void hg_read_sys_theme(GalApp *app);
void hg_load_prefs(GalApp *app);
void hg_save_prefs(GalApp *app);
bool hg_is_image_ext(const char *name);
bool hg_is_video_ext(const char *name);
void hg_fmt_size(off_t sz, char *out, size_t n);
void hg_fmt_dur(double sec, char *out, size_t n);
void hg_day_label(time_t t, char *out, size_t n);

void hg_scan_all(GalApp *app);
void hg_scan_special_dir(GalApp *app, const char *dir, bool is_trash);
void hg_build_filtered(GalApp *app, const char *query);

bool hg_fav_toggle(GalApp *app, const char *path);
void hg_save_favs(GalApp *app);

GdkPixbuf *hg_get_thumb(GalApp *app, const MediaItem *it, int size);
void hg_read_metadata(const MediaItem *it, MediaMeta *meta);

bool hg_create_album(GalApp *app, const char *album_name, char *out_dir, size_t n);
bool hg_move_to_album(GalApp *app, const char *src_path, const char *dst_dir);
bool hg_copy_to_album(GalApp *app, const char *src_path, const char *dst_dir);
bool hg_move_to_trash(GalApp *app, const char *src_path);
bool hg_restore_from_trash(GalApp *app, const char *trash_file);
void hg_empty_trash(GalApp *app);
bool hg_move_to_vault(GalApp *app, const char *src_path);
bool hg_restore_from_vault(GalApp *app, const char *vault_file);

void hg_clipboard_set_files(GalApp *app, char **paths, int count, bool is_cut);
void hg_open_in_folder(GalApp *app, const char *path);
void hg_launch_video_external_fallback(const char *path);
int  hg_find_duplicates(GalApp *app, DupEntry *out, int max_out);

#endif
