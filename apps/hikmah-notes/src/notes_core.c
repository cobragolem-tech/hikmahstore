#define _GNU_SOURCE
#include "notes_core.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void mkdir_p(const char *path) {
    char tmp[768];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len == 0) return;
    if (tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = '\0'; mkdir(tmp, 0755); *p = '/'; }
    }
    mkdir(tmp, 0755);
}

static void get_docs_dir(const char *home_dir, char *out, size_t sz) {
    snprintf(out, sz, "%s/Documents", home_dir);
}

static void get_trash_dir(const char *home_dir, char *out, size_t sz) {
    snprintf(out, sz, "%s/.local/share/hikmah-notes/trash", home_dir);
}

void hn_ensure_dirs(const char *home_dir) {
    char p[768];
    get_docs_dir(home_dir, p, sizeof(p));  mkdir_p(p);
    get_trash_dir(home_dir, p, sizeof(p)); mkdir_p(p);
    snprintf(p, sizeof(p), "%s/.config/hikmah", home_dir); mkdir_p(p);
}

void hn_load_prefs(const char *home_dir, HnPrefs *p) {
    p->theme_mode = HN_THEME_SYSTEM;
    p->word_wrap  = true;
    p->mono_mode  = false;
    p->font_pt    = 13;

    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/notes.conf", home_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "THEME_MODE=", 11) == 0) {
            if (strcasecmp(line + 11, "light") == 0) p->theme_mode = HN_THEME_LIGHT;
            else if (strcasecmp(line + 11, "dark") == 0) p->theme_mode = HN_THEME_DARK;
            else p->theme_mode = HN_THEME_SYSTEM;
        } else if (strncmp(line, "WORD_WRAP=", 10) == 0) {
            p->word_wrap = (atoi(line + 10) != 0);
        } else if (strncmp(line, "MONO_MODE=", 10) == 0) {
            p->mono_mode = (atoi(line + 10) != 0);
        } else if (strncmp(line, "FONT_PT=", 8) == 0) {
            int pt = atoi(line + 8);
            if (pt >= 8 && pt <= 40) p->font_pt = pt;
        }
    }
    fclose(f);
}

void hn_save_prefs(const char *home_dir, const HnPrefs *p) {
    hn_ensure_dirs(home_dir);
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/notes.conf", home_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    const char *tm = (p->theme_mode == HN_THEME_LIGHT) ? "light" :
                     (p->theme_mode == HN_THEME_DARK ? "dark" : "system");
    fprintf(f, "THEME_MODE=%s\nWORD_WRAP=%d\nMONO_MODE=%d\nFONT_PT=%d\n",
            tm, p->word_wrap ? 1 : 0, p->mono_mode ? 1 : 0, p->font_pt);
    fclose(f);
}

void hn_read_system_theme(const char *home_dir, bool *out_dark, char *out_accent, size_t acc_sz, time_t *out_mtime) {
    bool dk = true;
    char acc[16] = HN_DEFAULT_ACCENT;
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", home_dir);

    struct stat st;
    if (out_mtime) *out_mtime = (stat(path, &st) == 0) ? st.st_mtime : 0;

    FILE *f = fopen(path, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "THEME=", 6) == 0) {
                dk = (strcasecmp(line + 6, "light") != 0);
            } else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#' && strlen(line + 13) >= 4) {
                snprintf(acc, sizeof(acc), "%.15s", line + 13);
            }
        }
        fclose(f);
    }
    if (out_dark) *out_dark = dk;
    if (out_accent && acc_sz > 0) snprintf(out_accent, acc_sz, "%s", acc);
}

static const char *get_ext_ptr(const char *filename) {
    if (!filename) return NULL;
    const char *slash = strrchr(filename, '/');
    const char *base = slash ? slash + 1 : filename;
    const char *dot = strrchr(base, '.');
    if (!dot || dot == base || !dot[1]) return NULL;
    return dot + 1;
}

bool hn_is_html_file(const char *filename) {
    const char *e = get_ext_ptr(filename);
    return e && (strcasecmp(e, "html") == 0 || strcasecmp(e, "htm") == 0);
}

bool hn_is_code_ext(const char *filename) {
    const char *e = get_ext_ptr(filename);
    if (!e) return false;
    const char *codes[] = {
        "html", "htm", "css", "js", "ts", "jsx", "tsx", "json", "xml", "svg",
        "c", "h", "cpp", "hpp", "cc", "py", "sh", "bash", "zsh", "php",
        "java", "rs", "go", "rb", "sql", "yaml", "yml", "toml", "ini", "conf",
        "cfg", "makefile", "mk", "cmake", "csv", "log", NULL
    };
    for (int i = 0; codes[i]; i++) {
        if (strcasecmp(e, codes[i]) == 0) return true;
    }
    return false;
}

