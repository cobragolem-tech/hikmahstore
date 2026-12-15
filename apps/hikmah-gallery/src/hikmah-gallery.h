#ifndef HIKMAH_GALLERY_H
#define HIKMAH_GALLERY_H

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define HG_VER            "1.3.3"
#define HG_DEFAULT_ACCENT "#0078d7"
#define HG_MAX_ITEMS      4096
#define HG_MAX_ALBUMS     256
#define HG_THUMB_SZ       164
#define HG_MAX_TRACKS     32
#define HG_MAX_RENDER     300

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
    int id;
    char type[16];
    char label[128];
    bool selected;
} MpvTrack;

typedef struct {
    GtkWidget *root_box;
    GtkWidget *video_stage;
    GtkWidget *btn_play;
    GtkWidget *img_play;
    GtkWidget *seek_scale;
    GtkWidget *lbl_cur;
    GtkWidget *lbl_tot;
    GtkWidget *btn_mute;
    GtkWidget *img_mute;
    GtkWidget *vol_scale;
    GtkWidget *btn_speed;
    GtkWidget *btn_audio;
    GtkWidget *btn_sub;
    GtkWidget *btn_fs;
    GtkWidget *fs_top_revealer;
    GtkWidget *lbl_fs_title;

    pid_t mpv_pid;
    char sock_path[256];
    char cur_file[1024];
    bool active;
    bool paused;
    bool muted;
    bool ignore_seek;
    bool ignore_vol;
    bool is_fs;
    double pos;
    double dur;
    double volume;
    double speed;
    double pre_boost_speed;
    bool boost_2x;
    guint poll_tid;
    guint fs_poll_tid;

    MpvTrack tracks[HG_MAX_TRACKS];
    int track_count;
} VideoPlayer;

#define ED_MAX_STROKES 128
#define ED_MAX_PTS     512
#define ED_MAX_TEXTS   32

typedef struct {
    float x[ED_MAX_PTS];
    float y[ED_MAX_PTS];
    int count;
    double r, g, b;
    double size;
    bool is_eraser;
} EdStroke;

typedef struct {
    char text[256];
    float x, y;
    double font_size;
    double r, g, b;
    int style;
    int align;
} EdTextItem;

