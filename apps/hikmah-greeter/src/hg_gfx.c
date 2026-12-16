#include "hikmah-greeter.h"

void hg_find_best_wallpaper(const HgUserInfo *u, char *out, size_t n) {
    /* 1. Dedicated Lock Screen Wallpaper chosen in Hikmah Settings */
    if (access("/var/cache/hikmah-greeter/lock-wallpaper", R_OK) == 0) {
        snprintf(out, n, "/var/cache/hikmah-greeter/lock-wallpaper");
        return;
    }
    /* 2. Synced current desktop wallpaper */
    if (access("/var/cache/hikmah-greeter/current-wallpaper", R_OK) == 0) {
        snprintf(out, n, "/var/cache/hikmah-greeter/current-wallpaper");
        return;
    }
    /* 3. LightDM per-user background */
    if (u && u->bg_path[0] && access(u->bg_path, R_OK) == 0) {
        snprintf(out, n, "%s", u->bg_path);
        return;
    }
    /* 4. Default Hikmah OS Bloom Wallpaper & fallbacks */
    static const char *fallbacks[] = {
        "/usr/share/hikmah/wallpapers/hikmah-lock-current.jpg",
        "/usr/share/hikmah/wallpapers/hikmah-lock-current.png",
        HG_DEFAULT_WALL,
        "/usr/share/backgrounds/xfce/xfce-blue.jpg",
        "/usr/share/images/desktop-base/default"
    };
    for (size_t i = 0; i < sizeof(fallbacks) / sizeof(fallbacks[0]); i++) {
        if (access(fallbacks[i], R_OK) == 0) {
            snprintf(out, n, "%s", fallbacks[i]);
            return;
        }
    }
    out[0] = '\0';
}

static cairo_surface_t *make_fallback_gradient(int w, int h) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    cairo_pattern_t *p = cairo_pattern_create_radial(w * 0.5, h * 0.48, 20, w * 0.5, h * 0.5, fmax(w, h) * 0.72);
    cairo_pattern_add_color_stop_rgb(p, 0.0, 0.08, 0.22, 0.48);
    cairo_pattern_add_color_stop_rgb(p, 0.55, 0.04, 0.10, 0.24);
    cairo_pattern_add_color_stop_rgb(p, 1.0, 0.02, 0.04, 0.09);
    cairo_set_source(cr, p);
    cairo_paint(cr);
    cairo_pattern_destroy(p);
    cairo_destroy(cr);
    return s;
}

cairo_surface_t *hg_load_wallpaper_surface(const char *path, int w, int h) {
    if (w < 320) w = 1280;
    if (h < 200) h = 720;
    if (!path || !path[0] || access(path, R_OK) != 0) return make_fallback_gradient(w, h);

    GdkPixbuf *pb = NULL;
    const char *ext = strrchr(path, '.');
    if (ext && strcasecmp(ext, ".svg") == 0) {
        pb = gdk_pixbuf_new_from_file_at_size(path, w, h, NULL);
    } else {
        pb = gdk_pixbuf_new_from_file(path, NULL);
    }
    if (!pb) return make_fallback_gradient(w, h);

    int pw = gdk_pixbuf_get_width(pb);
    int ph = gdk_pixbuf_get_height(pb);
    double sc = fmax((double)w / (double)pw, (double)h / (double)ph);
    double dw = pw * sc, dh = ph * sc;
    double ox = (w - dw) * 0.5, oy = (h - dh) * 0.5;

    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    cairo_translate(cr, ox, oy);
    cairo_scale(cr, sc, sc);
    gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    g_object_unref(pb);
    return s;
}

