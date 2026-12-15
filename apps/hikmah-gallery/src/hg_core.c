#include "hikmah-gallery.h"

volatile sig_atomic_t g_hg_reload_sys = 0;

static void hg_spawn_detached(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static uint64_t fnv1a_str(const char *s) {
    uint64_t h = 1469598103934665603ULL;
    for (; s && *s; s++) { h ^= (unsigned char)*s; h *= 1099511628211ULL; }
    return h;
}

void hg_ensure_dirs(GalApp *app) {
    char p[768];
    snprintf(p, sizeof(p), "%s/.config", app->home_dir);         mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.config/hikmah", app->home_dir);  mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.local", app->home_dir);          mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.local/share", app->home_dir);    mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.cache", app->home_dir);          mkdir(p, 0755);
    mkdir(app->pic_dir, 0755);
    mkdir(app->shot_dir, 0755);
    mkdir(app->vid_dir, 0755);
    mkdir(app->data_dir, 0700);
    mkdir(app->trash_dir, 0700);
    mkdir(app->vault_dir, 0700);
    mkdir(app->thumb_dir, 0755);
}

void hg_read_sys_theme(GalApp *app) {
    bool dk = true;
    char acc[16] = HG_DEFAULT_ACCENT;
    struct stat st;
    app->sys_mtime = (stat(app->sys_conf, &st) == 0) ? st.st_mtime : 0;

    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "THEME=", 6) == 0)
                dk = (strcasecmp(line + 6, "light") != 0);
            else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#' && strlen(line + 13) >= 4)
                snprintf(acc, sizeof(acc), "%.15s", line + 13);
        }
        fclose(f);
    }
    app->sys_dark = dk;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", acc);
}

void hg_load_prefs(GalApp *app) {
    app->perm_granted = false;
    app->vault_pin[0] = '\0';
    FILE *f = fopen(app->conf_path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "PERM_GRANTED=", 13) == 0) app->perm_granted = (atoi(line + 13) != 0);
        else if (strncmp(line, "VAULT_PIN=", 10) == 0) snprintf(app->vault_pin, sizeof(app->vault_pin), "%.31s", line + 10);
    }
    fclose(f);
}

void hg_save_prefs(GalApp *app) {
    hg_ensure_dirs(app);
    FILE *f = fopen(app->conf_path, "w");
    if (!f) return;
    fprintf(f, "PERM_GRANTED=%d\nVAULT_PIN=%s\n", app->perm_granted ? 1 : 0, app->vault_pin);
    fclose(f);
}

static const char *ext_of(const char *name) {
    const char *d = strrchr(name, '.');
    return (d && d[1]) ? (d + 1) : "";
}

bool hg_is_image_ext(const char *name) {
    const char *e = ext_of(name);
    const char *exts[] = { "jpg","jpeg","png","webp","bmp","gif","tif","tiff","heic","avif", NULL };
    for (int i = 0; exts[i]; i++) if (strcasecmp(e, exts[i]) == 0) return true;
    return false;
}

bool hg_is_video_ext(const char *name) {
    const char *e = ext_of(name);
    const char *exts[] = { "mp4","mkv","webm","avi","mov","m4v","flv","wmv","3gp","ts","mpg","mpeg", NULL };
    for (int i = 0; exts[i]; i++) if (strcasecmp(e, exts[i]) == 0) return true;
    return false;
}

void hg_fmt_size(off_t sz, char *out, size_t n) {
    if (sz >= 1024L * 1024L * 1024L) snprintf(out, n, "%.2f GB", (double)sz / (1024.0 * 1024.0 * 1024.0));
    else if (sz >= 1024L * 1024L)    snprintf(out, n, "%.2f MB", (double)sz / (1024.0 * 1024.0));
    else if (sz >= 1024L)            snprintf(out, n, "%.1f KB", (double)sz / 1024.0);
    else                             snprintf(out, n, "%ld B", (long)sz);
}

void hg_fmt_dur(double sec, char *out, size_t n) {
    if (sec < 0.0) sec = 0.0;
    int s = (int)(sec + 0.5);
    int h = s / 3600, m = (s % 3600) / 60, r = s % 60;
    if (h > 0) snprintf(out, n, "%d:%02d:%02d", h, m, r);
    else       snprintf(out, n, "%02d:%02d", m, r);
}

