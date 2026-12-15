#include "hikmah-snip.h"

void hs_parse_hex_rgb(const char *hex, double *r, double *g, double *b) {
    *r = 0.0; *g = 0.47; *b = 0.84;
    if (!hex || hex[0] != '#') return;
    unsigned int rv = 0, gv = 0, bv = 0;
    if (strlen(hex) == 7 && sscanf(hex + 1, "%02x%02x%02x", &rv, &gv, &bv) == 3) {
        *r = rv / 255.0; *g = gv / 255.0; *b = bv / 255.0;
    }
}

void hs_load_config(SnipApp *app) {
    app->sys_dark = true;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", HS_DEFAULT_ACCENT);
    app->auto_save = false;
    app->delay_sec = 0;

    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char ln[256];
        while (fgets(ln, sizeof(ln), f)) {
            ln[strcspn(ln, "\r\n")] = '\0';
            if (strncmp(ln, "THEME=", 6) == 0)
                app->sys_dark = (strcasecmp(ln + 6, "light") != 0);
            else if (strncmp(ln, "ACCENT_COLOR=", 13) == 0 && ln[13] == '#' && strlen(ln + 13) >= 7)
                snprintf(app->accent_hex, sizeof(app->accent_hex), "%.15s", ln + 13);
        }
        fclose(f);
    }
    hs_parse_hex_rgb(app->accent_hex, &app->acc_r, &app->acc_g, &app->acc_b);

    FILE *sf = fopen(app->snip_conf, "r");
    if (sf) {
        char ln[128];
        while (fgets(ln, sizeof(ln), sf)) {
            ln[strcspn(ln, "\r\n")] = '\0';
            if (strncmp(ln, "AUTO_SAVE=", 10) == 0)
                app->auto_save = (atoi(ln + 10) != 0);
        }
        fclose(sf);
    }
}

void hs_save_config(const SnipApp *app) {
    char dir[600];
    snprintf(dir, sizeof(dir), "%s/.config", app->home_dir);        mkdir(dir, 0755);
    snprintf(dir, sizeof(dir), "%s/.config/hikmah", app->home_dir); mkdir(dir, 0755);
    FILE *f = fopen(app->snip_conf, "w");
    if (!f) return;
    fprintf(f, "AUTO_SAVE=%d\n", app->auto_save ? 1 : 0);
    fclose(f);
}

static void get_win_title(Display *dpy, Window w, char *out, size_t n) {
    out[0] = '\0';
    Atom a_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom a_utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    Atom type = None; int fmt = 0; unsigned long nitems = 0, after = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(dpy, w, a_name, 0, 64, False, a_utf8,
                           &type, &fmt, &nitems, &after, &data) == Success && data) {
        snprintf(out, n, "%.*s", (int)(nitems < n - 1 ? nitems : n - 1), (char *)data);
        XFree(data);
        return;
    }
    char *legacy = NULL;
    if (XFetchName(dpy, w, &legacy) && legacy) {
        snprintf(out, n, "%s", legacy);
        XFree(legacy);
    }
}

static bool is_skip_window_type(Display *dpy, Window w) {
    Atom a_type = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    Atom a_desk = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    Atom a_dock = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    Atom type = None; int fmt = 0; unsigned long nitems = 0, after = 0;
    unsigned char *data = NULL;
    bool skip = false;
    if (XGetWindowProperty(dpy, w, a_type, 0, 8, False, XA_ATOM,
                           &type, &fmt, &nitems, &after, &data) == Success && data) {
        Atom *atoms = (Atom *)data;
        for (unsigned long i = 0; i < nitems; i++) {
            if (atoms[i] == a_desk || atoms[i] == a_dock) { skip = true; break; }
        }
        XFree(data);
    }
    if (skip) return true;

    Atom a_st  = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom a_hid = XInternAtom(dpy, "_NET_WM_STATE_HIDDEN", False);
    if (XGetWindowProperty(dpy, w, a_st, 0, 16, False, XA_ATOM,
                           &type, &fmt, &nitems, &after, &data) == Success && data) {
        Atom *atoms = (Atom *)data;
        for (unsigned long i = 0; i < nitems; i++) {
            if (atoms[i] == a_hid) { skip = true; break; }
        }
        XFree(data);
    }
    return skip;
}