static void box_blur_pass(uint32_t *src, uint32_t *dst, int w, int h, int rad) {
    int div = rad * 2 + 1;
    for (int y = 0; y < h; y++) {
        uint32_t *srow = src + (size_t)y * (size_t)w;
        uint32_t *drow = dst + (size_t)y * (size_t)w;
        int sr = 0, sg = 0, sb = 0;
        for (int k = -rad; k <= rad; k++) {
            int x = k < 0 ? 0 : (k >= w ? w - 1 : k);
            uint32_t px = srow[x];
            sr += (px >> 16) & 0xFF;
            sg += (px >> 8)  & 0xFF;
            sb +=  px        & 0xFF;
        }
        for (int x = 0; x < w; x++) {
            drow[x] = 0xFF000000U | ((uint32_t)(sr / div) << 16) | ((uint32_t)(sg / div) << 8) | (uint32_t)(sb / div);
            int xo = x - rad;     if (xo < 0) xo = 0;
            int xi = x + rad + 1; if (xi >= w) xi = w - 1;
            uint32_t po = srow[xo], pi = srow[xi];
            sr += (int)((pi >> 16) & 0xFF) - (int)((po >> 16) & 0xFF);
            sg += (int)((pi >> 8)  & 0xFF) - (int)((po >> 8)  & 0xFF);
            sb += (int)( pi        & 0xFF) - (int)( po        & 0xFF);
        }
    }
    for (int x = 0; x < w; x++) {
        int sr = 0, sg = 0, sb = 0;
        for (int k = -rad; k <= rad; k++) {
            int y = k < 0 ? 0 : (k >= h ? h - 1 : k);
            uint32_t px = dst[(size_t)y * (size_t)w + x];
            sr += (px >> 16) & 0xFF;
            sg += (px >> 8)  & 0xFF;
            sb +=  px        & 0xFF;
        }
        for (int y = 0; y < h; y++) {
            src[(size_t)y * (size_t)w + x] =
                0xFF000000U | ((uint32_t)(sr / div) << 16) | ((uint32_t)(sg / div) << 8) | (uint32_t)(sb / div);
            int yo = y - rad;     if (yo < 0) yo = 0;
            int yi = y + rad + 1; if (yi >= h) yi = h - 1;
            uint32_t po = dst[(size_t)yo * (size_t)w + x];
            uint32_t pi = dst[(size_t)yi * (size_t)w + x];
            sr += (int)((pi >> 16) & 0xFF) - (int)((po >> 16) & 0xFF);
            sg += (int)((pi >> 8)  & 0xFF) - (int)((po >> 8)  & 0xFF);
            sb += (int)( pi        & 0xFF) - (int)( po        & 0xFF);
        }
    }
}

cairo_surface_t *hg_make_blurred_surface(cairo_surface_t *src, int radius) {
    if (!src) return NULL;
    int w = cairo_image_surface_get_width(src);
    int h = cairo_image_surface_get_height(src);
    int sw = w / 4, sh = h / 4;
    if (sw < 64) sw = 64;
    if (sh < 36) sh = 36;

    cairo_surface_t *small = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sw, sh);
    cairo_t *cr = cairo_create(small);
    cairo_scale(cr, (double)sw / (double)w, (double)sh / (double)h);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_flush(small);

    uint32_t *px  = (uint32_t *)cairo_image_surface_get_data(small);
    uint32_t *tmp = malloc((size_t)sw * (size_t)sh * sizeof(uint32_t));
    if (tmp && px) {
        int r = radius > 1 ? radius : 6;
        for (int p = 0; p < 3; p++) box_blur_pass(px, tmp, sw, sh, r);
        free(tmp);
    }
    cairo_surface_mark_dirty(small);

    cairo_surface_t *out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *ocr = cairo_create(out);
    cairo_scale(ocr, (double)w / (double)sw, (double)h / (double)sh);
    cairo_set_source_surface(ocr, small, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(ocr), CAIRO_FILTER_BILINEAR);
    cairo_paint(ocr);
    cairo_identity_matrix(ocr);
    cairo_set_source_rgba(ocr, 0.03, 0.05, 0.10, 0.42);
    cairo_rectangle(ocr, 0, 0, w, h);
    cairo_fill(ocr);
    cairo_destroy(ocr);
    cairo_surface_destroy(small);
    return out;
}