void hn_get_ext_badge(const char *filename, char *out, size_t out_sz) {
    const char *e = get_ext_ptr(filename);
    if (!e) { snprintf(out, out_sz, "NOTE"); return; }
    size_t i = 0;
    while (e[i] && i < 6 && i + 1 < out_sz) { out[i] = (char)toupper((unsigned char)e[i]); i++; }
    out[i] = '\0';
}

bool hn_is_text_note_file(const char *abs_path, const char *filename) {
    if (!filename || filename[0] == '.') return false;
    const char *e = get_ext_ptr(filename);
    if (e) {
        const char *bin_exts[] = {
            "png", "jpg", "jpeg", "gif", "webp", "bmp", "ico", "tiff",
            "mp3", "wav", "ogg", "flac", "m4a", "mp4", "mkv", "avi", "webm", "mov",
            "pdf", "zip", "rar", "7z", "tar", "gz", "xz", "bz2", "zst",
            "deb", "hik", "iso", "img", "bin", "exe", "dll", "so", "o", "a",
            "docx", "xlsx", "pptx", "odt", "ods", "odp", "ttf", "otf", "woff", "woff2",
            "sqlite", "db", "pyc", "class", NULL
        };
        for (int i = 0; bin_exts[i]; i++) {
            if (strcasecmp(e, bin_exts[i]) == 0) return false;
        }
    }
    struct stat st;
    if (stat(abs_path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    if (st.st_size == 0) return true;
    if (st.st_size > 15L * 1024L * 1024L) return false;

    FILE *f = fopen(abs_path, "rb");
    if (!f) return false;
    unsigned char buf[512];
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == 0) return false;
    }
    return true;
}

char *hn_read_file_text(const char *abs_path, size_t *out_len) {
    if (out_len) *out_len = 0;
    FILE *f = fopen(abs_path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    if (sz > 10L * 1024L * 1024L) sz = 10L * 1024L * 1024L;
    fseek(f, 0, SEEK_SET);

    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    for (size_t i = 0; i < nr; i++) { if (buf[i] == '\0') buf[i] = ' '; }
    buf[nr] = '\0';
    if (out_len) *out_len = nr;
    return buf;
}

bool hn_write_file_text(const char *abs_path, const char *text, size_t len) {
    FILE *f = fopen(abs_path, "wb");
    if (!f) return false;
    bool ok = (len == 0) || (fwrite(text, 1, len, f) == len);
    if (fclose(f) != 0) ok = false;
    return ok;
}

void hn_read_snippet(const char *abs_path, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    FILE *f = fopen(abs_path, "rb");
    if (!f) return;
    char raw[360];
    size_t n = fread(raw, 1, sizeof(raw) - 1, f);
    fclose(f);
    raw[n] = '\0';

    size_t oi = 0;
    int lines = 0;
    bool prev_space = false;
    for (size_t i = 0; i < n && oi + 4 < out_sz; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c == '\r') continue;
        if (c == '\n') {
            if (oi == 0) continue;
            if (++lines >= 3) break;
            out[oi++] = '\n';
            prev_space = false;
        } else if (c == '\t' || c == ' ') {
            if (!prev_space && oi > 0 && out[oi - 1] != '\n') { out[oi++] = ' '; prev_space = true; }
        } else if (c >= 32) {
            out[oi++] = (char)c; prev_space = false;
        }
    }
    while (oi > 0 && (out[oi - 1] == '\n' || out[oi - 1] == ' ')) oi--;
    out[oi] = '\0';
    if (!out[0]) snprintf(out, out_sz, "(Empty note)");
}

static bool copy_raw_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return false; }
    char buf[8192];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    return ok;
}

static void build_unique_dest(const char *dir, const char *filename, char *out, size_t out_sz) {
    snprintf(out, out_sz, "%s/%s", dir, filename);
    if (access(out, F_OK) != 0) return;

    char stem[220], ext[64];
    const char *dot = strrchr(filename, '.');
    if (dot && dot != filename) {
        size_t sl = (size_t)(dot - filename);
        if (sl >= sizeof(stem)) sl = sizeof(stem) - 1;
        memcpy(stem, filename, sl); stem[sl] = '\0';
        snprintf(ext, sizeof(ext), "%s", dot);
    } else {
        snprintf(stem, sizeof(stem), "%.219s", filename);
        ext[0] = '\0';
    }
    for (int k = 1; k < 999; k++) {
        snprintf(out, out_sz, "%s/%s (%d)%s", dir, stem, k, ext);
        if (access(out, F_OK) != 0) return;
    }
}

