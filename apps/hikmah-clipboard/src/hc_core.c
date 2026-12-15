#include "hikmah-clipboard.h"

volatile sig_atomic_t g_hc_toggle_req = 0;
volatile sig_atomic_t g_hc_emoji_req  = 0;
volatile sig_atomic_t g_hc_quit_req   = 0;

uint64_t hc_fnv1a(const void *data, size_t len) {
    const unsigned char *p = (const unsigned char *)data;
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void parse_hex_rgb(const char *hex, double *r, double *g, double *b) {
    *r = 0.0; *g = 0.47; *b = 0.84;
    if (!hex || hex[0] != '#') return;
    unsigned int rv = 0, gv = 0, bv = 0;
    if (strlen(hex) == 7 && sscanf(hex + 1, "%02x%02x%02x", &rv, &gv, &bv) == 3) {
        *r = rv / 255.0; *g = gv / 255.0; *b = bv / 255.0;
    }
}

void hc_read_sys_theme(ClipApp *app) {
    bool dk = true;
    char acc[16] = HC_DEFAULT_ACCENT;
    struct stat st;
    app->sys_mtime = (stat(app->sys_conf, &st) == 0) ? st.st_mtime : 0;

    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char ln[256];
        while (fgets(ln, sizeof(ln), f)) {
            ln[strcspn(ln, "\r\n")] = '\0';
            if (strncmp(ln, "THEME=", 6) == 0)
                dk = (strcasecmp(ln + 6, "light") != 0);
            else if (strncmp(ln, "ACCENT_COLOR=", 13) == 0 && ln[13] == '#' && strlen(ln + 13) >= 7)
                snprintf(acc, sizeof(acc), "%.15s", ln + 13);
        }
        fclose(f);
    }
    app->sys_dark = dk;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", acc);
    parse_hex_rgb(app->accent_hex, &app->acc_r, &app->acc_g, &app->acc_b);
    double lum = 0.299 * app->acc_r + 0.587 * app->acc_g + 0.114 * app->acc_b;
    app->accent_is_light = (lum > 0.58);
}

void hc_fmt_rel_time(time_t ts, char *out, size_t n) {
    time_t now = time(NULL);
    long diff = (long)(now - ts);
    if (diff < 15)         snprintf(out, n, "Just now");
    else if (diff < 60)    snprintf(out, n, "%lds ago", diff);
    else if (diff < 3600)  snprintf(out, n, "%ldm ago", diff / 60);
    else if (diff < 86400) snprintf(out, n, "%ldh ago", diff / 3600);
    else                   snprintf(out, n, "%ldd ago", diff / 86400);
}

void hc_item_clear(ClipItem *it) {
    if (!it) return;
    if (it->text)  { free(it->text); it->text = NULL; }
    if (it->thumb) { g_object_unref(it->thumb); it->thumb = NULL; }
    memset(it, 0, sizeof(*it));
}

void hc_free_all(ClipApp *app) {
    for (int i = 0; i < app->count; i++) hc_item_clear(&app->items[i]);
    app->count = 0;
}

static GdkPixbuf *make_thumb(GdkPixbuf *pb) {
    if (!pb) return NULL;
    int w = gdk_pixbuf_get_width(pb);
    int h = gdk_pixbuf_get_height(pb);
    if (w <= 0 || h <= 0) return NULL;
    double sc = fmin(284.0 / (double)w, 92.0 / (double)h);
    if (sc > 1.0) sc = 1.0;
    int tw = (int)(w * sc), th = (int)(h * sc);
    if (tw < 16) tw = 16;
    if (th < 16) th = 16;
    return gdk_pixbuf_scale_simple(pb, tw, th, GDK_INTERP_BILINEAR);
}

static void evict_oldest_unpinned_if_full(ClipApp *app) {
    if (app->count < HC_MAX_ITEMS) return;
    int victim = -1;
    for (int i = app->count - 1; i >= 0; i--) {
        if (!app->items[i].pinned) { victim = i; break; }
    }
    if (victim < 0) victim = app->count - 1;
    if (app->items[victim].kind == CLIP_IMAGE && app->items[victim].img_path[0]) {
        unlink(app->items[victim].img_path);
    }
    hc_item_clear(&app->items[victim]);
    for (int i = victim; i < app->count - 1; i++) app->items[i] = app->items[i + 1];
    app->count--;
}

static int find_by_hash(const ClipApp *app, uint64_t hash, ClipKind kind) {
    for (int i = 0; i < app->count; i++) {
        if (app->items[i].kind == kind && app->items[i].hash == hash) return i;
    }
    return -1;
}

