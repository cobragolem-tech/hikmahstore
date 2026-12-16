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

#define HSTORE_VER            "1.0.1"
#define HSTORE_DEFAULT_ACCENT "#0078d7"
#define HSTORE_REPO_RAW       "https://raw.githubusercontent.com/cobragolem-tech/hikmahstore/main"
#define HSTORE_MAX_APPS       128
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
} StoreAppEntry;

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
    char busy_pkg[64];
    char last_msg[256];
} StoreApp;

GtkWidget *hstore_make_icon(StoreIconKind kind, int px);
GtkWidget *hstore_make_icon_btn(StoreIconKind kind, const char *text, int px);
GtkWidget *hstore_make_app_badge_icon(const StoreApp *app, const char *pkg_id, const char *category);

void hstore_load_theme(StoreApp *app);
void hstore_load_protected_list(StoreApp *app);
bool hstore_is_protected(const StoreApp *app, const char *pkg_id);
int  hstore_ver_cmp(const char *v1, const char *v2);
void hstore_refresh_installed_state(StoreApp *app);
bool hstore_fetch_catalog(StoreApp *app, char *err_buf, size_t err_n);
bool hstore_install_or_update(StoreApp *app, const StoreAppEntry *e, char *err_buf, size_t err_n);
bool hstore_remove_pkg(StoreApp *app, const StoreAppEntry *e, char *err_buf, size_t err_n);

#endif