void hg_day_label(time_t t, char *out, size_t n) {
    time_t now = time(NULL);
    struct tm tm_now, tm_it;
    localtime_r(&now, &tm_now);
    localtime_r(&t, &tm_it);

    int d_now = tm_now.tm_year * 400 + tm_now.tm_yday;
    int d_it  = tm_it.tm_year  * 400 + tm_it.tm_yday;
    if (d_now == d_it) { snprintf(out, n, "Today"); return; }
    if (d_now - 1 == d_it) { snprintf(out, n, "Yesterday"); return; }
    if (tm_now.tm_year == tm_it.tm_year) strftime(out, n, "%d %B", &tm_it);
    else strftime(out, n, "%d %B %Y", &tm_it);
}

/* ==================== FAVORITES ==================== */
static GHashTable *g_fav_set = NULL;

static void load_favs(GalApp *app) {
    if (g_fav_set) g_hash_table_destroy(g_fav_set);
    g_fav_set = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    FILE *f = fopen(app->fav_path, "r");
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0]) g_hash_table_add(g_fav_set, g_strdup(line));
    }
    fclose(f);
}

void hg_save_favs(GalApp *app) {
    if (!g_fav_set) return;
    hg_ensure_dirs(app);
    FILE *f = fopen(app->fav_path, "w");
    if (!f) return;
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, g_fav_set);
    while (g_hash_table_iter_next(&it, &k, &v)) fprintf(f, "%s\n", (const char *)k);
    fclose(f);
}

bool hg_fav_toggle(GalApp *app, const char *path) {
    if (!g_fav_set) load_favs(app);
    bool now_fav = false;
    if (g_hash_table_contains(g_fav_set, path)) {
        g_hash_table_remove(g_fav_set, path);
        now_fav = false;
    } else {
        g_hash_table_add(g_fav_set, g_strdup(path));
        now_fav = true;
    }
    for (int i = 0; i < app->item_count; i++) {
        if (strcmp(app->items[i].fullpath, path) == 0) app->items[i].is_fav = now_fav;
    }
    hg_save_favs(app);
    return now_fav;
}

/* ==================== MEDIA & ALBUM SCANNER ==================== */
static bool should_skip_dir(const char *name) {
    if (!name || !name[0] || name[0] == '.') return true;
    if (strncasecmp(name, "hikmah", 6) == 0) return true;
    const char *skip[] = {
        "node_modules", "__pycache__", "rootfs", "overlay", "build", "dist", "target",
        "snap", "go", "venv", ".venv", "out", "iso", "DEBIAN", "tmp", "cache",
        "actions", "apps", "categories", "devices", "mimetypes", "places", "status", "emblems", NULL
    };
    for (int i = 0; skip[i]; i++) if (strcasecmp(name, skip[i]) == 0) return true;
    return false;
}

static bool is_system_or_repo_dir(const char *dir) {
    if (!dir || strstr(dir, "/.") != NULL) return true;
    const char *markers[] = { ".git", "index.theme", "DEBIAN", "Makefile", "package.json", "Cargo.toml", "pyproject.toml", NULL };
    char testp[1200];
    for (int i = 0; markers[i]; i++) {
        snprintf(testp, sizeof(testp), "%s/%s", dir, markers[i]);
        if (access(testp, F_OK) == 0) return true;
    }
    return false;
}

static int find_or_add_album(GalApp *app, const char *dirpath) {
    for (int i = 0; i < app->album_count; i++) {
        if (strcmp(app->albums[i].dirpath, dirpath) == 0) return i;
    }
    if (app->album_count >= HG_MAX_ALBUMS) return -1;
    AlbumItem *a = &app->albums[app->album_count++];
    memset(a, 0, sizeof(*a));
    snprintf(a->dirpath, sizeof(a->dirpath), "%.767s", dirpath);
    const char *sl = strrchr(dirpath, '/');
    const char *base = (sl && sl[1]) ? (sl + 1) : dirpath;
    if (strcmp(dirpath, app->home_dir) == 0) base = "Home";
    snprintf(a->name, sizeof(a->name), "%.255s", base);
    return app->album_count - 1;
}