static void move_item_to_top(ClipApp *app, int idx, time_t new_ts) {
    if (idx <= 0 || idx >= app->count) {
        if (idx == 0 && app->count > 0) app->items[0].ts = new_ts;
        return;
    }
    ClipItem tmp = app->items[idx];
    tmp.ts = new_ts;
    for (int i = idx; i > 0; i--) app->items[i] = app->items[i - 1];
    app->items[0] = tmp;
}

void hc_add_text(ClipApp *app, const char *text, bool pinned, time_t ts) {
    if (!text || !text[0]) return;
    size_t len = strlen(text);
    if (len > HC_MAX_TEXT_BYTES) len = HC_MAX_TEXT_BYTES;

    bool non_ws = false;
    for (size_t i = 0; i < len; i++) {
        if (!isspace((unsigned char)text[i])) { non_ws = true; break; }
    }
    if (!non_ws) return;

    uint64_t h = hc_fnv1a(text, len);
    int dup = find_by_hash(app, h, CLIP_TEXT);
    if (dup >= 0) {
        if (pinned) app->items[dup].pinned = true;
        move_item_to_top(app, dup, ts ? ts : time(NULL));
        return;
    }

    evict_oldest_unpinned_if_full(app);
    for (int i = app->count; i > 0; i--) app->items[i] = app->items[i - 1];
    ClipItem *it = &app->items[0];
    memset(it, 0, sizeof(*it));
    it->hash   = h;
    it->kind   = CLIP_TEXT;
    it->pinned = pinned;
    it->ts     = ts ? ts : time(NULL);
    it->text   = malloc(len + 1);
    if (it->text) {
        memcpy(it->text, text, len);
        it->text[len] = '\0';
        app->count++;
    }
}

void hc_add_image_file(ClipApp *app, const char *path, int w, int h, uint64_t hash, bool pinned, time_t ts) {
    if (!path || !path[0] || access(path, R_OK) != 0) return;
    int dup = find_by_hash(app, hash, CLIP_IMAGE);
    if (dup >= 0) {
        if (pinned) app->items[dup].pinned = true;
        move_item_to_top(app, dup, ts ? ts : time(NULL));
        return;
    }
    GdkPixbuf *pb = gdk_pixbuf_new_from_file(path, NULL);
    if (!pb) return;

    evict_oldest_unpinned_if_full(app);
    for (int i = app->count; i > 0; i--) app->items[i] = app->items[i - 1];
    ClipItem *it = &app->items[0];
    memset(it, 0, sizeof(*it));
    it->hash   = hash;
    it->kind   = CLIP_IMAGE;
    it->pinned = pinned;
    it->ts     = ts ? ts : time(NULL);
    it->img_w  = (w > 0) ? w : gdk_pixbuf_get_width(pb);
    it->img_h  = (h > 0) ? h : gdk_pixbuf_get_height(pb);
    snprintf(it->img_path, sizeof(it->img_path), "%.639s", path);
    it->thumb  = make_thumb(pb);
    g_object_unref(pb);
    app->count++;
}

void hc_add_image_pixbuf(ClipApp *app, GdkPixbuf *pb, bool pinned, time_t ts) {
    if (!pb) return;
    int w = gdk_pixbuf_get_width(pb);
    int h = gdk_pixbuf_get_height(pb);
    if (w < 2 || h < 2) return;

    guchar *px = gdk_pixbuf_get_pixels(pb);
    size_t sz  = gdk_pixbuf_get_byte_length(pb);
    size_t sample_len = (sz > 65536) ? 65536 : sz;
    uint64_t hash = hc_fnv1a(px, sample_len) ^ ((uint64_t)w << 32) ^ (uint64_t)h;

    int dup = find_by_hash(app, hash, CLIP_IMAGE);
    if (dup >= 0) {
        if (pinned) app->items[dup].pinned = true;
        move_item_to_top(app, dup, ts ? ts : time(NULL));
        return;
    }

    char path[640];
    snprintf(path, sizeof(path), "%s/img_%016llx.png", app->data_dir, (unsigned long long)hash);
    if (!gdk_pixbuf_save(pb, path, "png", NULL, NULL)) return;

    evict_oldest_unpinned_if_full(app);
    for (int i = app->count; i > 0; i--) app->items[i] = app->items[i - 1];
    ClipItem *it = &app->items[0];
    memset(it, 0, sizeof(*it));
    it->hash   = hash;
    it->kind   = CLIP_IMAGE;
    it->pinned = pinned;
    it->ts     = ts ? ts : time(NULL);
    it->img_w  = w;
    it->img_h  = h;
    snprintf(it->img_path, sizeof(it->img_path), "%.639s", path);
    it->thumb  = make_thumb(pb);
    app->count++;
}

