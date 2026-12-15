#ifndef HIKMAH_CLIPBOARD_H
#define HIKMAH_CLIPBOARD_H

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
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

#define HC_VER            "2.0.0"
#define HC_DEFAULT_ACCENT "#0078d7"
#define HC_MAX_ITEMS      30
#define HC_MAX_RECENT     36
#define HC_MAX_TEXT_BYTES (256 * 1024)

typedef enum {
    CLIP_TEXT  = 0,
    CLIP_IMAGE = 1
} ClipKind;

typedef struct {
    uint64_t hash;
    ClipKind kind;
    bool pinned;
    time_t ts;
    char *text;
    char img_path[640];
    int img_w, img_h;
    GdkPixbuf *thumb;
} ClipItem;

typedef struct {
    GtkWidget *win;
    GtkWidget *card_root;
    GtkWidget *tab_btns[4];       /* 0=Clipboard, 1=Emoji, 2=Kaomoji, 3=Symbols */
    GtkWidget *btn_clear;
    GtkWidget *search_entry;
    GtkWidget *stack;
    GtkWidget *clip_list_box;
    GtkWidget *clip_scroll;
    GtkWidget *emoji_flow;
    GtkWidget *kao_flow;
    GtkWidget *sym_flow;
    GtkWidget *cat_bar;
    GtkWidget *lbl_cat_title;
    GtkWidget *lbl_footer;
    GtkCssProvider *css_prov;

    int active_tab;               /* 0..3 */
    int emoji_cat;                /* 0=Recent, 1..8 */
    int kao_cat;                  /* 0..6 */
    int sym_cat;                  /* 0..6 */
    bool popup_open;
    bool self_setting;
    bool custom_pos;
    bool dragging_win;
    int saved_x, saved_y;
    guint self_reset_tid;

    Window prev_xwin;
    bool prev_is_terminal;
    guint paste_tid;

    char home_dir[512];
    char sys_conf[640];
    char data_dir[640];
    char store_file[700];
    char recent_file[700];
    char pid_file[256];
    time_t sys_mtime;
    bool sys_dark;
    char accent_hex[16];
    double acc_r, acc_g, acc_b;
    bool accent_is_light;

    ClipItem items[HC_MAX_ITEMS];
    int count;

    char recents[HC_MAX_RECENT][64];
    int recent_cnt;
} ClipApp;

extern volatile sig_atomic_t g_hc_toggle_req;
extern volatile sig_atomic_t g_hc_emoji_req;
extern volatile sig_atomic_t g_hc_quit_req;

uint64_t hc_fnv1a(const void *data, size_t len);
void hc_read_sys_theme(ClipApp *app);
void hc_item_clear(ClipItem *it);
void hc_free_all(ClipApp *app);
void hc_add_text(ClipApp *app, const char *text, bool pinned, time_t ts);
void hc_add_image_pixbuf(ClipApp *app, GdkPixbuf *pb, bool pinned, time_t ts);
void hc_add_image_file(ClipApp *app, const char *path, int w, int h, uint64_t hash, bool pinned, time_t ts);
void hc_toggle_pin(ClipApp *app, int idx);
void hc_delete_item(ClipApp *app, int idx);
void hc_clear_unpinned(ClipApp *app);
void hc_save_persistent(ClipApp *app);
void hc_load_persistent(ClipApp *app);
void hc_record_recent(ClipApp *app, const char *glyph);
void hc_load_recents(ClipApp *app);
void hc_capture_prev_window(ClipApp *app);
void hc_put_text_and_paste(ClipApp *app, const char *text, bool auto_paste);
void hc_put_item_and_paste(ClipApp *app, int idx, bool auto_paste);
void hc_fmt_rel_time(time_t ts, char *out, size_t n);

void hc_ui_apply_css(ClipApp *app);
void hc_ui_init(ClipApp *app);
void hc_ui_rebuild_list(ClipApp *app);
void hc_ui_show_popup(ClipApp *app, int target_tab);
void hc_ui_hide_popup(ClipApp *app);

#endif