static void scan_dir_recursive(GalApp *app, const char *dir, int depth) {
    if (depth > 5 || app->item_count >= HG_MAX_ITEMS) return;
    if (depth > 0 && is_system_or_repo_dir(dir)) return;
    DIR *d = opendir(dir);
    if (!d) return;

    struct dirent *de;
    while ((de = readdir(d)) != NULL && app->item_count < HG_MAX_ITEMS) {
        if (de->d_name[0] == '.') continue;
        char fp[1024];
        snprintf(fp, sizeof(fp), "%s/%s", dir, de->d_name);

        struct stat st;
        if (lstat(fp, &st) != 0 || S_ISLNK(st.st_mode)) continue;

        if (S_ISDIR(st.st_mode)) {
            if (!should_skip_dir(de->d_name)) scan_dir_recursive(app, fp, depth + 1);
            continue;
        }
        if (!S_ISREG(st.st_mode)) continue;

        bool is_img = hg_is_image_ext(de->d_name);
        bool is_vid = !is_img && hg_is_video_ext(de->d_name);
        if (!is_img && !is_vid) continue;

        MediaItem *it = &app->items[app->item_count++];
        memset(it, 0, sizeof(*it));
        snprintf(it->filename, sizeof(it->filename), "%.255s", de->d_name);
        snprintf(it->fullpath, sizeof(it->fullpath), "%.1023s", fp);
        snprintf(it->dirpath,  sizeof(it->dirpath),  "%.767s", dir);
        const char *e = ext_of(de->d_name);
        for (size_t k = 0; k < sizeof(it->format) - 1 && e[k]; k++) it->format[k] = (char)toupper((unsigned char)e[k]);
        it->kind   = is_vid ? MEDIA_VIDEO : MEDIA_IMAGE;
        it->mtime  = st.st_mtime;
        it->size   = st.st_size;
        it->is_fav = (g_fav_set && g_hash_table_contains(g_fav_set, fp));

        /* Nested folders stay as separate albums (e.g. My Drawings vs My Special Drawings) */
        int ai = find_or_add_album(app, dir);
        if (ai >= 0) {
            AlbumItem *al = &app->albums[ai];
            al->count++;
            bool better = (!al->cover_path[0])
                       || (al->cover_kind == MEDIA_VIDEO && it->kind == MEDIA_IMAGE)
                       || (it->kind == al->cover_kind && it->mtime >= al->latest_mtime);
            if (it->mtime > al->latest_mtime) al->latest_mtime = it->mtime;
            if (better) {
                snprintf(al->cover_path, sizeof(al->cover_path), "%.1023s", fp);
                al->cover_kind = it->kind;
                al->cover_size = it->size;
            }
        }
    }
    closedir(d);
}

static int cmp_item_desc(const void *a, const void *b) {
    const MediaItem *ia = (const MediaItem *)a;
    const MediaItem *ib = (const MediaItem *)b;
    if (ib->mtime != ia->mtime) return (ib->mtime > ia->mtime) ? 1 : -1;
    return strcmp(ia->filename, ib->filename);
}

static int cmp_album_sort(const void *a, const void *b) {
    const AlbumItem *aa = (const AlbumItem *)a;
    const AlbumItem *ab = (const AlbumItem *)b;
    if (ab->latest_mtime != aa->latest_mtime) return (ab->latest_mtime > aa->latest_mtime) ? 1 : -1;
    return strcasecmp(aa->name, ab->name);
}

void hg_scan_all(GalApp *app) {
    hg_ensure_dirs(app);
    load_favs(app);
    app->item_count = 0;
    app->album_count = 0;
    scan_dir_recursive(app, app->home_dir, 0);
    qsort(app->items, (size_t)app->item_count, sizeof(MediaItem), cmp_item_desc);
    qsort(app->albums, (size_t)app->album_count, sizeof(AlbumItem), cmp_album_sort);
}