bool hn_copy_file_to_dir(const char *src_path, const char *dst_dir, char *out_new_path, size_t out_sz) {
    if (!src_path || !dst_dir) return false;
    const char *base = strrchr(src_path, '/');
    base = base ? base + 1 : src_path;
    if (!base[0]) return false;
    mkdir_p(dst_dir);
    char dest[768];
    build_unique_dest(dst_dir, base, dest, sizeof(dest));
    if (!copy_raw_file(src_path, dest)) return false;
    if (out_new_path && out_sz > 0) snprintf(out_new_path, out_sz, "%s", dest);
    return true;
}

bool hn_rename_file_in_place(const char *old_path, const char *new_name, char *out_new_path, size_t out_sz) {
    if (!old_path || !new_name || !new_name[0] || strchr(new_name, '/') != NULL) return false;
    char dir[768];
    snprintf(dir, sizeof(dir), "%s", old_path);
    char *sl = strrchr(dir, '/');
    if (!sl) return false;
    *sl = '\0';

    char dest[1024];
    snprintf(dest, sizeof(dest), "%s/%.255s", dir, new_name);
    if (strcmp(old_path, dest) == 0) {
        if (out_new_path && out_sz > 0) snprintf(out_new_path, out_sz, "%s", dest);
        return true;
    }
    if (access(dest, F_OK) == 0 || rename(old_path, dest) != 0) return false;
    if (out_new_path && out_sz > 0) snprintf(out_new_path, out_sz, "%s", dest);
    return true;
}

void hn_format_date(time_t t, char *out, size_t out_sz) {
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(out, out_sz, "%d %b %Y, %H:%M", &tmv);
}

void hn_format_size(long bytes, char *out, size_t out_sz) {
    if (bytes < 1024) snprintf(out, out_sz, "%ld B", bytes);
    else if (bytes < 1024L * 1024L) snprintf(out, out_sz, "%.1f KB", (double)bytes / 1024.0);
    else snprintf(out, out_sz, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
}

/* ==================== ~/Documents RECURSIVE ALBUM & NOTES SCANNER ==================== */
static int cmp_notes_mtime_desc(const void *a, const void *b) {
    const HnNoteItem *na = (const HnNoteItem *)a;
    const HnNoteItem *nb = (const HnNoteItem *)b;
    if (nb->mtime != na->mtime) return (nb->mtime > na->mtime) ? 1 : -1;
    return strcasecmp(na->name, nb->name);
}

static void scan_dir_rec(const char *docs_root, const char *rel_dir, int depth,
                         HnAlbum *albums, int max_albums, int *album_cnt,
                         HnNoteItem *notes, int max_notes, int *note_cnt) {
    if (depth > 6) return;
    char cur_abs[640];
    if (rel_dir[0]) snprintf(cur_abs, sizeof(cur_abs), "%s/%s", docs_root, rel_dir);
    else snprintf(cur_abs, sizeof(cur_abs), "%s", docs_root);

    DIR *d = opendir(cur_abs);
    if (!d) return;

    int album_idx = -1;
    if (*album_cnt < max_albums) {
        album_idx = (*album_cnt)++;
        HnAlbum *al = &albums[album_idx];
        memset(al, 0, sizeof(*al));
        if (rel_dir[0]) {
            const char *last = strrchr(rel_dir, '/');
            snprintf(al->name, sizeof(al->name), "%s", last ? last + 1 : rel_dir);
        } else {
            snprintf(al->name, sizeof(al->name), "Documents");
        }
        snprintf(al->rel_path, sizeof(al->rel_path), "%s", rel_dir);
        snprintf(al->abs_path, sizeof(al->abs_path), "%s", cur_abs);
        al->note_count = 0;
    }

    char subdirs[64][384];
    int sub_cnt = 0;

    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", cur_abs, de->d_name);
        struct stat st;
        if (lstat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode)) {
            if (sub_cnt < 64) {
                if (rel_dir[0]) snprintf(subdirs[sub_cnt], sizeof(subdirs[0]), "%s/%s", rel_dir, de->d_name);
                else snprintf(subdirs[sub_cnt], sizeof(subdirs[0]), "%s", de->d_name);
                sub_cnt++;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (hn_is_text_note_file(full, de->d_name)) {
                if (album_idx >= 0) albums[album_idx].note_count++;
                if (*note_cnt < max_notes) {
                    HnNoteItem *it = &notes[(*note_cnt)++];
                    memset(it, 0, sizeof(*it));
                    snprintf(it->name, sizeof(it->name), "%.255s", de->d_name);
                    hn_get_ext_badge(de->d_name, it->ext, sizeof(it->ext));
                    snprintf(it->rel_dir, sizeof(it->rel_dir), "%.383s", rel_dir);
                    snprintf(it->abs_path, sizeof(it->abs_path), "%.767s", full);
                    hn_read_snippet(full, it->snippet, sizeof(it->snippet));
                    it->mtime = st.st_mtime;
                    it->size_bytes = (long)st.st_size;
                }
            }
        }
    }
    closedir(d);

    for (int i = 0; i < sub_cnt; i++) {
        scan_dir_rec(docs_root, subdirs[i], depth + 1, albums, max_albums, album_cnt, notes, max_notes, note_cnt);
    }
}