cairo_surface_t *hg_load_avatar_surface(const char *path, int size) {
    if (!path || !path[0] || access(path, R_OK) != 0) return NULL;
    GdkPixbuf *pb = gdk_pixbuf_new_from_file(path, NULL);
    if (!pb) return NULL;
    int pw = gdk_pixbuf_get_width(pb), ph = gdk_pixbuf_get_height(pb);
    double sc = fmax((double)size / (double)pw, (double)size / (double)ph);
    double dw = pw * sc, dh = ph * sc;

    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(s);
    cairo_arc(cr, size * 0.5, size * 0.5, size * 0.5, 0, 2.0 * M_PI);
    cairo_clip(cr);
    cairo_translate(cr, (size - dw) * 0.5, (size - dh) * 0.5);
    cairo_scale(cr, sc, sc);
    gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    g_object_unref(pb);
    return s;
}

void hg_draw_icon_path(cairo_t *cr, HgIconKind kind, double x, double y, double sz, int bat_pct, bool bat_chg) {
    cairo_save(cr);
    cairo_translate(cr, x, y);
    double s = sz / 18.0;
    cairo_scale(cr, s, s);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_width(cr, 1.7);

    switch (kind) {
        case HG_IC_POWER:
            cairo_move_to(cr, 9.0, 2.2); cairo_line_to(cr, 9.0, 8.8); cairo_stroke(cr);
            cairo_arc(cr, 9.0, 9.5, 5.8, -0.32 * M_PI, 1.32 * M_PI); cairo_stroke(cr);
            break;
        case HG_IC_RESTART:
            cairo_arc(cr, 9.0, 9.0, 5.8, 0.25 * M_PI, 1.82 * M_PI); cairo_stroke(cr);
            cairo_move_to(cr, 12.6, 2.5); cairo_line_to(cr, 14.8, 5.8); cairo_line_to(cr, 11.2, 6.2);
            cairo_stroke(cr);
            break;
        case HG_IC_SLEEP:
            cairo_arc(cr, 10.2, 9.0, 5.8, 0.35 * M_PI, 1.65 * M_PI);
            cairo_arc_negative(cr, 12.5, 7.6, 4.8, 1.48 * M_PI, 0.48 * M_PI);
            cairo_close_path(cr); cairo_stroke(cr);
            break;
        case HG_IC_KEYBOARD:
            cairo_rectangle(cr, 1.8, 4.2, 14.4, 9.6); cairo_stroke(cr);
            cairo_move_to(cr, 4.2, 7.2);  cairo_line_to(cr, 5.4, 7.2);
            cairo_move_to(cr, 7.2, 7.2);  cairo_line_to(cr, 8.4, 7.2);
            cairo_move_to(cr, 10.2, 7.2); cairo_line_to(cr, 11.4, 7.2);
            cairo_move_to(cr, 13.0, 7.2); cairo_line_to(cr, 14.0, 7.2);
            cairo_move_to(cr, 5.2, 10.8); cairo_line_to(cr, 12.8, 10.8);
            cairo_stroke(cr);
            break;
        case HG_IC_WIFI:
            cairo_arc(cr, 9.0, 14.2, 1.2, 0, 2.0 * M_PI); cairo_fill(cr);
            cairo_arc(cr, 9.0, 14.2, 4.6, 1.22 * M_PI, 1.78 * M_PI); cairo_stroke(cr);
            cairo_arc(cr, 9.0, 14.2, 8.0, 1.20 * M_PI, 1.80 * M_PI); cairo_stroke(cr);
            cairo_arc(cr, 9.0, 14.2, 11.4, 1.18 * M_PI, 1.82 * M_PI); cairo_stroke(cr);
            break;
        case HG_IC_ETH:
            cairo_rectangle(cr, 3.0, 2.8, 12.0, 8.4); cairo_stroke(cr);
            cairo_move_to(cr, 9.0, 11.2); cairo_line_to(cr, 9.0, 15.0);
            cairo_move_to(cr, 5.0, 15.0); cairo_line_to(cr, 13.0, 15.0);
            cairo_stroke(cr);
            break;
        case HG_IC_OFFLINE:
            cairo_arc(cr, 9.0, 9.0, 6.2, 0, 2.0 * M_PI); cairo_stroke(cr);
            cairo_move_to(cr, 4.6, 4.6); cairo_line_to(cr, 13.4, 13.4); cairo_stroke(cr);
            break;
        case HG_IC_BATTERY: {
            cairo_rectangle(cr, 1.5, 4.8, 13.4, 8.4); cairo_stroke(cr);
            cairo_rectangle(cr, 15.4, 7.2, 1.5, 3.6); cairo_fill(cr);
            double frac = (bat_pct < 0 ? 0 : (bat_pct > 100 ? 100 : bat_pct)) / 100.0;
            double fw = 10.4 * frac;
            if (fw > 0.6) {
                cairo_rectangle(cr, 3.0, 6.3, fw, 5.4);
                cairo_fill(cr);
            }
            if (bat_chg) {
                cairo_set_source_rgb(cr, 0.25, 0.92, 0.45);
                cairo_move_to(cr, 9.0, 2.0); cairo_line_to(cr, 6.8, 9.0);
                cairo_line_to(cr, 9.2, 9.0); cairo_line_to(cr, 7.6, 15.8);
                cairo_stroke(cr);
            }
            break;
        }
        case HG_IC_USER:
            cairo_arc(cr, 9.0, 6.2, 3.4, 0, 2.0 * M_PI); cairo_stroke(cr);
            cairo_arc(cr, 9.0, 16.5, 6.2, 1.12 * M_PI, 1.88 * M_PI); cairo_stroke(cr);
            break;
        case HG_IC_EYE:
            cairo_move_to(cr, 2.0, 9.0);
            cairo_curve_to(cr, 5.0, 4.0, 13.0, 4.0, 16.0, 9.0);
            cairo_curve_to(cr, 13.0, 14.0, 5.0, 14.0, 2.0, 9.0);
            cairo_stroke(cr);
            cairo_arc(cr, 9.0, 9.0, 2.2, 0, 2.0 * M_PI); cairo_fill(cr);
            break;
        case HG_IC_ARROW:
            cairo_move_to(cr, 3.5, 9.0); cairo_line_to(cr, 14.2, 9.0);
            cairo_move_to(cr, 9.8, 4.6); cairo_line_to(cr, 14.4, 9.0); cairo_line_to(cr, 9.8, 13.4);
            cairo_stroke(cr);
            break;
        case HG_IC_BACK:
            cairo_move_to(cr, 14.5, 9.0); cairo_line_to(cr, 3.8, 9.0);
            cairo_move_to(cr, 8.2, 4.6);  cairo_line_to(cr, 3.6, 9.0); cairo_line_to(cr, 8.2, 13.4);
            cairo_stroke(cr);
            break;
        case HG_IC_SESSION:
            cairo_rectangle(cr, 2.5, 3.0, 13.0, 9.2); cairo_stroke(cr);
            cairo_move_to(cr, 6.0, 15.0); cairo_line_to(cr, 12.0, 15.0);
            cairo_move_to(cr, 9.0, 12.2); cairo_line_to(cr, 9.0, 15.0);
            cairo_stroke(cr);
            break;
        case HG_IC_CHEV_UP:
            cairo_move_to(cr, 4.2, 11.4); cairo_line_to(cr, 9.0, 6.6); cairo_line_to(cr, 13.8, 11.4);
            cairo_stroke(cr);
            break;
    }
    cairo_restore(cr);
}