void hg_scan_special_dir(GalApp *app, const char *dir, bool is_trash) {
    (void)is_trash;
    app->item_count = 0;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && app->item_count < HG_MAX_ITEMS) {
        if (de->d_name[0] == '.') continue;
        size_t len = strlen(de->d_name);
        if (len > 5 && strcmp(de->d_name + len - 5, ".meta") == 0) continue;
        bool is_img = hg_is_image_ext(de->d_name);
        bool is_vid = !is_img && hg_is_video_ext(de->d_name);
        if (!is_img && !is_vid) continue;

        char fp[1024];
        snprintf(fp, sizeof(fp), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(fp, &st) != 0 || !S_ISREG(st.st_mode)) continue;

        MediaItem *it = &app->items[app->item_count++];
        memset(it, 0, sizeof(*it));
        snprintf(it->fullpath, sizeof(it->fullpath), "%.1023s", fp);
        snprintf(it->dirpath,  sizeof(it->dirpath),  "%.767s", dir);
        const char *us = strchr(de->d_name, '_');
        snprintf(it->filename, sizeof(it->filename), "%.255s", (us && us[1]) ? (us + 1) : de->d_name);
        it->kind  = is_vid ? MEDIA_VIDEO : MEDIA_IMAGE;
        it->mtime = st.st_mtime;
        it->size  = st.st_size;

        char mp[1080];
        snprintf(mp, sizeof(mp), "%s.meta", fp);
        FILE *mf = fopen(mp, "r");
        if (mf) {
            if (fgets(it->orig_path, sizeof(it->orig_path), mf))
                it->orig_path[strcspn(it->orig_path, "\r\n")] = '\0';
            fclose(mf);
        }
    }
    closedir(d);
    qsort(app->items, (size_t)app->item_count, sizeof(MediaItem), cmp_item_desc);
}

static bool is_in_main_pictures(const GalApp *app, const MediaItem *it) {
    if (strcmp(it->dirpath, app->pic_dir) == 0) return true;
    if (strcmp(it->dirpath, app->shot_dir) == 0) return true;
    if (strcmp(it->dirpath, app->vid_dir) == 0) return true;
    return false;
}

void hg_build_filtered(GalApp *app, const char *query) {
    app->filtered_count = 0;
    time_t now = time(NULL);

    for (int i = 0; i < app->item_count; i++) {
        MediaItem *it = &app->items[i];
        if (query && query[0] && strcasestr(it->filename, query) == NULL) continue;

        bool keep = false;
        switch (app->nav) {
            case NAV_PICTURES: keep = is_in_main_pictures(app, it); break;
            case NAV_ALBUM_IN: keep = (strcmp(it->dirpath, app->active_album_dir) == 0); break;
            case NAV_VIDEOS:   keep = (it->kind == MEDIA_VIDEO); break;
            case NAV_FAVS:     keep = it->is_fav; break;
            case NAV_RECENT:   keep = ((now - it->mtime) <= 30L * 24L * 3600L) || (app->filtered_count < 60); break;
            case NAV_PRIVATE:
            case NAV_TRASH:    keep = true; break;
            default:           keep = false; break;
        }
        if (keep) app->filtered[app->filtered_count++] = i;
    }

    if (app->nav == NAV_PICTURES && app->filtered_count == 0 && (!query || !query[0]) && app->item_count > 0) {
        for (int i = 0; i < app->item_count; i++) app->filtered[app->filtered_count++] = i;
    }
}

/* ==================== THUMBNAIL ENGINE ==================== */
static GdkPixbuf *crop_square(GdkPixbuf *src, int size) {
    if (!src) return NULL;
    int w = gdk_pixbuf_get_width(src);
    int h = gdk_pixbuf_get_height(src);
    if (w <= 0 || h <= 0) return src;
    int side = (w < h) ? w : h;
    int x = (w - side) / 2;
    int y = (h - side) / 2;
    GdkPixbuf *sub = gdk_pixbuf_new_subpixbuf(src, x, y, side, side);
    GdkPixbuf *out = gdk_pixbuf_scale_simple(sub, size, size, GDK_INTERP_BILINEAR);
    g_object_unref(sub);
    return out;
}