void hn_scan_documents(const char *home_dir,
                       HnAlbum *albums, int max_albums, int *out_album_cnt,
                       HnNoteItem *notes, int max_notes, int *out_note_cnt) {
    hn_ensure_dirs(home_dir);
    *out_album_cnt = 0;
    *out_note_cnt  = 0;

    char docs_root[640];
    get_docs_dir(home_dir, docs_root, sizeof(docs_root));

    /* Index 0 is always virtual "All Notes" album */
    if (max_albums > 0) {
        memset(&albums[0], 0, sizeof(albums[0]));
        snprintf(albums[0].name, sizeof(albums[0].name), "All Notes");
        snprintf(albums[0].rel_path, sizeof(albums[0].rel_path), "*");
        snprintf(albums[0].abs_path, sizeof(albums[0].abs_path), "%s", docs_root);
        *out_album_cnt = 1;
    }

    scan_dir_rec(docs_root, "", 0, albums, max_albums, out_album_cnt, notes, max_notes, out_note_cnt);

    if (*out_album_cnt > 0) albums[0].note_count = *out_note_cnt;
    if (*out_note_cnt > 1) qsort(notes, (size_t)*out_note_cnt, sizeof(HnNoteItem), cmp_notes_mtime_desc);
}

/* ==================== 30-DAY RECYCLE BIN ENGINE ==================== */
static bool parse_trash_meta(const char *meta_path, HnTrashItem *it) {
    FILE *f = fopen(meta_path, "r");
    if (!f) return false;
    char line[896];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "NAME=", 5) == 0)            snprintf(it->name, sizeof(it->name), "%.255s", line + 5);
        else if (strncmp(line, "ORIG_PATH=", 10) == 0) snprintf(it->orig_path, sizeof(it->orig_path), "%.767s", line + 10);
        else if (strncmp(line, "DELETED_AT=", 11) == 0) it->deleted_at = (time_t)atoll(line + 11);
    }
    fclose(f);
    return (it->name[0] != '\0' && it->deleted_at > 0);
}

int hn_trash_purge_expired(const char *home_dir) {
    char tdir[640];
    get_trash_dir(home_dir, tdir, sizeof(tdir));
    DIR *d = opendir(tdir);
    if (!d) return 0;

    time_t now = time(NULL);
    int purged = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len <= 5 || strcmp(de->d_name + len - 5, ".meta") != 0) continue;

        char mpath[1024];
        snprintf(mpath, sizeof(mpath), "%s/%s", tdir, de->d_name);
        HnTrashItem it;
        memset(&it, 0, sizeof(it));
        if (!parse_trash_meta(mpath, &it)) continue;

        if ((long)(now - it.deleted_at) >= HN_TRASH_SECS) {
            char id[96];
            snprintf(id, sizeof(id), "%.*s", (int)(len - 5), de->d_name);
            char dpath[1024];
            snprintf(dpath, sizeof(dpath), "%s/%s.data", tdir, id);
            unlink(dpath);
            unlink(mpath);
            purged++;
        }
    }
    closedir(d);
    return purged;
}

bool hn_trash_move(const char *home_dir, const char *abs_path) {
    if (!abs_path || access(abs_path, F_OK) != 0) return false;
    hn_ensure_dirs(home_dir);
    char tdir[640];
    get_trash_dir(home_dir, tdir, sizeof(tdir));

    const char *base = strrchr(abs_path, '/');
    base = base ? base + 1 : abs_path;

    static int seq = 0;
    time_t now = time(NULL);
    char id[96], dpath[768], mpath[768];
    snprintf(id, sizeof(id), "%lld_%d", (long long)now, ++seq);
    snprintf(dpath, sizeof(dpath), "%s/%s.data", tdir, id);
    snprintf(mpath, sizeof(mpath), "%s/%s.meta", tdir, id);

    if (rename(abs_path, dpath) != 0) {
        if (!copy_raw_file(abs_path, dpath)) return false;
        unlink(abs_path);
    }

    FILE *mf = fopen(mpath, "w");
    if (!mf) return false;
    fprintf(mf, "NAME=%s\nORIG_PATH=%s\nDELETED_AT=%lld\n", base, abs_path, (long long)now);
    fclose(mf);
    return true;
}