static gboolean on_hg_ic_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    GreeterApp *app = (GreeterApp *)data;
    HgIconKind k = (HgIconKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "hg-ic"));
    if (k == HG_IC_WIFI && app) {
        k = (app->net_type == HG_NET_WIFI) ? HG_IC_WIFI
          : (app->net_type == HG_NET_ETH ? HG_IC_ETH : HG_IC_OFFLINE);
    }
    GtkStyleContext *sc = gtk_widget_get_style_context(w);
    GdkRGBA fg;
    gtk_style_context_get_color(sc, gtk_style_context_get_state(sc), &fg);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, fg.alpha);

    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    double sz = fmin(aw, ah);
    hg_draw_icon_path(cr, k, (aw - sz) * 0.5, (ah - sz) * 0.5, sz,
                      app ? app->bat_pct : 100, app ? app->bat_charging : false);
    return FALSE;
}

GtkWidget *hg_make_icon_widget(HgIconKind kind, int px, GreeterApp *app) {
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, px, px);
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(da), "hg-ic", GINT_TO_POINTER(kind));
    g_signal_connect(da, "draw", G_CALLBACK(on_hg_ic_draw), app);
    return da;
}

static bool read_line_trim(const char *path, char *out, size_t n) {
    FILE *f = fopen(path, "r");
    if (!f) return false;
    bool ok = (fgets(out, (int)n, f) != NULL);
    fclose(f);
    if (ok) out[strcspn(out, "\r\n")] = '\0';
    return ok;
}