GdkPixbuf *hg_get_thumb(GalApp *app, const MediaItem *it, int size) {
    if (!app || !it || !it->fullpath[0]) return NULL;
    char key[1200], tpath[800];
    snprintf(key, sizeof(key), "%s|%ld|%ld|%d", it->fullpath, (long)it->mtime, (long)it->size, size);
    snprintf(tpath, sizeof(tpath), "%s/%016llx.jpg", app->thumb_dir, (unsigned long long)fnv1a_str(key));

    if (access(tpath, R_OK) == 0) {
        GdkPixbuf *cached = gdk_pixbuf_new_from_file(tpath, NULL);
        if (cached) return cached;
    }

    if (it->kind == MEDIA_IMAGE) {
        GdkPixbuf *raw = gdk_pixbuf_new_from_file_at_scale(it->fullpath, size * 2, size * 2, TRUE, NULL);
        if (!raw) return NULL;
        GdkPixbuf *ori = gdk_pixbuf_apply_embedded_orientation(raw);
        g_object_unref(raw);
        GdkPixbuf *sq = crop_square(ori, size);
        g_object_unref(ori);
        if (sq) gdk_pixbuf_save(sq, tpath, "jpeg", NULL, "quality", "82", NULL);
        return sq;
    } else {
        char cmd[4600];
        snprintf(cmd, sizeof(cmd),
            "ffmpeg -y -ss 00:00:01 -i \"%s\" -vframes 1 -vf \"scale=%d:%d:force_original_aspect_ratio=increase,crop=%d:%d\" \"%s\" >/dev/null 2>&1 "
            "|| ffmpeg -y -i \"%s\" -vframes 1 -vf \"scale=%d:%d:force_original_aspect_ratio=increase,crop=%d:%d\" \"%s\" >/dev/null 2>&1",
            it->fullpath, size, size, size, size, tpath,
            it->fullpath, size, size, size, size, tpath);
        int rc = system(cmd);
        (void)rc;
        if (access(tpath, R_OK) == 0) return gdk_pixbuf_new_from_file(tpath, NULL);
        return NULL;
    }
}

