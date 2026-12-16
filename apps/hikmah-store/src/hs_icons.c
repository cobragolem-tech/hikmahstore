#include "hikmah-store.h"

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r,  0.0,        M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r,  M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r,     y + r,     r,  M_PI,       M_PI * 1.5);
    cairo_close_path(cr);
}

static gboolean on_st_icon_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    StoreIconKind k = (StoreIconKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "st-ic"));
    GtkStyleContext *sc = gtk_widget_get_style_context(w);
    GdkRGBA fg;
    gtk_style_context_get_color(sc, gtk_style_context_get_state(sc), &fg);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, fg.alpha);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    double s = fmin(aw, ah) / 16.0;
    cairo_translate(cr, (aw - 16.0 * s) * 0.5, (ah - 16.0 * s) * 0.5);
    cairo_scale(cr, s, s);
    cairo_set_line_width(cr, 1.5);

    switch (k) {
        case ST_IC_STORE:
            rrect(cr, 2.5, 5.2, 11.0, 8.8, 2.0); cairo_stroke(cr);
            cairo_arc(cr, 8.0, 5.2, 2.8, M_PI, 2.0 * M_PI); cairo_stroke(cr);
            break;
        case ST_IC_ALL:
            rrect(cr, 2.2, 2.2, 4.8, 4.8, 1.1); rrect(cr, 9.0, 2.2, 4.8, 4.8, 1.1);
            rrect(cr, 2.2, 9.0, 4.8, 4.8, 1.1); rrect(cr, 9.0, 9.0, 4.8, 4.8, 1.1);
            cairo_stroke(cr);
            break;
        case ST_IC_SYSTEM:
            cairo_arc(cr, 8.0, 8.0, 2.6, 0, 2.0 * M_PI); cairo_stroke(cr);
            cairo_arc(cr, 8.0, 8.0, 5.6, 0, 2.0 * M_PI); cairo_stroke(cr);
            break;
        case ST_IC_UTILS:
            cairo_move_to(cr, 3.2, 12.8); cairo_line_to(cr, 11.8, 4.2);
            cairo_move_to(cr, 9.2, 2.6);  cairo_line_to(cr, 13.4, 6.8);
            cairo_stroke(cr);
            break;
        case ST_IC_MEDIA:
            rrect(cr, 2.2, 3.0, 11.6, 10.0, 2.0); cairo_stroke(cr);
            cairo_move_to(cr, 6.5, 5.8); cairo_line_to(cr, 11.0, 8.0); cairo_line_to(cr, 6.5, 10.2);
            cairo_close_path(cr); cairo_fill(cr);
            break;
        case ST_IC_INSTALLED:
        case ST_IC_CHECK:
            cairo_move_to(cr, 3.0, 8.4); cairo_line_to(cr, 6.5, 11.8); cairo_line_to(cr, 13.2, 4.4);
            cairo_stroke(cr);
            break;
        case ST_IC_UPDATES:
        case ST_IC_DOWNLOAD:
            cairo_move_to(cr, 8.0, 2.5); cairo_line_to(cr, 8.0, 10.8);
            cairo_move_to(cr, 4.8, 7.6); cairo_line_to(cr, 8.0, 11.0); cairo_line_to(cr, 11.2, 7.6);
            cairo_move_to(cr, 3.0, 13.5); cairo_line_to(cr, 13.0, 13.5);
            cairo_stroke(cr);
            break;
        case ST_IC_REFRESH:
            cairo_arc(cr, 8.0, 8.0, 5.2, 0.25 * M_PI, 1.80 * M_PI); cairo_stroke(cr);
            cairo_move_to(cr, 11.2, 2.4); cairo_line_to(cr, 13.2, 5.2); cairo_line_to(cr, 9.8, 5.6);
            cairo_stroke(cr);
            break;
        case ST_IC_SHIELD:
            cairo_move_to(cr, 8.0, 1.8); cairo_line_to(cr, 13.2, 4.0);
            cairo_line_to(cr, 12.6, 9.6); cairo_line_to(cr, 8.0, 14.0);
            cairo_line_to(cr, 3.4, 9.6); cairo_line_to(cr, 2.8, 4.0);
            cairo_close_path(cr); cairo_stroke(cr);
            break;
        case ST_IC_TRASH:
            cairo_move_to(cr, 2.5, 4.2); cairo_line_to(cr, 13.5, 4.2);
            cairo_move_to(cr, 6.0, 2.2); cairo_line_to(cr, 10.0, 2.2);
            cairo_move_to(cr, 4.0, 4.2); cairo_line_to(cr, 4.8, 13.5);
            cairo_line_to(cr, 11.2, 13.5); cairo_line_to(cr, 12.0, 4.2);
            cairo_stroke(cr);
            break;
    }
    return FALSE;
}

