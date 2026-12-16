#ifndef HIKMAH_STORE_H
#define HIKMAH_STORE_H

#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <math.h>
#include <pthread.h>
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

#define HSTORE_VER            "2.0.0"
#define HSTORE_DEFAULT_ACCENT "#0078d7"
#define HSTORE_REPO_RAW       "https://raw.githubusercontent.com/cobragolem-tech/hikmahstore/main"
#define HSTORE_MAX_APPS       128
#define HSTORE_MAX_FP_APPS    256
#define HSTORE_MAX_PROT       64

typedef enum {
    ST_IC_STORE    = 0,
    ST_IC_ALL      = 1,
    ST_IC_SYSTEM   = 2,
    ST_IC_UTILS    = 3,
    ST_IC_MEDIA    = 4,
    ST_IC_INSTALLED= 5,
    ST_IC_UPDATES  = 6,
    ST_IC_REFRESH  = 7,
    ST_IC_SHIELD   = 8,
    ST_IC_DOWNLOAD = 9,
    ST_IC_TRASH    = 10,
    ST_IC_CHECK    = 11
} StoreIconKind;

typedef struct {
    char id[64];
    char name[96];
    char version[32];
    char category[48];
    char desc[320];
    char hik_file[192];
    char deb_file[192];
    char size_str[32];
    char deps[256];

    bool installed;
    bool update_avail;
    bool is_protected;
    char installed_ver[32];

    /* v2.0 Unified Flathub fields */
    bool is_flatpak;
    char flatpak_id[128];
    char license[64];
    char runtime[96];
} StoreAppEntry;

typedef enum {
    NAV_DISCOVER   = 0,
    NAV_HIKMAH     = 1,
    NAV_INSTALLED  = 2,
    NAV_UPDATES    = 3,
    NAV_COUNT      = 4
} StoreNavTab;

typedef struct {
    GtkWidget *win;
    GtkWidget *sidebar_btns[6];
    GtkWidget *search_entry;
    GtkWidget *btn_refresh;
    GtkWidget *btn_update_all;
    GtkWidget *lbl_header_title;
    GtkWidget *lbl_header_sub;
    GtkWidget *apps_flow;
    GtkWidget *status_bar;
    GtkWidget *lbl_status;
    GtkWidget *prog_bar;
    GtkCssProvider *css_prov;

    char home_dir[512];
    char sys_conf[640];
    char cache_dir[640];
    char local_store[640];
    bool sys_dark;
    char accent_hex[16];
    double acc_r, acc_g, acc_b;
    bool accent_is_light;

    char prot_pkgs[HSTORE_MAX_PROT][64];
    int prot_cnt;

    StoreAppEntry apps[HSTORE_MAX_APPS];
    int app_cnt;
    int active_cat;
    bool busy;
    char busy_pkg[128];
    char last_msg[256];

    /* v2.0 Flathub + Responsive Drawer + Category Bar + App Detail Page */
    StoreAppEntry fp_apps[HSTORE_MAX_FP_APPS];
    int fp_cnt;
    bool fp_searching;
    char fp_last_query[128];

    int active_nav;
    int sub_cat;
    bool narrow_mode;
    bool drawer_open;
    bool in_detail;
    StoreAppEntry detail_entry;

    GtkWidget *root_overlay;
    GtkWidget *sidebar_box;
    GtkWidget *drawer_scrim;
    GtkWidget *btn_drawer_toggle;
    GtkWidget *cat_strip_scroll;
    GtkWidget *cat_strip_box;
    GtkWidget *cat_combo;
    GtkWidget *main_stack;
    GtkWidget *detail_box;
    GtkWidget *nav_count_lbls[NAV_COUNT];
} StoreApp;

/* hs_icons.c */
GtkWidget *hstore_make_icon(StoreIconKind kind, int px);
GtkWidget *hstore_make_icon_btn(StoreIconKind kind, const char *text, int px);
GtkWidget *hstore_make_app_badge_icon(const StoreApp *app, const char *pkg_id, const char *category);

/* hs_backend.c */
void hstore_load_theme(StoreApp *app);
void hstore_load_protected_list(StoreApp *app);
bool hstore_is_protected(const StoreApp *app, const char *pkg_id);
int  hstore_ver_cmp(const char *v1, const char *v2);
void hstore_refresh_installed_state(StoreApp *app);
bool hstore_fetch_catalog(StoreApp *app, char *err_buf, size_t err_n);
bool hstore_install_or_update(StoreApp *app, const StoreAppEntry *e, char *err_buf, size_t err_n);
bool hstore_remove_pkg(StoreApp *app, const StoreAppEntry *e, char *err_buf, size_t err_n);

/* hs_flathub.c */
bool hstore_flatpak_available(void);
void hstore_fp_load_featured(StoreApp *app);
void hstore_fp_refresh_installed(StoreApp *app);
void hstore_fp_search(StoreApp *app, const char *query);
bool hstore_fp_install_or_update(const StoreAppEntry *e, bool is_update, char *err_buf, size_t err_n);
bool hstore_fp_remove(const StoreAppEntry *e, char *err_buf, size_t err_n);
void hstore_fp_launch(const StoreAppEntry *e);
bool hstore_fp_fetch_info(const char *app_id, char *ver_out, size_t vn,
                          char *dl_out, size_t dn, char *lic_out, size_t ln,
                          char *rt_out, size_t rn);
GtkWidget *hstore_make_fp_icon(const StoreApp *app, const StoreAppEntry *e, int px);

#endif