typedef struct {
    GtkWidget *root_box;
    GtkWidget *body_box;
    GtkWidget *canvas_wrap;
    GtkWidget *panel_box;
    GtkWidget *canvas;
    GtkWidget *lbl_ed_zoom;
    GtkWidget *btn_pan_mode;
    GtkWidget *tool_stack;
    GtkWidget *tab_btns[5];
    GtkWidget *asp_btns[6];
    GtkWidget *filter_btns[9];
    GtkWidget *lbl_active_filter;
    GtkWidget *btn_pen;
    GtkWidget *btn_eraser;
    GtkWidget *pen_swatches[8];
    GtkWidget *txt_swatches[8];
    GtkWidget *lbl_pen_sz;
    GtkWidget *lbl_txt_sz;
    int pen_col_idx;
    int txt_col_idx;
    GtkWidget *adj_scales[11];
    GtkWidget *adj_vals[11];
    GtkWidget *scale_filter_str;
    GtkWidget *btn_auto;
    GtkWidget *txt_entry;
    GtkWidget *scale_txt_sz;
    GtkWidget *combo_txt_style;
    GtkWidget *combo_txt_align;
    GtkWidget *lbl_status;

    char filepath[1024];
    GdkPixbuf *orig_full;
    GdkPixbuf *work_base;
    GdkPixbuf *work_rendered;
    bool active;
    int active_tab;
    bool ignore_ui;

    int rot_deg;
    bool flip_h;
    bool flip_v;
    double cx0, cy0, cx1, cy1;
    int crop_aspect;
    int crop_drag_mode;
    double drag_sx, drag_sy;
    double drag_cx0, drag_cy0, drag_cx1, drag_cy1;

    int filter_id;
    double filter_strength;
    bool auto_enhance;
    double adj[11];
    guint render_tid;

    EdStroke strokes[ED_MAX_STROKES];
    int stroke_count;
    bool drawing_now;
    bool eraser_mode;
    double pen_r, pen_g, pen_b;
    double pen_size;

    EdTextItem texts[ED_MAX_TEXTS];
    int text_count;
    int sel_text;
    bool dragging_text;
    double txt_r, txt_g, txt_b;
    double txt_size;
    int txt_style;
    int txt_align;

    double img_rx, img_ry, img_rw, img_rh;
    double zoom;
    double pan_x, pan_y;
    double pan_sx, pan_sy, pan_ox, pan_oy;
    bool pan_mode;
    bool panning_now;
    bool hover_in_canvas;
    double hover_x, hover_y;
    bool is_stacked;
    bool layout_init;
} PhotoEditor;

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
    GtkWidget *btn_lock_vault;
    GtkWidget *btn_new_album;
    GtkWidget *btn_select_toggle;
    GtkWidget *btn_more_menu;
    GtkWidget *lbl_header;
    GtkWidget *lbl_subcount;
    GtkWidget *search_entry;

    GtkWidget *hdr_normal_box;
    GtkWidget *hdr_sel_box;
    GtkWidget *lbl_sel_pill;
    GtkWidget *btn_sel_all;
    GtkWidget *btn_sel_deselect;
    GtkWidget *btn_sel_copy;
    GtkWidget *btn_sel_cut;
    GtkWidget *btn_sel_actions;
    GtkWidget *btn_sel_compact_more;
    GtkWidget *btn_sel_done;

    GtkWidget *browse_scroll;
    GtkWidget *browse_event;
    GtkWidget *content_box;

    GtkWidget *tile_evbs[HG_MAX_RENDER];
    GtkWidget *tile_frames[HG_MAX_RENDER];
    GtkWidget *tile_washes[HG_MAX_RENDER];
    GtkWidget *tile_checks[HG_MAX_RENDER];
    int rendered_count;
    bool drag_pre_sel[HG_MAX_RENDER];

    GtkWidget *viewer_box;
    GtkWidget *viewer_hdr;
    GtkWidget *lbl_view_title;
    GtkWidget *btn_view_edit;
    GtkWidget *btn_view_ocr;
    GtkWidget *btn_view_info;
    GtkWidget *btn_view_fav;
    GtkWidget *img_view_fav;
    GtkWidget *btn_view_rot;
    GtkWidget *viewer_mode_stack;
    GtkWidget *viewer_overlay;
    GtkWidget *view_image_area;
    GtkWidget *info_popover;
    GtkWidget *lbl_info_body;
    GtkWidget *filmstrip_sc;
    GtkWidget *filmstrip_box;

    VideoPlayer vp;
    PhotoEditor ed;
    GtkCssProvider *css_prov;

    NavSection nav;
    char active_album_dir[768];
    char active_album_name[256];
    bool is_wide;
    bool is_compact_hdr;
    bool is_maximized;
    bool in_viewer;
    bool in_editor;
    bool select_mode;
    int last_clicked_fpos;
    bool private_unlocked;
    bool slideshow_on;
    guint slideshow_tid;

    bool drag_selecting;
    bool drag_active_rect;
    double drag_x0, drag_y0, drag_x1, drag_y1;

    int view_filtered_pos;
    GdkPixbuf *view_pixbuf;
    double view_zoom;
    int view_rot;
    int grid_thumb_sz;
    int last_grid_cols;
    guint relayout_tid;
    guint resp_tid;
    bool is_narrow_normal;
    GtkWidget *more_popover;
    GtkWidget *lbl_zoom_pct;
    bool space_held;
    guint space_hold_tid;
    guint space_rel_tid;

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

GtkWidget *hg_video_build_ui(GalApp *app);
void hg_video_play(GalApp *app, const char *filepath);
void hg_video_stop(GalApp *app);
void hg_video_toggle_pause(GalApp *app);
void hg_video_seek_rel(GalApp *app, double delta);
void hg_video_toggle_fullscreen(GalApp *app);
void hg_video_volume_delta(GalApp *app, double delta);
void hg_video_set_boost_2x(GalApp *app, bool enable);

GtkWidget *hg_editor_build_ui(GalApp *app);
void hg_editor_open(GalApp *app, const char *filepath);
void hg_editor_update_layout(GalApp *app, int win_w);
void hg_editor_close(GalApp *app, bool saved, const char *saved_path);
void hg_ocr_show_dialog(GalApp *app, const char *filepath);
void hg_ui_on_editor_closed(GalApp *app, bool saved, const char *saved_path);

#endif