GtkWidget *hstore_make_icon(StoreIconKind kind, int px) {
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, px, px);
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(da), "st-ic", GINT_TO_POINTER(kind));
    g_signal_connect(da, "draw", G_CALLBACK(on_st_icon_draw), NULL);
    return da;
}

GtkWidget *hstore_make_icon_btn(StoreIconKind kind, const char *text, int px) {
    GtkWidget *btn = gtk_button_new();
    gtk_widget_set_can_focus(btn, FALSE);
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, text ? 7 : 0);
    gtk_widget_set_halign(hb, text ? GTK_ALIGN_START : GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(hb), hstore_make_icon(kind, px), FALSE, FALSE, 0);
    if (text) {
        GtkWidget *lb = gtk_label_new(text);
        gtk_box_pack_start(GTK_BOX(hb), lb, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(btn), hb);
    return btn;
}

static bool read_desktop_icon_name(const char *pkg_id, char *out, size_t n) {
    char dpath[256];
    snprintf(dpath, sizeof(dpath), "/usr/share/applications/%s.desktop", pkg_id);
    FILE *f = fopen(dpath, "r");
    if (!f) return false;
    char ln[256];
    bool ok = false;
    while (fgets(ln, sizeof(ln), f)) {
        if (strncmp(ln, "Icon=", 5) == 0) {
            ln[strcspn(ln, "\r\n")] = '\0';
            if (ln[5]) { snprintf(out, n, "%s", ln + 5); ok = true; break; }
        }
    }
    fclose(f);
    return ok;
}

static GtkWidget *try_load_svg_file(const char *path) {
    if (!path || !path[0] || access(path, R_OK) != 0) return NULL;
    GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, 42, 42, TRUE, NULL);
    if (!pb) return NULL;
    GtkWidget *img = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);
    return img;
}

static GtkWidget *try_load_theme_icon(GtkIconTheme *th, const char *name) {
    if (!th || !name || !name[0]) return NULL;
    if (name[0] == '/') return try_load_svg_file(name);
    if (!gtk_icon_theme_has_icon(th, name)) return NULL;
    GdkPixbuf *pb = gtk_icon_theme_load_icon(th, name, 42, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
    if (!pb) return NULL;
    GtkWidget *img = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);
    return img;
}

GtkWidget *hstore_make_app_badge_icon(const StoreApp *app, const char *pkg_id, const char *category) {
    GtkIconTheme *th = gtk_icon_theme_get_default();
    GtkWidget *w = NULL;

    if (pkg_id && pkg_id[0]) {
        /* 1. Direct system SVG/PNG paths */
        char p[768];
        snprintf(p, sizeof(p), "/usr/share/icons/hicolor/scalable/apps/%s.svg", pkg_id);
        if ((w = try_load_svg_file(p))) return w;
        snprintf(p, sizeof(p), "/usr/share/pixmaps/%s.svg", pkg_id);
        if ((w = try_load_svg_file(p))) return w;
        snprintf(p, sizeof(p), "/usr/share/pixmaps/%s.png", pkg_id);
        if ((w = try_load_svg_file(p))) return w;

        /* 2. Theme icon by pkg_id */
        if ((w = try_load_theme_icon(th, pkg_id))) return w;

        /* 3. Icon= from installed .desktop (fixes Calculator, Notes, Settings, etc.) */
        char desk_ic[160] = "";
        if (read_desktop_icon_name(pkg_id, desk_ic, sizeof(desk_ic))) {
            if ((w = try_load_theme_icon(th, desk_ic))) return w;
        }

        /* 4. Cached GitHub SVG or local ~/hikmahstore source SVG (works for UNINSTALLED apps!) */
        if (app) {
            snprintf(p, sizeof(p), "%s/icons/%s.svg", app->cache_dir, pkg_id);
            if ((w = try_load_svg_file(p))) return w;
            snprintf(p, sizeof(p), "%s/apps/%s/src/%s.svg", app->local_store, pkg_id, pkg_id);
            if ((w = try_load_svg_file(p))) return w;
        }
    }

    /* 5. Fallback crisp Cairo vector category icon */
    StoreIconKind k = ST_IC_UTILS;
    if (category && strcasestr(category, "system")) k = ST_IC_SYSTEM;
    else if (category && (strcasestr(category, "media") || strcasestr(category, "graphic"))) k = ST_IC_MEDIA;
    return hstore_make_icon(k, 32);
}