/* ==================== NATIVE METADATA & EXIF READER ==================== */
static uint16_t rd16(const unsigned char *p, bool le) {
    return le ? (uint16_t)(p[0] | (p[1] << 8)) : (uint16_t)((p[0] << 8) | p[1]);
}
static uint32_t rd32(const unsigned char *p, bool le) {
    return le ? ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24))
              : (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

static void parse_jpeg_exif(const char *path, MediaMeta *meta) {
    FILE *f = fopen(path, "rb");
    if (!f) return;
    unsigned char hdr[65536];
    size_t nr = fread(hdr, 1, sizeof(hdr), f);
    fclose(f);
    if (nr < 32 || hdr[0] != 0xFF || hdr[1] != 0xD8) return;

    size_t pos = 2;
    while (pos + 4 < nr) {
        if (hdr[pos] != 0xFF) break;
        unsigned char marker = hdr[pos + 1];
        uint16_t seg_len = (uint16_t)((hdr[pos + 2] << 8) | hdr[pos + 3]);
        if (marker == 0xE1 && pos + 10 < nr && memcmp(hdr + pos + 4, "Exif\0\0", 6) == 0) {
            const unsigned char *tiff = hdr + pos + 10;
            size_t tlen = (pos + 2 + seg_len <= nr) ? (size_t)(seg_len - 8) : (nr - (pos + 10));
            if (tlen < 16) return;
            bool le = (tiff[0] == 'I' && tiff[1] == 'I');
            uint32_t ifd0 = rd32(tiff + 4, le);
            if (ifd0 + 2 >= tlen) return;
            uint16_t entries = rd16(tiff + ifd0, le);
            char make[64] = "", model[64] = "";
            for (uint16_t i = 0; i < entries; i++) {
                size_t eo = ifd0 + 2 + (size_t)i * 12;
                if (eo + 12 > tlen) break;
                uint16_t tag = rd16(tiff + eo, le);
                uint32_t cnt = rd32(tiff + eo + 4, le);
                uint32_t val = rd32(tiff + eo + 8, le);
                if (tag == 0x010F && val < tlen && cnt > 0 && cnt < 64)
                    snprintf(make, sizeof(make), "%.*s", (int)cnt, (const char *)(tiff + val));
                else if (tag == 0x0110 && val < tlen && cnt > 0 && cnt < 64)
                    snprintf(model, sizeof(model), "%.*s", (int)cnt, (const char *)(tiff + val));
                else if (tag == 0x0132 && val < tlen && cnt > 0 && cnt < 64 && !meta->date_taken[0])
                    snprintf(meta->date_taken, sizeof(meta->date_taken), "%.*s", (int)cnt, (const char *)(tiff + val));
            }
            if (make[0] && model[0]) snprintf(meta->camera, sizeof(meta->camera), "%s %s", make, model);
            else if (model[0]) snprintf(meta->camera, sizeof(meta->camera), "%s", model);
            else if (make[0])  snprintf(meta->camera, sizeof(meta->camera), "%s", make);
            return;
        }
        if (seg_len < 2) break;
        pos += 2 + seg_len;
    }
}

void hg_read_metadata(const MediaItem *it, MediaMeta *meta) {
    memset(meta, 0, sizeof(*meta));
    snprintf(meta->format, sizeof(meta->format), "%s", it->format[0] ? it->format : "FILE");

    if (it->kind == MEDIA_IMAGE) {
        GdkPixbufFormat *fmt = gdk_pixbuf_get_file_info(it->fullpath, &meta->width, &meta->height);
        if (fmt) {
            gchar *nm = gdk_pixbuf_format_get_name(fmt);
            if (nm) {
                for (size_t k = 0; nm[k] && k < sizeof(meta->format) - 1; k++)
                    meta->format[k] = (char)toupper((unsigned char)nm[k]);
                meta->format[strlen(nm) < sizeof(meta->format) ? strlen(nm) : sizeof(meta->format) - 1] = '\0';
                g_free(nm);
            }
        }
        parse_jpeg_exif(it->fullpath, meta);
    } else {
        char cmd[1400], out[256] = "";
        snprintf(cmd, sizeof(cmd),
            "ffprobe -v error -select_streams v:0 -show_entries stream=width,height,codec_name -show_entries format=duration "
            "-of default=noprint_wrappers=1:nokey=1 \"%s\" 2>/dev/null", it->fullpath);
        FILE *pf = popen(cmd, "r");
        if (pf) {
            int ln = 0;
            while (fgets(out, sizeof(out), pf)) {
                out[strcspn(out, "\r\n")] = '\0';
                if (ln == 0) snprintf(meta->video_codec, sizeof(meta->video_codec), "%.63s", out);
                else if (ln == 1) meta->width  = atoi(out);
                else if (ln == 2) meta->height = atoi(out);
                else if (ln == 3) meta->duration_sec = atof(out);
                ln++;
            }
            pclose(pf);
        }
    }

    if (!meta->date_taken[0]) {
        struct tm tmv;
        if (localtime_r(&it->mtime, &tmv))
            strftime(meta->date_taken, sizeof(meta->date_taken), "%d %b %Y, %I:%M %p", &tmv);
    }
}

/* ==================== FILE OPS: ALBUMS, TRASH, VAULT, CLIPBOARD ==================== */
static bool copy_file_bytes(const char *src, const char *dst) {
    FILE *fi = fopen(src, "rb");
    if (!fi) return false;
    FILE *fo = fopen(dst, "wb");
    if (!fo) { fclose(fi); return false; }
    unsigned char buf[65536];
    size_t nr;
    bool ok = true;
    while ((nr = fread(buf, 1, sizeof(buf), fi)) > 0) {
        if (fwrite(buf, 1, nr, fo) != nr) { ok = false; break; }
    }
    fclose(fi);
    if (fclose(fo) != 0) ok = false;
    return ok;
}

static void unique_dst_path(const char *dst_dir, const char *filename, char *out, size_t n) {
    snprintf(out, n, "%s/%s", dst_dir, filename);
    if (access(out, F_OK) != 0) return;
    const char *dot = strrchr(filename, '.');
    char base[220];
    const char *ext = dot ? dot : "";
    size_t bl = dot ? (size_t)(dot - filename) : strlen(filename);
    if (bl >= sizeof(base)) bl = sizeof(base) - 1;
    memcpy(base, filename, bl); base[bl] = '\0';
    for (int i = 1; i < 1000; i++) {
        snprintf(out, n, "%s/%s_%d%s", dst_dir, base, i, ext);
        if (access(out, F_OK) != 0) return;
    }
}

bool hg_create_album(GalApp *app, const char *album_name, char *out_dir, size_t n) {
    if (!album_name || !album_name[0]) return false;
    char clean[200];
    size_t j = 0;
    for (size_t i = 0; album_name[i] && j + 1 < sizeof(clean); i++) {
        char c = album_name[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?') clean[j++] = '_';
        else clean[j++] = c;
    }
    clean[j] = '\0';
    if (!clean[0]) return false;
    char dir[1120];
    snprintf(dir, sizeof(dir), "%s/%s", app->pic_dir, clean);
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) return false;
    if (out_dir && n > 0) snprintf(out_dir, n, "%s", dir);
    return true;
}

bool hg_move_to_album(GalApp *app, const char *src_path, const char *dst_dir) {
    (void)app;
    const char *sl = strrchr(src_path, '/');
    const char *fn = sl ? (sl + 1) : src_path;
    char dst[1024];
    unique_dst_path(dst_dir, fn, dst, sizeof(dst));
    if (rename(src_path, dst) == 0) return true;
    if (copy_file_bytes(src_path, dst)) { unlink(src_path); return true; }
    return false;
}

bool hg_copy_to_album(GalApp *app, const char *src_path, const char *dst_dir) {
    (void)app;
    const char *sl = strrchr(src_path, '/');
    const char *fn = sl ? (sl + 1) : src_path;
    char dst[1024];
    unique_dst_path(dst_dir, fn, dst, sizeof(dst));
    return copy_file_bytes(src_path, dst);
}

static bool move_into_special(const char *src_path, const char *special_dir) {
    const char *sl = strrchr(src_path, '/');
    const char *fn = sl ? (sl + 1) : src_path;
    char dst[1024], mp[1080];
    snprintf(dst, sizeof(dst), "%s/%ld_%s", special_dir, (long)time(NULL), fn);
    if (rename(src_path, dst) != 0) {
        if (!copy_file_bytes(src_path, dst)) return false;
        unlink(src_path);
    }
    snprintf(mp, sizeof(mp), "%s.meta", dst);
    FILE *mf = fopen(mp, "w");
    if (mf) { fprintf(mf, "%s\n", src_path); fclose(mf); }
    return true;
}

static bool restore_from_special(GalApp *app, const char *stored_path) {
    char mp[1080], orig[1024] = "";
    snprintf(mp, sizeof(mp), "%s.meta", stored_path);
    FILE *mf = fopen(mp, "r");
    if (mf) {
        if (fgets(orig, sizeof(orig), mf)) orig[strcspn(orig, "\r\n")] = '\0';
        fclose(mf);
    }
    const char *sl = strrchr(stored_path, '/');
    const char *raw = sl ? (sl + 1) : stored_path;
    const char *us = strchr(raw, '_');
    const char *fn = (us && us[1]) ? (us + 1) : raw;

    char dst[1160];
    if (orig[0]) {
        snprintf(dst, sizeof(dst), "%.1159s", orig);
        if (access(dst, F_OK) == 0) {
            char dir[1120];
            snprintf(dir, sizeof(dir), "%s", orig);
            char *dls = strrchr(dir, '/');
            if (dls) *dls = '\0';
            unique_dst_path(dir, fn, dst, sizeof(dst));
        }
    } else {
        unique_dst_path(app->pic_dir, fn, dst, sizeof(dst));
    }

    bool ok = (rename(stored_path, dst) == 0);
    if (!ok && copy_file_bytes(stored_path, dst)) { unlink(stored_path); ok = true; }
    if (ok) unlink(mp);
    return ok;
}

bool hg_move_to_trash(GalApp *app, const char *src_path) {
    hg_ensure_dirs(app);
    return move_into_special(src_path, app->trash_dir);
}

bool hg_restore_from_trash(GalApp *app, const char *trash_file) {
    return restore_from_special(app, trash_file);
}

void hg_empty_trash(GalApp *app) {
    DIR *d = opendir(app->trash_dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char fp[1024];
        snprintf(fp, sizeof(fp), "%s/%s", app->trash_dir, de->d_name);
        unlink(fp);
    }
    closedir(d);
}

bool hg_move_to_vault(GalApp *app, const char *src_path) {
    hg_ensure_dirs(app);
    return move_into_special(src_path, app->vault_dir);
}

bool hg_restore_from_vault(GalApp *app, const char *vault_file) {
    return restore_from_special(app, vault_file);
}

typedef struct {
    char **paths;
    int count;
    bool is_cut;
} ClipData;

static void clip_get_cb(GtkClipboard *cb, GtkSelectionData *sel, guint info, gpointer user_data) {
    (void)cb;
    ClipData *cd = (ClipData *)user_data;
    if (!cd || cd->count <= 0) return;

    GString *s = g_string_new(NULL);
    if (info == 1) {
        g_string_append(s, cd->is_cut ? "cut" : "copy");
        for (int i = 0; i < cd->count; i++) {
            char *uri = g_filename_to_uri(cd->paths[i], NULL, NULL);
            if (uri) { g_string_append_printf(s, "\n%s", uri); g_free(uri); }
        }
        gtk_selection_data_set(sel, gdk_atom_intern("x-special/gnome-copied-files", FALSE), 8, (const guchar *)s->str, (gint)s->len);
    } else if (info == 2) {
        for (int i = 0; i < cd->count; i++) {
            char *uri = g_filename_to_uri(cd->paths[i], NULL, NULL);
            if (uri) { g_string_append_printf(s, "%s\r\n", uri); g_free(uri); }
        }
        gtk_selection_data_set(sel, gdk_atom_intern("text/uri-list", FALSE), 8, (const guchar *)s->str, (gint)s->len);
    } else {
        for (int i = 0; i < cd->count; i++) {
            if (i > 0) g_string_append_c(s, '\n');
            g_string_append(s, cd->paths[i]);
        }
        gtk_selection_data_set_text(sel, s->str, (gint)s->len);
    }
    g_string_free(s, TRUE);
}

static void clip_clear_cb(GtkClipboard *cb, gpointer user_data) {
    (void)cb;
    ClipData *cd = (ClipData *)user_data;
    if (!cd) return;
    for (int i = 0; i < cd->count; i++) free(cd->paths[i]);
    free(cd->paths);
    free(cd);
}

void hg_clipboard_set_files(GalApp *app, char **paths, int count, bool is_cut) {
    (void)app;
    if (!paths || count <= 0) return;
    ClipData *cd = (ClipData *)calloc(1, sizeof(ClipData));
    cd->paths = (char **)calloc((size_t)count, sizeof(char *));
    cd->count = count;
    cd->is_cut = is_cut;
    for (int i = 0; i < count; i++) cd->paths[i] = strdup(paths[i]);

    static GtkTargetEntry targets[] = {
        { (gchar *)"x-special/gnome-copied-files", 0, 1 },
        { (gchar *)"text/uri-list",                0, 2 },
        { (gchar *)"UTF8_STRING",                  0, 3 }
    };
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_with_data(cb, targets, 3, clip_get_cb, clip_clear_cb, cd);
}

void hg_open_in_folder(GalApp *app, const char *path) {
    if (!path || !path[0]) return;
    char cmd[1800];
    snprintf(cmd, sizeof(cmd),
        "(dbus-send --session --dest=org.freedesktop.FileManager1 --type=method_call "
        "/org/freedesktop/FileManager1 org.freedesktop.FileManager1.ShowItems "
        "array:string:\"file://%s\" string:\"\" 2>/dev/null || thunar \"%s\" 2>/dev/null || xdg-open \"%s\") >/dev/null 2>&1 &",
        path, path, app->pic_dir);
    hg_spawn_detached(cmd);
}

void hg_launch_video_external_fallback(const char *path) {
    if (!path || !path[0]) return;
    char cmd[1400];
    snprintf(cmd, sizeof(cmd), "mpv --force-window=yes --osc=yes \"%s\" >/dev/null 2>&1 &", path);
    hg_spawn_detached(cmd);
}

static bool files_identical(const char *p1, const char *p2) {
    FILE *f1 = fopen(p1, "rb"), *f2 = fopen(p2, "rb");
    if (!f1 || !f2) { if (f1) fclose(f1); if (f2) fclose(f2); return false; }
    unsigned char b1[16384], b2[16384];
    bool same = true;
    while (true) {
        size_t n1 = fread(b1, 1, sizeof(b1), f1);
        size_t n2 = fread(b2, 1, sizeof(b2), f2);
        if (n1 != n2 || (n1 > 0 && memcmp(b1, b2, n1) != 0)) { same = false; break; }
        if (n1 == 0) break;
    }
    fclose(f1);
    fclose(f2);
    return same;
}

int hg_find_duplicates(GalApp *app, DupEntry *out, int max_out) {
    bool *used = (bool *)calloc((size_t)app->item_count, sizeof(bool));
    int cnt = 0, gid = 0;

    for (int i = 0; i < app->item_count && cnt < max_out; i++) {
        if (used[i] || app->items[i].size <= 0) continue;
        bool found_dup = false;
        for (int j = i + 1; j < app->item_count && cnt < max_out; j++) {
            if (used[j] || app->items[j].size != app->items[i].size) continue;
            if (files_identical(app->items[i].fullpath, app->items[j].fullpath)) {
                if (!found_dup) {
                    found_dup = true;
                    gid++;
                    used[i] = true;
                }
                used[j] = true;
                out[cnt].group_id = gid;
                out[cnt].item_idx = j;
                cnt++;
            }
        }
    }
    free(used);
    return cnt;
}