void hc_toggle_pin(ClipApp *app, int idx) {
    if (idx < 0 || idx >= app->count) return;
    app->items[idx].pinned = !app->items[idx].pinned;
    hc_save_persistent(app);
}

void hc_delete_item(ClipApp *app, int idx) {
    if (idx < 0 || idx >= app->count) return;
    if (app->items[idx].kind == CLIP_IMAGE && app->items[idx].img_path[0]) {
        unlink(app->items[idx].img_path);
    }
    hc_item_clear(&app->items[idx]);
    for (int i = idx; i < app->count - 1; i++) app->items[i] = app->items[i + 1];
    app->count--;
    hc_save_persistent(app);
}

void hc_clear_unpinned(ClipApp *app) {
    int dst = 0;
    for (int i = 0; i < app->count; i++) {
        if (app->items[i].pinned) {
            if (dst != i) app->items[dst] = app->items[i];
            dst++;
        } else {
            if (app->items[i].kind == CLIP_IMAGE && app->items[i].img_path[0]) {
                unlink(app->items[i].img_path);
            }
            hc_item_clear(&app->items[i]);
        }
    }
    app->count = dst;
    hc_save_persistent(app);
}

void hc_save_persistent(ClipApp *app) {
    FILE *f = fopen(app->store_file, "wb");
    if (!f) return;
    uint32_t magic = 0x48434C31;
    uint32_t cnt = (uint32_t)app->count;
    fwrite(&magic, sizeof(magic), 1, f);
    fwrite(&cnt,   sizeof(cnt),   1, f);
    for (int i = 0; i < app->count; i++) {
        const ClipItem *it = &app->items[i];
        uint8_t kind = (uint8_t)it->kind;
        uint8_t pin  = it->pinned ? 1 : 0;
        int64_t ts   = (int64_t)it->ts;
        fwrite(&kind, sizeof(kind), 1, f);
        fwrite(&pin,  sizeof(pin),  1, f);
        fwrite(&ts,   sizeof(ts),   1, f);
        fwrite(&it->hash, sizeof(it->hash), 1, f);
        if (it->kind == CLIP_TEXT) {
            uint32_t tlen = it->text ? (uint32_t)strlen(it->text) : 0;
            fwrite(&tlen, sizeof(tlen), 1, f);
            if (tlen > 0) fwrite(it->text, 1, tlen, f);
        } else {
            int32_t iw = it->img_w, ih = it->img_h;
            uint32_t plen = (uint32_t)strlen(it->img_path);
            fwrite(&iw,   sizeof(iw),   1, f);
            fwrite(&ih,   sizeof(ih),   1, f);
            fwrite(&plen, sizeof(plen), 1, f);
            if (plen > 0) fwrite(it->img_path, 1, plen, f);
        }
    }
    fclose(f);
}

void hc_load_persistent(ClipApp *app) {
    FILE *f = fopen(app->store_file, "rb");
    if (!f) return;
    uint32_t magic = 0, cnt = 0;
    if (fread(&magic, sizeof(magic), 1, f) != 1 || magic != 0x48434C31 ||
        fread(&cnt, sizeof(cnt), 1, f) != 1 || cnt > HC_MAX_ITEMS) {
        fclose(f);
        return;
    }
    for (uint32_t i = 0; i < cnt && app->count < HC_MAX_ITEMS; i++) {
        uint8_t kind = 0, pin = 0;
        int64_t ts = 0;
        uint64_t hash = 0;
        if (fread(&kind, 1, 1, f) != 1 || fread(&pin, 1, 1, f) != 1 ||
            fread(&ts, sizeof(ts), 1, f) != 1 || fread(&hash, sizeof(hash), 1, f) != 1) break;

        if (kind == CLIP_TEXT) {
            uint32_t tlen = 0;
            if (fread(&tlen, sizeof(tlen), 1, f) != 1 || tlen > HC_MAX_TEXT_BYTES) break;
            char *buf = malloc(tlen + 1);
            if (!buf) break;
            if (tlen > 0 && fread(buf, 1, tlen, f) != tlen) { free(buf); break; }
            buf[tlen] = '\0';
            if (tlen > 0) {
                ClipItem *it = &app->items[app->count++];
                memset(it, 0, sizeof(*it));
                it->kind   = CLIP_TEXT;
                it->pinned = (pin != 0);
                it->ts     = (time_t)ts;
                it->hash   = hash;
                it->text   = buf;
            } else {
                free(buf);
            }
        } else if (kind == CLIP_IMAGE) {
            int32_t iw = 0, ih = 0;
            uint32_t plen = 0;
            if (fread(&iw, sizeof(iw), 1, f) != 1 || fread(&ih, sizeof(ih), 1, f) != 1 ||
                fread(&plen, sizeof(plen), 1, f) != 1 || plen >= 640) break;
            char pbuf[640];
            if (plen > 0 && fread(pbuf, 1, plen, f) != plen) break;
            pbuf[plen] = '\0';
            if (access(pbuf, R_OK) == 0) {
                GdkPixbuf *pb = gdk_pixbuf_new_from_file(pbuf, NULL);
                if (pb) {
                    ClipItem *it = &app->items[app->count++];
                    memset(it, 0, sizeof(*it));
                    it->kind   = CLIP_IMAGE;
                    it->pinned = (pin != 0);
                    it->ts     = (time_t)ts;
                    it->hash   = hash;
                    it->img_w  = iw;
                    it->img_h  = ih;
                    snprintf(it->img_path, sizeof(it->img_path), "%s", pbuf);
                    it->thumb  = make_thumb(pb);
                    g_object_unref(pb);
                }
            }
        }
    }
    fclose(f);
}