static int cmp_trash_desc(const void *a, const void *b) {
    const HnTrashItem *ta = (const HnTrashItem *)a;
    const HnTrashItem *tb = (const HnTrashItem *)b;
    return (tb->deleted_at > ta->deleted_at) ? 1 : ((tb->deleted_at < ta->deleted_at) ? -1 : 0);
}

int hn_trash_list(const char *home_dir, HnTrashItem *items, int max_items) {
    hn_trash_purge_expired(home_dir);
    char tdir[640];
    get_trash_dir(home_dir, tdir, sizeof(tdir));
    DIR *d = opendir(tdir);
    if (!d) return 0;

    time_t now = time(NULL);
    int cnt = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && cnt < max_items) {
        size_t len = strlen(de->d_name);
        if (len <= 5 || strcmp(de->d_name + len - 5, ".meta") != 0) continue;

        HnTrashItem *it = &items[cnt];
        memset(it, 0, sizeof(*it));
        snprintf(it->id, sizeof(it->id), "%.*s", (int)(len - 5), de->d_name);

        char mpath[1024];
        snprintf(mpath, sizeof(mpath), "%s/%s", tdir, de->d_name);
        snprintf(it->data_path, sizeof(it->data_path), "%s/%s.data", tdir, it->id);
        if (access(it->data_path, F_OK) != 0) { unlink(mpath); continue; }
        if (!parse_trash_meta(mpath, it)) continue;

        long rem = HN_TRASH_SECS - (long)(now - it->deleted_at);
        if (rem <= 0) { unlink(it->data_path); unlink(mpath); continue; }
        it->days_left  = (int)(rem / 86400L);
        it->hours_left = (int)((rem % 86400L) / 3600L);
        hn_read_snippet(it->data_path, it->snippet, sizeof(it->snippet));
        cnt++;
    }
    closedir(d);
    if (cnt > 1) qsort(items, (size_t)cnt, sizeof(HnTrashItem), cmp_trash_desc);
    return cnt;
}

bool hn_trash_restore(const char *home_dir, const char *trash_id, char *out_restored, size_t out_sz) {
    char tdir[640], mpath[768], dpath[768];
    get_trash_dir(home_dir, tdir, sizeof(tdir));
    snprintf(mpath, sizeof(mpath), "%s/%s.meta", tdir, trash_id);
    snprintf(dpath, sizeof(dpath), "%s/%s.data", tdir, trash_id);

    HnTrashItem it;
    memset(&it, 0, sizeof(it));
    if (!parse_trash_meta(mpath, &it) || access(dpath, F_OK) != 0) return false;

    char parent[768];
    snprintf(parent, sizeof(parent), "%s", it.orig_path);
    char *sl = strrchr(parent, '/');
    if (sl) { *sl = '\0'; mkdir_p(parent); }
    else get_docs_dir(home_dir, parent, sizeof(parent));

    char dest[768];
    build_unique_dest(parent, it.name, dest, sizeof(dest));

    if (rename(dpath, dest) != 0) {
        if (!copy_raw_file(dpath, dest)) return false;
        unlink(dpath);
    }
    unlink(mpath);
    if (out_restored && out_sz > 0) snprintf(out_restored, out_sz, "%s", dest);
    return true;
}

bool hn_trash_delete_perm(const char *home_dir, const char *trash_id) {
    char tdir[640], mpath[768], dpath[768];
    get_trash_dir(home_dir, tdir, sizeof(tdir));
    snprintf(mpath, sizeof(mpath), "%s/%s.meta", tdir, trash_id);
    snprintf(dpath, sizeof(dpath), "%s/%s.data", tdir, trash_id);
    unlink(dpath);
    return (unlink(mpath) == 0);
}

void hn_trash_empty_all(const char *home_dir) {
    char tdir[640];
    get_trash_dir(home_dir, tdir, sizeof(tdir));
    DIR *d = opendir(tdir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char p[1024];
        snprintf(p, sizeof(p), "%s/%s", tdir, de->d_name);
        unlink(p);
    }
    closedir(d);
}