void hs_scan_x11_windows(SnipApp *app) {
    app->win_cnt = 0;
    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gdpy || !GDK_IS_X11_DISPLAY(gdpy)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdpy);
    if (!dpy) return;

    gdk_x11_display_error_trap_push(gdpy);
    Window root = DefaultRootWindow(dpy);
    Atom a_stack = XInternAtom(dpy, "_NET_CLIENT_LIST_STACKING", False);
    Atom a_ext   = XInternAtom(dpy, "_NET_FRAME_EXTENTS", False);
    Atom type = None; int fmt = 0; unsigned long nitems = 0, after = 0;
    unsigned char *data = NULL;

    if (XGetWindowProperty(dpy, root, a_stack, 0, 512, False, XA_WINDOW,
                           &type, &fmt, &nitems, &after, &data) == Success && data) {
        Window *wins = (Window *)data;
        for (long i = (long)nitems - 1; i >= 0 && app->win_cnt < HS_MAX_WINS; i--) {
            Window w = wins[i];
            XWindowAttributes attr;
            if (!XGetWindowAttributes(dpy, w, &attr)) continue;
            if (attr.map_state != IsViewable || attr.width < 24 || attr.height < 24) continue;
            if (is_skip_window_type(dpy, w)) continue;

            int rx = 0, ry = 0;
            Window child = None;
            XTranslateCoordinates(dpy, w, root, 0, 0, &rx, &ry, &child);
            int rw = attr.width, rh = attr.height;

            Atom et = None; int ef = 0; unsigned long en = 0, ea = 0;
            unsigned char *ed = NULL;
            if (XGetWindowProperty(dpy, w, a_ext, 0, 4, False, XA_CARDINAL,
                                   &et, &ef, &en, &ea, &ed) == Success && ed) {
                if (en >= 4) {
                    unsigned long *fe = (unsigned long *)ed;
                    rx -= (int)fe[0];
                    ry -= (int)fe[2];
                    rw += (int)(fe[0] + fe[1]);
                    rh += (int)(fe[2] + fe[3]);
                }
                XFree(ed);
            }

            if (rx < 0) { rw += rx; rx = 0; }
            if (ry < 0) { rh += ry; ry = 0; }
            if (rx + rw > app->scr_w) rw = app->scr_w - rx;
            if (ry + rh > app->scr_h) rh = app->scr_h - ry;
            if (rw < 20 || rh < 20) continue;

            WinRect *wr = &app->wins[app->win_cnt++];
            wr->xwin = w;
            wr->x = rx; wr->y = ry; wr->w = rw; wr->h = rh;
            get_win_title(dpy, w, wr->title, sizeof(wr->title));
            if (!wr->title[0]) snprintf(wr->title, sizeof(wr->title), "Window");
        }
        XFree(data);
    }
    gdk_x11_display_error_trap_pop_ignored(gdpy);
}

int hs_find_window_at(const SnipApp *app, double x, double y) {
    for (int i = 0; i < app->win_cnt; i++) {
        const WinRect *wr = &app->wins[i];
        if (x >= wr->x && x <= wr->x + wr->w && y >= wr->y && y <= wr->y + wr->h)
            return i;
    }
    return -1;
}

GdkPixbuf *hs_capture_root_screen(int *out_w, int *out_h) {
    GdkWindow *root = gdk_get_default_root_window();
    if (!root) return NULL;
    int w = gdk_window_get_width(root);
    int h = gdk_window_get_height(root);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return gdk_pixbuf_get_from_window(root, 0, 0, w, h);
}