static bool is_terminal_wm_class(Display *dpy, Window w) {
    if (!dpy || !w) return false;
    XClassHint ch;
    memset(&ch, 0, sizeof(ch));
    bool term = false;
    if (XGetClassHint(dpy, w, &ch)) {
        const char *cls[2] = { ch.res_name ? ch.res_name : "", ch.res_class ? ch.res_class : "" };
        for (int i = 0; i < 2; i++) {
            if (strcasestr(cls[i], "markaz") || strcasestr(cls[i], "terminal") ||
                strcasestr(cls[i], "xterm")  || strcasestr(cls[i], "alacritty") ||
                strcasestr(cls[i], "kitty")  || strcasestr(cls[i], "konsole") ||
                strcasestr(cls[i], "urxvt")  || strcasestr(cls[i], "tilix")) {
                term = true;
                break;
            }
        }
        if (ch.res_name)  XFree(ch.res_name);
        if (ch.res_class) XFree(ch.res_class);
    }
    return term;
}

void hc_capture_prev_window(ClipApp *app) {
    app->prev_xwin = None;
    app->prev_is_terminal = false;
    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gdpy || !GDK_IS_X11_DISPLAY(gdpy)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdpy);
    if (!dpy) return;

    gdk_x11_display_error_trap_push(gdpy);
    Window root = DefaultRootWindow(dpy);
    Atom a_act = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
    Atom type = None; int fmt = 0; unsigned long nitems = 0, after = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(dpy, root, a_act, 0, 1, False, XA_WINDOW,
                           &type, &fmt, &nitems, &after, &data) == Success && data) {
        if (nitems >= 1) {
            Window aw = *(Window *)data;
            Window own_w = (app->win && gtk_widget_get_window(app->win))
                           ? gdk_x11_window_get_xid(gtk_widget_get_window(app->win)) : None;
            if (aw && aw != own_w) {
                app->prev_xwin = aw;
                app->prev_is_terminal = is_terminal_wm_class(dpy, aw);
            }
        }
        XFree(data);
    }
    gdk_x11_display_error_trap_pop_ignored(gdpy);
}

static gboolean on_reset_self_flag(gpointer data) {
    ClipApp *app = (ClipApp *)data;
    app->self_setting = false;
    app->self_reset_tid = 0;
    return G_SOURCE_REMOVE;
}

static void mark_self_setting(ClipApp *app) {
    app->self_setting = true;
    if (app->self_reset_tid > 0) g_source_remove(app->self_reset_tid);
    app->self_reset_tid = g_timeout_add(450, on_reset_self_flag, app);
}