void hg_poll_system_status(GreeterApp *app) {
    app->net_type = HG_NET_OFFLINE;
    snprintf(app->net_iface, sizeof(app->net_iface), "Disconnected");
    DIR *nd = opendir("/sys/class/net");
    if (nd) {
        struct dirent *de;
        while ((de = readdir(nd)) != NULL) {
            if (de->d_name[0] == '.' || strcmp(de->d_name, "lo") == 0) continue;
            if (strncmp(de->d_name, "docker", 6) == 0 || strncmp(de->d_name, "veth", 4) == 0 ||
                strncmp(de->d_name, "virbr", 5) == 0 || strncmp(de->d_name, "br-", 3) == 0) continue;
            char p[256], st[32] = "";
            snprintf(p, sizeof(p), "/sys/class/net/%s/operstate", de->d_name);
            if (!read_line_trim(p, st, sizeof(st)) || strcmp(st, "up") != 0) continue;

            char wp[256];
            snprintf(wp, sizeof(wp), "/sys/class/net/%s/wireless", de->d_name);
            if (access(wp, F_OK) == 0 || de->d_name[0] == 'w') {
                app->net_type = HG_NET_WIFI;
                snprintf(app->net_iface, sizeof(app->net_iface), "Wi-Fi (%s)", de->d_name);
                break;
            } else {
                app->net_type = HG_NET_ETH;
                snprintf(app->net_iface, sizeof(app->net_iface), "Ethernet (%s)", de->d_name);
            }
        }
        closedir(nd);
    }

    app->has_battery = false;
    app->bat_pct = 100;
    app->bat_charging = false;
    DIR *bd = opendir("/sys/class/power_supply");
    if (bd) {
        struct dirent *de;
        while ((de = readdir(bd)) != NULL) {
            if (strncmp(de->d_name, "BAT", 3) != 0) continue;
            char pc[256], ps[256], buf[64] = "";
            snprintf(pc, sizeof(pc), "/sys/class/power_supply/%s/capacity", de->d_name);
            snprintf(ps, sizeof(ps), "/sys/class/power_supply/%s/status",   de->d_name);
            if (read_line_trim(pc, buf, sizeof(buf))) {
                app->has_battery = true;
                app->bat_pct = atoi(buf);
                if (read_line_trim(ps, buf, sizeof(buf))) {
                    app->bat_charging = (strcasecmp(buf, "Charging") == 0 || strcasecmp(buf, "Full") == 0);
                }
                break;
            }
        }
        closedir(bd);
    }
}