bool hs_copy_png_to_clipboard(SnipApp *app, GdkPixbuf *pb) {
    if (!pb) return false;
    snprintf(app->tmp_png, sizeof(app->tmp_png), "/tmp/hikmah-snip-%d.png", (int)getuid());
    if (!gdk_pixbuf_save(pb, app->tmp_png, "png", NULL, NULL)) return false;

    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (cb) {
        gtk_clipboard_set_image(cb, pb);
        gtk_clipboard_store(cb);
    }

    if (access("/usr/bin/xclip", X_OK) == 0) {
        char cmd[512];
        snprintf(cmd, sizeof(cmd), "xclip -selection clipboard -t image/png -i '%s' >/dev/null 2>&1 &", app->tmp_png);
        gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", cmd, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    }
    return true;
}

void hs_copy_text_to_clipboard(const char *text) {
    if (!text || !text[0]) return;
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (cb) gtk_clipboard_set_text(cb, text, -1);

    if (access("/usr/bin/xclip", X_OK) == 0) {
        char tf[128];
        snprintf(tf, sizeof(tf), "/tmp/hikmah-snip-ocr-%d.txt", (int)getuid());
        FILE *f = fopen(tf, "w");
        if (f) {
            fwrite(text, 1, strlen(text), f);
            fclose(f);
            char cmd[320];
            snprintf(cmd, sizeof(cmd), "xclip -selection clipboard -i '%s' >/dev/null 2>&1 &", tf);
            gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", cmd, NULL };
            g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
        }
    }
}

bool hs_save_to_screenshots(SnipApp *app, char *out_path, size_t n) {
    if (!app->result_pb) return false;
    if (app->is_saved && app->saved_path[0] && access(app->saved_path, F_OK) == 0) {
        if (out_path) snprintf(out_path, n, "%s", app->saved_path);
        return true;
    }

    char dir1[600], dir2[640];
    snprintf(dir1, sizeof(dir1), "%s/Pictures", app->home_dir);             mkdir(dir1, 0755);
    snprintf(dir2, sizeof(dir2), "%s/Pictures/Screenshots", app->home_dir); mkdir(dir2, 0755);

    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);
    char stamp[64];
    strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", tmv);

    char dst[768];
    snprintf(dst, sizeof(dst), "%s/Screenshot_%s.png", dir2, stamp);
    for (int i = 2; i < 100 && access(dst, F_OK) == 0; i++) {
        snprintf(dst, sizeof(dst), "%s/Screenshot_%s_%d.png", dir2, stamp, i);
    }

    if (!gdk_pixbuf_save(app->result_pb, dst, "png", NULL, NULL)) return false;
    snprintf(app->saved_path, sizeof(app->saved_path), "%s", dst);
    app->is_saved = true;
    if (out_path) snprintf(out_path, n, "%s", dst);
    return true;
}

bool hs_save_to_custom_path(SnipApp *app, const char *path) {
    if (!app->result_pb || !path || !path[0]) return false;
    const char *dot = strrchr(path, '.');
    bool is_jpg = (dot && (strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0));
    bool ok = is_jpg ? gdk_pixbuf_save(app->result_pb, path, "jpeg", NULL, "quality", "95", NULL)
                     : gdk_pixbuf_save(app->result_pb, path, "png", NULL, NULL);
    if (ok) {
        snprintf(app->saved_path, sizeof(app->saved_path), "%.767s", path);
        app->is_saved = true;
    }
    return ok;
}

void hs_open_in_gallery(const char *filepath) {
    if (!filepath || !filepath[0]) return;
    if (access("/usr/bin/hikmah-gallery", X_OK) == 0) {
        gchar *argv[] = { (gchar *)"/usr/bin/hikmah-gallery", (gchar *)filepath, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    } else {
        gchar *argv[] = { (gchar *)"xdg-open", (gchar *)filepath, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    }
}

void hs_open_folder(const char *filepath) {
    if (!filepath || !filepath[0]) return;
    if (access("/usr/bin/thunar", X_OK) == 0) {
        gchar *argv[] = { (gchar *)"/usr/bin/thunar", (gchar *)filepath, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    } else {
        char dir[768];
        snprintf(dir, sizeof(dir), "%s", filepath);
        char *sl = strrchr(dir, '/');
        if (sl && sl != dir) *sl = '\0';
        gchar *argv[] = { (gchar *)"xdg-open", (gchar *)dir, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    }
}

char *hs_run_ocr_on_file(const char *png_path) {
    if (!png_path || !png_path[0]) return NULL;
    if (system("command -v tesseract >/dev/null 2>&1") != 0) return NULL;
    char cmd[640];
    snprintf(cmd, sizeof(cmd), "tesseract '%s' stdout --psm 6 2>/dev/null", png_path);
    FILE *pf = popen(cmd, "r");
    if (!pf) return NULL;
    GString *gs = g_string_new(NULL);
    char buf[1024];
    size_t nr;
    while ((nr = fread(buf, 1, sizeof(buf), pf)) > 0) g_string_append_len(gs, buf, (gssize)nr);
    pclose(pf);
    g_strstrip(gs->str);
    if (!gs->str[0]) { g_string_free(gs, TRUE); return NULL; }
    return g_string_free(gs, FALSE);
}