static gboolean on_send_paste_keys(gpointer data) {
    ClipApp *app = (ClipApp *)data;
    app->paste_tid = 0;

    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gdpy || !GDK_IS_X11_DISPLAY(gdpy)) return G_SOURCE_REMOVE;
    Display *dpy = gdk_x11_display_get_xdisplay(gdpy);
    if (!dpy) return G_SOURCE_REMOVE;

    gdk_x11_display_error_trap_push(gdpy);
    if (app->prev_xwin != None) {
        XSetInputFocus(dpy, app->prev_xwin, RevertToParent, CurrentTime);
        XFlush(dpy);
    }

    KeyCode kc_ctrl  = XKeysymToKeycode(dpy, XK_Control_L);
    KeyCode kc_shift = XKeysymToKeycode(dpy, XK_Shift_L);
    KeyCode kc_v     = XKeysymToKeycode(dpy, XK_v);
    KeyCode kc_super = XKeysymToKeycode(dpy, XK_Super_L);
    if (kc_super) XTestFakeKeyEvent(dpy, kc_super, False, CurrentTime);

    if (kc_ctrl && kc_v) {
        XTestFakeKeyEvent(dpy, kc_ctrl, True, CurrentTime);
        if (app->prev_is_terminal && kc_shift)
            XTestFakeKeyEvent(dpy, kc_shift, True, CurrentTime);
        XTestFakeKeyEvent(dpy, kc_v, True, CurrentTime);
        XTestFakeKeyEvent(dpy, kc_v, False, CurrentTime);
        if (app->prev_is_terminal && kc_shift)
            XTestFakeKeyEvent(dpy, kc_shift, False, CurrentTime);
        XTestFakeKeyEvent(dpy, kc_ctrl, False, CurrentTime);
        XFlush(dpy);
    }
    gdk_x11_display_error_trap_pop_ignored(gdpy);
    return G_SOURCE_REMOVE;
}

void hc_put_text_and_paste(ClipApp *app, const char *text, bool auto_paste) {
    if (!text || !text[0]) return;
    mark_self_setting(app);
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (cb) gtk_clipboard_set_text(cb, text, -1);

    hc_ui_hide_popup(app);
    if (auto_paste) {
        if (app->paste_tid > 0) g_source_remove(app->paste_tid);
        app->paste_tid = g_timeout_add(95, on_send_paste_keys, app);
    }
}

void hc_put_item_and_paste(ClipApp *app, int idx, bool auto_paste) {
    if (idx < 0 || idx >= app->count) return;
    ClipItem *it = &app->items[idx];
    mark_self_setting(app);

    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (it->kind == CLIP_TEXT && it->text) {
        if (cb) gtk_clipboard_set_text(cb, it->text, -1);
    } else if (it->kind == CLIP_IMAGE && it->img_path[0]) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file(it->img_path, NULL);
        if (pb) {
            if (cb) gtk_clipboard_set_image(cb, pb);
            g_object_unref(pb);
        }
    }

    move_item_to_top(app, idx, time(NULL));
    hc_save_persistent(app);
    hc_ui_hide_popup(app);

    if (auto_paste) {
        if (app->paste_tid > 0) g_source_remove(app->paste_tid);
        app->paste_tid = g_timeout_add(95, on_send_paste_keys, app);
    }
}

/* ==================== RECENT EMOJIS / SYMBOLS (MRU) ==================== */
void hc_load_recents(ClipApp *app) {
    app->recent_cnt = 0;
    FILE *f = fopen(app->recent_file, "r");
    if (!f) return;
    char ln[128];
    while (fgets(ln, sizeof(ln), f) && app->recent_cnt < HC_MAX_RECENT) {
        ln[strcspn(ln, "\r\n")] = '\0';
        if (ln[0]) snprintf(app->recents[app->recent_cnt++], 64, "%.63s", ln);
    }
    fclose(f);
}

static void hc_save_recents(const ClipApp *app) {
    FILE *f = fopen(app->recent_file, "w");
    if (!f) return;
    for (int i = 0; i < app->recent_cnt; i++) fprintf(f, "%s\n", app->recents[i]);
    fclose(f);
}

void hc_record_recent(ClipApp *app, const char *glyph) {
    if (!glyph || !glyph[0]) return;
    int found = -1;
    for (int i = 0; i < app->recent_cnt; i++) {
        if (strcmp(app->recents[i], glyph) == 0) { found = i; break; }
    }
    if (found == 0) return;
    if (found > 0) {
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "%.63s", app->recents[found]);
        for (int i = found; i > 0; i--) snprintf(app->recents[i], 64, "%.63s", app->recents[i - 1]);
        snprintf(app->recents[0], 64, "%.63s", tmp);
    } else {
        int lim = (app->recent_cnt < HC_MAX_RECENT) ? app->recent_cnt : (HC_MAX_RECENT - 1);
        for (int i = lim; i > 0; i--) snprintf(app->recents[i], 64, "%.63s", app->recents[i - 1]);
        snprintf(app->recents[0], 64, "%.63s", glyph);
        if (app->recent_cnt < HC_MAX_RECENT) app->recent_cnt++;
    }
    hc_save_recents(app);
}
