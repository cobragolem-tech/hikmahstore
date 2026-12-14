#ifndef HIKMAH_NOTES_CORE_H
#define HIKMAH_NOTES_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#define HN_VER            "1.0.0"
#define HN_DEFAULT_ACCENT "#3b82f6"
#define HN_TRASH_DAYS     30
#define HN_TRASH_SECS     (30L * 24L * 3600L)
#define HN_MAX_ALBUMS     128
#define HN_MAX_NOTES      512
#define HN_MAX_TRASH      256

typedef enum {
    HN_THEME_SYSTEM = 0,
    HN_THEME_LIGHT  = 1,
    HN_THEME_DARK   = 2
} HnThemeMode;

typedef struct {
    char name[128];
    char rel_path[384];
    char abs_path[640];
    int note_count;
} HnAlbum;

typedef struct {
    char name[256];
    char ext[24];
    char rel_dir[384];
    char abs_path[768];
    char snippet[220];
    time_t mtime;
    long size_bytes;
} HnNoteItem;

typedef struct {
    char id[96];
    char name[256];
    char orig_path[768];
    char data_path[768];
    char snippet[180];
    time_t deleted_at;
    int days_left;
    int hours_left;
} HnTrashItem;

typedef struct {
    HnThemeMode theme_mode;
    bool word_wrap;
    bool mono_mode;
    int font_pt;
} HnPrefs;

void hn_ensure_dirs(const char *home_dir);
void hn_load_prefs(const char *home_dir, HnPrefs *p);
void hn_save_prefs(const char *home_dir, const HnPrefs *p);
void hn_read_system_theme(const char *home_dir, bool *out_dark, char *out_accent, size_t acc_sz, time_t *out_mtime);

bool hn_is_text_note_file(const char *abs_path, const char *filename);
bool hn_is_code_ext(const char *filename);
bool hn_is_html_file(const char *filename);
void hn_get_ext_badge(const char *filename, char *out, size_t out_sz);
char *hn_read_file_text(const char *abs_path, size_t *out_len);
bool hn_write_file_text(const char *abs_path, const char *text, size_t len);
void hn_read_snippet(const char *abs_path, char *out, size_t out_sz);
bool hn_copy_file_to_dir(const char *src_path, const char *dst_dir, char *out_new_path, size_t out_sz);
bool hn_rename_file_in_place(const char *old_path, const char *new_name, char *out_new_path, size_t out_sz);
void hn_format_date(time_t t, char *out, size_t out_sz);
void hn_format_size(long bytes, char *out, size_t out_sz);

void hn_scan_documents(const char *home_dir,
                       HnAlbum *albums, int max_albums, int *out_album_cnt,
                       HnNoteItem *notes, int max_notes, int *out_note_cnt);

int  hn_trash_purge_expired(const char *home_dir);
bool hn_trash_move(const char *home_dir, const char *abs_path);
int  hn_trash_list(const char *home_dir, HnTrashItem *items, int max_items);
bool hn_trash_restore(const char *home_dir, const char *trash_id, char *out_restored, size_t out_sz);
bool hn_trash_delete_perm(const char *home_dir, const char *trash_id);
void hn_trash_empty_all(const char *home_dir);

#endif
