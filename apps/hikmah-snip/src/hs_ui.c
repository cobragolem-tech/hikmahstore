#include "hikmah-snip.h"

static void ui_apply_css(SnipApp *app);
static void ui_show_overlay(SnipApp *app);
static void ui_show_toast(SnipApp *app);
static void start_delay_countdown(SnipApp *app, int secs);

static inline double dmin(double a, double b) { return a < b ? a : b; }
static inline double dmax(double a, double b) { return a > b ? a : b; }

static void rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    if (r > w * 0.5) r = w * 0.5;
    if (r > h * 0.5) r = h * 0.5;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r,  0.0,        M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r,  M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r,     y + r,     r,  M_PI,       M_PI * 1.5);
    cairo_close_path(cr);
}


/* ==================== FLUENT-STYLE CAIRO VECTOR ICONS (18x18) ==================== */
typedef enum {
    HS_IC_RECT  = 0,
    HS_IC_FREE  = 1,
    HS_IC_WIN   = 2,
    HS_IC_FULL  = 3,
    HS_IC_TIME  = 4,
    HS_IC_SAVE  = 5,
    HS_IC_CLOSE = 6
} HsIconKind;

static gboolean on_rgba_bg_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)w; (void)data;
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.0);
    cairo_paint(cr);
    cairo_restore(cr);
    return FALSE;
}

static void hs_set_rgba_visual(GtkWidget *win) {
    GdkScreen *scr = gtk_widget_get_screen(win);
    if (!scr) return;
    GdkVisual *vis = gdk_screen_get_rgba_visual(scr);
    if (vis) {
        gtk_widget_set_visual(win, vis);
        gtk_widget_set_app_paintable(win, TRUE);
        g_signal_connect(win, "draw", G_CALLBACK(on_rgba_bg_draw), NULL);
    }
}

static gboolean on_hs_icon_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    HsIconKind k = (HsIconKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "hs-ic"));
    GtkStyleContext *sc = gtk_widget_get_style_context(w);
    GdkRGBA fg;
    gtk_style_context_get_color(sc, gtk_style_context_get_state(sc), &fg);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, fg.alpha);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    cairo_translate(cr, (aw - 18.0) * 0.5, (ah - 18.0) * 0.5);

    if (k == HS_IC_RECT) {
        cairo_set_line_width(cr, 1.45);
        double dash[2] = { 2.4, 2.2 };
        cairo_set_dash(cr, dash, 2, 0.0);
        cairo_move_to(cr, 5.5, 2.5);  cairo_line_to(cr, 12.5, 2.5);
        cairo_move_to(cr, 15.5, 5.5); cairo_line_to(cr, 15.5, 9.8);
        cairo_move_to(cr, 2.5, 5.5);  cairo_line_to(cr, 2.5, 12.5);
        cairo_move_to(cr, 5.5, 15.5); cairo_line_to(cr, 9.8, 15.5);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0.0);

        cairo_set_line_width(cr, 1.8);
        cairo_move_to(cr, 2.5, 5.5);  cairo_line_to(cr, 2.5, 2.5);  cairo_line_to(cr, 5.5, 2.5);
        cairo_move_to(cr, 12.5, 2.5); cairo_line_to(cr, 15.5, 2.5); cairo_line_to(cr, 15.5, 5.5);
        cairo_move_to(cr, 2.5, 12.5); cairo_line_to(cr, 2.5, 15.5); cairo_line_to(cr, 5.5, 15.5);
        cairo_move_to(cr, 14.0, 11.2); cairo_line_to(cr, 14.0, 16.8);
        cairo_move_to(cr, 11.2, 14.0); cairo_line_to(cr, 16.8, 14.0);
        cairo_stroke(cr);
    } else if (k == HS_IC_FREE) {
        cairo_set_line_width(cr, 1.65);
        double dash[2] = { 3.0, 2.3 };
        cairo_set_dash(cr, dash, 2, 0.0);
        cairo_move_to(cr, 4.2, 6.2);
        cairo_curve_to(cr, 3.0, 2.5, 9.5, 1.5, 12.8, 3.6);
        cairo_curve_to(cr, 16.5, 5.8, 15.8, 10.6, 12.2, 12.2);
        cairo_curve_to(cr, 9.2, 13.5, 7.6, 16.0, 4.2, 14.6);
        cairo_curve_to(cr, 1.4, 13.4, 1.8, 9.0, 4.2, 6.2);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0.0);

        cairo_set_line_width(cr, 1.75);
        cairo_move_to(cr, 14.2, 11.5); cairo_line_to(cr, 14.2, 16.5);
        cairo_move_to(cr, 11.7, 14.0); cairo_line_to(cr, 16.7, 14.0);
        cairo_stroke(cr);
    } else if (k == HS_IC_WIN) {
        cairo_set_line_width(cr, 1.6);
        rounded_rect(cr, 2.0, 3.0, 14.0, 12.0, 2.5);
        cairo_stroke(cr);
        cairo_set_line_width(cr, 1.35);
        cairo_move_to(cr, 2.4, 6.8); cairo_line_to(cr, 15.6, 6.8);
        cairo_stroke(cr);
        cairo_arc(cr, 4.6, 4.9, 0.85, 0, 2.0 * M_PI); cairo_fill(cr);
        cairo_arc(cr, 7.2, 4.9, 0.85, 0, 2.0 * M_PI); cairo_fill(cr);
        cairo_arc(cr, 13.2, 4.9, 0.85, 0, 2.0 * M_PI); cairo_fill(cr);
    } else if (k == HS_IC_FULL) {
        cairo_set_line_width(cr, 1.8);
        cairo_move_to(cr, 2.0, 6.2);  cairo_line_to(cr, 2.0, 2.2);  cairo_line_to(cr, 6.0, 2.2);
        cairo_move_to(cr, 12.0, 2.2); cairo_line_to(cr, 16.0, 2.2); cairo_line_to(cr, 16.0, 6.2);
        cairo_move_to(cr, 2.0, 11.8); cairo_line_to(cr, 2.0, 15.8); cairo_line_to(cr, 6.0, 15.8);
        cairo_move_to(cr, 12.0, 15.8); cairo_line_to(cr, 16.0, 15.8); cairo_line_to(cr, 16.0, 11.8);
        cairo_stroke(cr);
        cairo_set_line_width(cr, 1.25);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, fg.alpha * 0.55);
        rounded_rect(cr, 5.2, 5.4, 7.6, 7.2, 1.2);
        cairo_stroke(cr);
    } else if (k == HS_IC_TIME) {
        cairo_set_line_width(cr, 1.6);
        cairo_arc(cr, 9.0, 10.2, 5.7, 0, 2.0 * M_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, 7.0, 2.2);  cairo_line_to(cr, 11.0, 2.2);
        cairo_move_to(cr, 9.0, 2.2);  cairo_line_to(cr, 9.0, 4.4);
        cairo_move_to(cr, 13.4, 5.0); cairo_line_to(cr, 14.8, 3.8);
        cairo_move_to(cr, 9.0, 10.2); cairo_line_to(cr, 9.0, 7.0);
        cairo_move_to(cr, 9.0, 10.2); cairo_line_to(cr, 11.4, 11.2);
        cairo_stroke(cr);
    } else if (k == HS_IC_SAVE) {
        cairo_set_line_width(cr, 1.55);
        cairo_move_to(cr, 3.0, 2.5);
        cairo_line_to(cr, 12.5, 2.5);
        cairo_line_to(cr, 15.5, 5.5);
        cairo_line_to(cr, 15.5, 14.5);
        cairo_arc(cr, 14.5, 14.5, 1.0, 0, M_PI * 0.5);
        cairo_line_to(cr, 3.5, 15.5);
        cairo_arc(cr, 3.5, 14.5, 1.0, M_PI * 0.5, M_PI);
        cairo_line_to(cr, 2.5, 3.5);
        cairo_arc(cr, 3.5, 3.5, 1.0, M_PI, M_PI * 1.5);
        cairo_stroke(cr);
        cairo_set_line_width(cr, 1.3);
        cairo_rectangle(cr, 5.5, 2.6, 5.6, 3.6);
        cairo_rectangle(cr, 5.2, 10.2, 7.6, 5.2);
        cairo_stroke(cr);
    } else if (k == HS_IC_CLOSE) {
        cairo_set_line_width(cr, 2.0);
        cairo_move_to(cr, 4.5, 4.5);  cairo_line_to(cr, 13.5, 13.5);
        cairo_move_to(cr, 13.5, 4.5); cairo_line_to(cr, 4.5, 13.5);
        cairo_stroke(cr);
    }
    return FALSE;
}

static GtkWidget *make_icon_btn(HsIconKind kind, const char *text, GtkWidget **out_lbl) {
    GtkWidget *btn = gtk_button_new();
    gtk_widget_set_can_focus(btn, FALSE);
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, text ? 7 : 0);
    gtk_widget_set_halign(hb, GTK_ALIGN_CENTER);
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, 18, 18);
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(da), "hs-ic", GINT_TO_POINTER(kind));
    g_signal_connect(da, "draw", G_CALLBACK(on_hs_icon_draw), NULL);
    gtk_box_pack_start(GTK_BOX(hb), da, FALSE, FALSE, 0);
    if (text) {
        GtkWidget *lb = gtk_label_new(text);
        gtk_box_pack_start(GTK_BOX(hb), lb, FALSE, FALSE, 0);
        if (out_lbl) *out_lbl = lb;
    }
    gtk_container_add(GTK_CONTAINER(btn), hb);
    return btn;
}

static void hs_ungrab_overlay(SnipApp *app) {
    if (app->grab_tid > 0) {
        g_source_remove(app->grab_tid);
        app->grab_tid = 0;
    }
    GdkDisplay *gdpy = gdk_display_get_default();
    GdkSeat *seat = gdpy ? gdk_display_get_default_seat(gdpy) : NULL;
    if (seat) gdk_seat_ungrab(seat);
}

static void hs_raise_overlay_x11(GtkWidget *win) {
    if (!win) return;
    GdkWindow *gw = gtk_widget_get_window(win);
    if (!gw) return;
    gdk_window_raise(gw);
    GdkDisplay *gdpy = gdk_window_get_display(gw);
    if (gdpy && GDK_IS_X11_DISPLAY(gdpy)) {
        Display *xdpy = gdk_x11_display_get_xdisplay(gdpy);
        Window xid = gdk_x11_window_get_xid(gw);
        if (xdpy && xid) {
            XRaiseWindow(xdpy, xid);
            XFlush(xdpy);
        }
    }
}

static gboolean on_grab_kbd_retry(gpointer data) {
    SnipApp *app = (SnipApp *)data;
    if (!app->ov_win) { app->grab_tid = 0; return G_SOURCE_REMOVE; }
    hs_raise_overlay_x11(app->ov_win);
    GdkWindow *gw = gtk_widget_get_window(app->ov_win);
    GdkDisplay *gdpy = gw ? gdk_window_get_display(gw) : NULL;
    GdkSeat *seat = gdpy ? gdk_display_get_default_seat(gdpy) : NULL;
    if (seat && gw) {
        GdkGrabStatus st = gdk_seat_grab(seat, gw, GDK_SEAT_CAPABILITY_KEYBOARD,
                                         TRUE, NULL, NULL, NULL, NULL);
        if (st == GDK_GRAB_SUCCESS) {
            app->grab_tid = 0;
            return G_SOURCE_REMOVE;
        }
    }
    app->grab_tries++;
    if (app->grab_tries >= 15) {
        app->grab_tid = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

/* ==================== CSS (DARK/LIGHT + ACCENT SYNC) ==================== */
static void ui_apply_css(SnipApp *app) {
    bool dk = app->sys_dark;
    const char *card    = dk ? "#181c24" : "#ffffff";
    const char *card_hv = dk ? "#252b38" : "#eaeef5";
    const char *thumbbg = dk ? "#0d1016" : "#f1f4f9";
    const char *fg      = dk ? "#f3f4f6" : "#15171c";
    const char *sub     = dk ? "#9aa3b2" : "#5e6472";
    const char *bdr     = dk ? "#2e3545" : "#d0d7e4";
    const char *accent  = app->accent_hex[0] ? app->accent_hex : HS_DEFAULT_ACCENT;

    double lum = 0.299 * app->acc_r + 0.587 * app->acc_g + 0.114 * app->acc_b;
    app->accent_is_light = (lum > 0.58);
    const char *acc_fg = app->accent_is_light ? "#0b111c" : "#ffffff";

    gchar *css = g_strdup_printf(
        ".hs-pill-bar { background-color: rgba(20,23,31,0.95); border: 1px solid rgba(255,255,255,0.16); border-radius: 999px; padding: 5px 8px; }\n"
        ".hs-pill-sep { background-color: rgba(255,255,255,0.16); min-width: 1px; margin: 5px 3px; }\n"
        "button.hs-mode-btn { background-color: transparent; background-image: none; color: #e5e7eb; border: none; border-radius: 999px; padding: 5px 12px; font-size: 12.5px; font-weight: 600; min-height: 28px; }\n"
        "button.hs-mode-btn:hover { background-color: rgba(255,255,255,0.12); color: #ffffff; }\n"
        "button.hs-mode-active { background-color: %s; color: %s; }\n"
        "button.hs-mode-active:hover { background-color: %s; color: %s; }\n"
        "button.hs-close-btn { background-color: rgba(229,57,53,0.20); background-image: none; color: #ff6b72; border: none; border-radius: 999px; min-width: 30px; min-height: 30px; padding: 0; }\n"
        "button.hs-close-btn:hover { background-color: #e53935; color: #ffffff; }\n"
        "#hs-cd-win { background-color: transparent; }\n"
        ".hs-cd-card { background-color: rgba(20,23,31,0.95); border: 2px solid %s; border-radius: 18px; }\n"
        ".hs-cd-lbl { color: #ffffff; font-size: 36px; font-weight: 800; padding: 14px 26px; }\n"
        "#hs-toast { background-color: transparent; }\n"
        ".hs-toast-card { background-color: %s; color: %s; border: 1.5px solid %s; border-radius: 14px; padding: 14px 14px 12px 14px; margin: 6px; box-shadow: 0 8px 22px rgba(0,0,0,0.48); }\n"
        ".hs-t-title { font-size: 13.5px; font-weight: 700; color: %s; }\n"
        ".hs-t-sub { font-size: 11.5px; color: %s; }\n"
        ".hs-t-badge { background-color: rgba(128,128,128,0.18); color: %s; border-radius: 6px; padding: 2px 8px; font-size: 11px; font-weight: 700; }\n"
        ".hs-thumb-frame { background-color: %s; border: 1px solid %s; border-radius: 10px; padding: 6px; }\n"
        "button.hs-act-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 9px; padding: 5px 11px; font-size: 12px; font-weight: 600; min-height: 30px; min-width: 0; }\n"
        "button.hs-act-btn:hover { background-color: %s; color: %s; border-color: %s; }\n"
        "button.hs-act-primary { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 9px; padding: 5px 14px; font-size: 12px; font-weight: 700; min-height: 30px; min-width: 0; }\n"
        "button.hs-act-primary:hover { opacity: 0.90; }\n"
        "button.hs-t-x { background-color: rgba(128,128,128,0.12); background-image: none; color: %s; border: none; border-radius: 999px; min-width: 26px; min-height: 26px; padding: 0; font-size: 12px; font-weight: 700; }\n"
        "button.hs-t-x:hover { background-color: rgba(229,57,53,0.24); color: #ff5c63; }\n"
        "progressbar.hs-prog { margin-top: 2px; }\n"
        "progressbar.hs-prog trough { background-color: rgba(128,128,128,0.20); min-height: 4px; border-radius: 99px; border: none; }\n"
        "progressbar.hs-prog progress { background-color: %s; min-height: 4px; border-radius: 99px; border: none; }\n"
        "popover.hs-delay-pop { background-color: rgba(20,23,31,0.97); border: 1px solid rgba(255,255,255,0.18); border-radius: 12px; padding: 6px; }\n"
        "button.hs-pop-item { background-color: transparent; background-image: none; color: #e5e7eb; border: none; border-radius: 8px; padding: 7px 14px; font-size: 12.5px; font-weight: 600; min-width: 138px; }\n"
        "button.hs-pop-item:hover { background-color: rgba(255,255,255,0.12); color: #ffffff; }\n"
        "button.hs-pop-active { background-color: %s; color: %s; }\n"
        "button.hs-pop-active:hover { background-color: %s; color: %s; }\n"
        ".hs-cd-sub { color: #9aa1b0; font-size: 11.5px; font-weight: 600; padding-bottom: 10px; }\n"
        "button:focus { outline: none; }\n",
        accent, acc_fg, accent, acc_fg,
        accent,
        card, fg, bdr,
        fg, sub, sub,
        thumbbg, bdr,
        card_hv, fg, bdr, accent, acc_fg, accent,
        accent, acc_fg, accent,
        sub,
        accent,
        accent, acc_fg, accent, acc_fg
    );

    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 15);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
}

/* ==================== CAPTURE EXTRACTION ==================== */
static void finish_with_pixbuf(SnipApp *app, GdkPixbuf *pb) {
    if (!pb) { gtk_main_quit(); return; }
    if (app->result_pb) g_object_unref(app->result_pb);
    app->result_pb = pb;
    app->is_saved = false;
    app->saved_path[0] = '\0';

    hs_ungrab_overlay(app);
    if (app->ov_win) {
        gtk_widget_hide(app->ov_win);
        gtk_widget_destroy(app->ov_win);
        app->ov_win = NULL;
        app->delay_pop = NULL;
    }

    hs_copy_png_to_clipboard(app, app->result_pb);
    if (app->auto_save) {
        hs_save_to_screenshots(app, NULL, 0);
    }
    ui_show_toast(app);
}

static GdkPixbuf *crop_rect_pixbuf(SnipApp *app, int x, int y, int w, int h) {
    if (!app->screen_pb) return NULL;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > app->scr_w) w = app->scr_w - x;
    if (y + h > app->scr_h) h = app->scr_h - y;
    if (w < 2 || h < 2) return NULL;
    GdkPixbuf *sub = gdk_pixbuf_new_subpixbuf(app->screen_pb, x, y, w, h);
    if (!sub) return NULL;
    GdkPixbuf *cp = gdk_pixbuf_copy(sub);
    g_object_unref(sub);
    return cp;
}

static GdkPixbuf *crop_freeform_pixbuf(SnipApp *app) {
    if (!app->screen_pb || app->free_cnt < 3) return NULL;
    double x0 = app->free_x[0], x1 = app->free_x[0];
    double y0 = app->free_y[0], y1 = app->free_y[0];
    for (int i = 1; i < app->free_cnt; i++) {
        if (app->free_x[i] < x0) x0 = app->free_x[i];
        if (app->free_x[i] > x1) x1 = app->free_x[i];
        if (app->free_y[i] < y0) y0 = app->free_y[i];
        if (app->free_y[i] > y1) y1 = app->free_y[i];
    }
    int ix = (int)floor(dmax(0.0, x0));
    int iy = (int)floor(dmax(0.0, y0));
    int iw = (int)ceil(dmin((double)app->scr_w, x1)) - ix;
    int ih = (int)ceil(dmin((double)app->scr_h, y1)) - iy;
    if (iw < 4 || ih < 4) return NULL;

    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, iw, ih);
    cairo_t *cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    cairo_new_path(cr);
    cairo_move_to(cr, app->free_x[0] - ix, app->free_y[0] - iy);
    for (int i = 1; i < app->free_cnt; i++) {
        cairo_line_to(cr, app->free_x[i] - ix, app->free_y[i] - iy);
    }
    cairo_close_path(cr);
    cairo_clip(cr);

    gdk_cairo_set_source_pixbuf(cr, app->screen_pb, -ix, -iy);
    cairo_paint(cr);
    cairo_destroy(cr);

    GdkPixbuf *out = gdk_pixbuf_get_from_surface(surf, 0, 0, iw, ih);
    cairo_surface_destroy(surf);
    return out;
}

/* ==================== OVERLAY DRAWING (FROZEN SCREEN + 2X MAGNIFIER) ==================== */
static void draw_pill_label(cairo_t *cr, double x, double y, const char *text) {
    cairo_save(cr);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 12.0);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, text, &ext);
    double pw = ext.width + 18.0, ph = 24.0;
    rounded_rect(cr, x, y, pw, ph, 12.0);
    cairo_set_source_rgba(cr, 0.08, 0.09, 0.13, 0.90);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.22);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    cairo_set_source_rgb(cr, 0.96, 0.97, 1.0);
    cairo_move_to(cr, x + 9.0, y + 16.0);
    cairo_show_text(cr, text);
    cairo_restore(cr);
}

static void draw_magnifier_loupe(cairo_t *cr, const SnipApp *app, double px, double py) {
    if (!app->screen_pb) return;
    double lsz = 116.0;
    double off = 24.0;
    double lx = px + off;
    double ly = py + off;
    if (lx + lsz + 12.0 > app->scr_w) lx = px - off - lsz;
    if (ly + lsz + 32.0 > app->scr_h) ly = py - off - lsz - 24.0;
    if (lx < 8.0) lx = 8.0;
    if (ly < 68.0) ly = 68.0;

    double zoom = 2.0;
    cairo_save(cr);
    rounded_rect(cr, lx, ly, lsz, lsz, 12.0);
    cairo_clip(cr);

    cairo_translate(cr, lx + lsz * 0.5, ly + lsz * 0.5);
    cairo_scale(cr, zoom, zoom);
    cairo_translate(cr, -px, -py);
    gdk_cairo_set_source_pixbuf(cr, app->screen_pb, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);

    cairo_save(cr);
    cairo_set_source_rgba(cr, app->acc_r, app->acc_g, app->acc_b, 0.95);
    cairo_set_line_width(cr, 1.4);
    cairo_move_to(cr, lx + lsz * 0.5, ly + 8.0);
    cairo_line_to(cr, lx + lsz * 0.5, ly + lsz - 8.0);
    cairo_move_to(cr, lx + 8.0,       ly + lsz * 0.5);
    cairo_line_to(cr, lx + lsz - 8.0, ly + lsz * 0.5);
    cairo_stroke(cr);

    rounded_rect(cr, lx, ly, lsz, lsz, 12.0);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.85);
    cairo_set_line_width(cr, 2.0);
    cairo_stroke(cr);
    cairo_restore(cr);

    int ix = (int)px, iy = (int)py;
    if (ix < 0) ix = 0;
    if (ix >= app->scr_w) ix = app->scr_w - 1;
    if (iy < 0) iy = 0;
    if (iy >= app->scr_h) iy = app->scr_h - 1;
    int nch = gdk_pixbuf_get_n_channels(app->screen_pb);
    int rs  = gdk_pixbuf_get_rowstride(app->screen_pb);
    guchar *p = gdk_pixbuf_get_pixels(app->screen_pb) + iy * rs + ix * nch;
    char info[48];
    snprintf(info, sizeof(info), "%d,%d  #%02X%02X%02X", ix, iy, p[0], p[1], p[2]);
    draw_pill_label(cr, lx, ly + lsz + 6.0, info);
}

static gboolean on_ov_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)w;
    SnipApp *app = (SnipApp *)data;
    if (!app->screen_pb) return FALSE;

    gdk_cairo_set_source_pixbuf(cr, app->screen_pb, 0, 0);
    cairo_paint(cr);
    cairo_set_source_rgba(cr, 0.03, 0.04, 0.06, 0.48);
    cairo_rectangle(cr, 0, 0, app->scr_w, app->scr_h);
    cairo_fill(cr);

    if (app->mode == SNIP_RECT) {
        if (app->dragging) {
            double rx = dmin(app->sx, app->cx), ry = dmin(app->sy, app->cy);
            double rw = fabs(app->cx - app->sx), rh = fabs(app->cy - app->sy);
            if (rw >= 2.0 && rh >= 2.0) {
                cairo_save(cr);
                cairo_rectangle(cr, rx, ry, rw, rh);
                cairo_clip(cr);
                gdk_cairo_set_source_pixbuf(cr, app->screen_pb, 0, 0);
                cairo_paint(cr);
                cairo_restore(cr);

                cairo_set_source_rgb(cr, app->acc_r, app->acc_g, app->acc_b);
                cairo_set_line_width(cr, 2.0);
                cairo_rectangle(cr, rx + 0.5, ry + 0.5, rw - 1.0, rh - 1.0);
                cairo_stroke(cr);

                double cl = dmin(14.0, dmin(rw * 0.35, rh * 0.35));
                cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
                cairo_set_line_width(cr, 3.0);
                cairo_move_to(cr, rx, ry + cl); cairo_line_to(cr, rx, ry); cairo_line_to(cr, rx + cl, ry);
                cairo_move_to(cr, rx + rw - cl, ry); cairo_line_to(cr, rx + rw, ry); cairo_line_to(cr, rx + rw, ry + cl);
                cairo_move_to(cr, rx, ry + rh - cl); cairo_line_to(cr, rx, ry + rh); cairo_line_to(cr, rx + cl, ry + rh);
                cairo_move_to(cr, rx + rw - cl, ry + rh); cairo_line_to(cr, rx + rw, ry + rh); cairo_line_to(cr, rx + rw, ry + rh - cl);
                cairo_stroke(cr);

                char szb[48];
                snprintf(szb, sizeof(szb), "%d × %d px", (int)rw, (int)rh);
                double by = (ry >= 34.0) ? (ry - 30.0) : (ry + 8.0);
                draw_pill_label(cr, rx, by, szb);
            }
            draw_magnifier_loupe(cr, app, app->cx, app->cy);
        } else if (app->mouse_in) {
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.28);
            cairo_set_line_width(cr, 1.0);
            cairo_move_to(cr, app->mx + 0.5, 0); cairo_line_to(cr, app->mx + 0.5, app->scr_h);
            cairo_move_to(cr, 0, app->my + 0.5); cairo_line_to(cr, app->scr_w, app->my + 0.5);
            cairo_stroke(cr);
            draw_magnifier_loupe(cr, app, app->mx, app->my);
        }
    } else if (app->mode == SNIP_FREE && app->free_cnt >= 2) {
        cairo_save(cr);
        cairo_new_path(cr);
        cairo_move_to(cr, app->free_x[0], app->free_y[0]);
        for (int i = 1; i < app->free_cnt; i++) cairo_line_to(cr, app->free_x[i], app->free_y[i]);
        cairo_close_path(cr);
        cairo_clip(cr);
        gdk_cairo_set_source_pixbuf(cr, app->screen_pb, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);

        cairo_new_path(cr);
        cairo_move_to(cr, app->free_x[0], app->free_y[0]);
        for (int i = 1; i < app->free_cnt; i++) cairo_line_to(cr, app->free_x[i], app->free_y[i]);
        cairo_set_source_rgb(cr, app->acc_r, app->acc_g, app->acc_b);
        cairo_set_line_width(cr, 2.5);
        cairo_stroke(cr);
    } else if (app->mode == SNIP_WIN && app->hover_win >= 0 && app->hover_win < app->win_cnt) {
        const WinRect *wr = &app->wins[app->hover_win];
        cairo_save(cr);
        cairo_rectangle(cr, wr->x, wr->y, wr->w, wr->h);
        cairo_clip(cr);
        gdk_cairo_set_source_pixbuf(cr, app->screen_pb, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);

        cairo_set_source_rgb(cr, app->acc_r, app->acc_g, app->acc_b);
        cairo_set_line_width(cr, 3.0);
        cairo_rectangle(cr, wr->x + 1.5, wr->y + 1.5, wr->w - 3.0, wr->h - 3.0);
        cairo_stroke(cr);

        char wb[200];
        snprintf(wb, sizeof(wb), "%.42s  (%d × %d)", wr->title, wr->w, wr->h);
        draw_pill_label(cr, wr->x + 10.0, dmax(72.0, wr->y + 10.0), wb);
    } else if (app->mode == SNIP_FULL) {
        gdk_cairo_set_source_pixbuf(cr, app->screen_pb, 0, 0);
        cairo_paint(cr);
        cairo_set_source_rgb(cr, app->acc_r, app->acc_g, app->acc_b);
        cairo_set_line_width(cr, 4.0);
        cairo_rectangle(cr, 2.0, 2.0, app->scr_w - 4.0, app->scr_h - 4.0);
        cairo_stroke(cr);
        draw_pill_label(cr, app->scr_w * 0.5 - 150.0, app->scr_h - 56.0, "Click anywhere or press Enter to capture Fullscreen");
    }

    return FALSE;
}

/* ==================== OVERLAY INPUT EVENTS ==================== */
static gboolean on_ov_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    SnipApp *app = (SnipApp *)data;
    if (ev->button == 3) { hs_ungrab_overlay(app); gtk_main_quit(); return TRUE; }
    if (ev->button != 1) return FALSE;

    if (app->mode == SNIP_FULL) {
        finish_with_pixbuf(app, gdk_pixbuf_copy(app->screen_pb));
        return TRUE;
    }
    if (app->mode == SNIP_WIN) {
        int wi = hs_find_window_at(app, ev->x, ev->y);
        if (wi >= 0) {
            const WinRect *wr = &app->wins[wi];
            finish_with_pixbuf(app, crop_rect_pixbuf(app, wr->x, wr->y, wr->w, wr->h));
        } else {
            finish_with_pixbuf(app, gdk_pixbuf_copy(app->screen_pb));
        }
        return TRUE;
    }
    if (app->mode == SNIP_RECT) {
        app->dragging = true;
        app->sx = app->cx = ev->x;
        app->sy = app->cy = ev->y;
        gtk_widget_queue_draw(app->ov_area);
        return TRUE;
    }
    if (app->mode == SNIP_FREE) {
        app->dragging = true;
        app->free_cnt = 1;
        app->free_x[0] = ev->x;
        app->free_y[0] = ev->y;
        gtk_widget_queue_draw(app->ov_area);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_ov_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data) {
    (void)w;
    SnipApp *app = (SnipApp *)data;
    app->mouse_in = true;
    app->mx = ev->x; app->my = ev->y;

    if (app->mode == SNIP_RECT) {
        if (app->dragging) { app->cx = ev->x; app->cy = ev->y; }
        gtk_widget_queue_draw(app->ov_area);
    } else if (app->mode == SNIP_FREE && app->dragging) {
        if (app->free_cnt < HS_MAX_FREE_PTS) {
            double lx = app->free_x[app->free_cnt - 1], ly = app->free_y[app->free_cnt - 1];
            if (hypot(ev->x - lx, ev->y - ly) >= 3.0) {
                app->free_x[app->free_cnt] = ev->x;
                app->free_y[app->free_cnt] = ev->y;
                app->free_cnt++;
                gtk_widget_queue_draw(app->ov_area);
            }
        }
    } else if (app->mode == SNIP_WIN) {
        int wi = hs_find_window_at(app, ev->x, ev->y);
        if (wi != app->hover_win) {
            app->hover_win = wi;
            gtk_widget_queue_draw(app->ov_area);
        }
    }
    return FALSE;
}

static gboolean on_ov_release(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    SnipApp *app = (SnipApp *)data;
    if (ev->button != 1 || !app->dragging) return FALSE;
    app->dragging = false;

    if (app->mode == SNIP_RECT) {
        int rx = (int)dmin(app->sx, ev->x), ry = (int)dmin(app->sy, ev->y);
        int rw = (int)fabs(ev->x - app->sx), rh = (int)fabs(ev->y - app->sy);
        if (rw >= 6 && rh >= 6) {
            finish_with_pixbuf(app, crop_rect_pixbuf(app, rx, ry, rw, rh));
        } else {
            gtk_widget_queue_draw(app->ov_area);
        }
        return TRUE;
    }
    if (app->mode == SNIP_FREE) {
        if (app->free_cnt >= 6) {
            GdkPixbuf *pb = crop_freeform_pixbuf(app);
            if (pb) finish_with_pixbuf(app, pb);
        }
        app->free_cnt = 0;
        if (app->ov_area) gtk_widget_queue_draw(app->ov_area);
        return TRUE;
    }
    return FALSE;
}

static void sync_mode_buttons(SnipApp *app) {
    for (int i = 0; i < 4; i++) {
        if (!app->mode_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(app->mode_btns[i]);
        if (i == (int)app->mode) gtk_style_context_add_class(sc, "hs-mode-active");
        else                     gtk_style_context_remove_class(sc, "hs-mode-active");
        gtk_widget_queue_draw(app->mode_btns[i]);
    }
}

static void set_snip_mode(SnipApp *app, SnipMode m) {
    app->mode = m;
    app->dragging = false;
    app->free_cnt = 0;
    sync_mode_buttons(app);
    if (m == SNIP_FULL) {
        finish_with_pixbuf(app, gdk_pixbuf_copy(app->screen_pb));
        return;
    }
    if (app->ov_area) gtk_widget_queue_draw(app->ov_area);
}

static void on_mode_btn_clicked(GtkButton *b, gpointer data) {
    SnipMode m = (SnipMode)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "snip-mode"));
    set_snip_mode((SnipApp *)data, m);
}

static void sync_delay_opt_styles(SnipApp *app) {
    const int vals[4] = { 0, 3, 5, 10 };
    for (int i = 0; i < 4; i++) {
        if (!app->delay_opt_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(app->delay_opt_btns[i]);
        if (app->delay_sec == vals[i]) gtk_style_context_add_class(sc, "hs-pop-active");
        else                           gtk_style_context_remove_class(sc, "hs-pop-active");
    }
}

static void on_delay_opt_clicked(GtkButton *b, gpointer data) {
    SnipApp *app = (SnipApp *)data;
    int secs = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "delay-sec"));
    app->delay_sec = secs;
    if (app->delay_pop) gtk_popover_popdown(GTK_POPOVER(app->delay_pop));

    if (secs > 0) {
        hs_ungrab_overlay(app);
        if (app->ov_win) {
            gtk_widget_hide(app->ov_win);
            gtk_widget_destroy(app->ov_win);
            app->ov_win = NULL;
            app->delay_pop = NULL;
        }
        start_delay_countdown(app, secs);
    } else {
        if (app->lbl_delay) gtk_label_set_text(GTK_LABEL(app->lbl_delay), "0s ▾");
        sync_delay_opt_styles(app);
    }
}

static void on_delay_btn_clicked(GtkButton *b, gpointer data) {
    (void)b;
    SnipApp *app = (SnipApp *)data;
    if (!app->delay_pop) {
        app->delay_pop = gtk_popover_new(app->btn_delay);
        gtk_popover_set_position(GTK_POPOVER(app->delay_pop), GTK_POS_BOTTOM);
        gtk_popover_set_constrain_to(GTK_POPOVER(app->delay_pop), GTK_POPOVER_CONSTRAINT_WINDOW);
        gtk_popover_set_modal(GTK_POPOVER(app->delay_pop), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(app->delay_pop), "hs-delay-pop");

        GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        const char *lbls[4] = { "No Delay (0s)", "3 Seconds", "5 Seconds", "10 Seconds" };
        const int   vals[4] = { 0, 3, 5, 10 };
        for (int i = 0; i < 4; i++) {
            GtkWidget *ob = gtk_button_new_with_label(lbls[i]);
            gtk_widget_set_can_focus(ob, FALSE);
            GtkWidget *ch = gtk_bin_get_child(GTK_BIN(ob));
            if (GTK_IS_LABEL(ch)) gtk_label_set_xalign(GTK_LABEL(ch), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(ob), "hs-pop-item");
            g_object_set_data(G_OBJECT(ob), "delay-sec", GINT_TO_POINTER(vals[i]));
            g_signal_connect(ob, "clicked", G_CALLBACK(on_delay_opt_clicked), app);
            gtk_box_pack_start(GTK_BOX(vb), ob, FALSE, FALSE, 0);
            app->delay_opt_btns[i] = ob;
        }
        gtk_container_add(GTK_CONTAINER(app->delay_pop), vb);
        gtk_widget_show_all(vb);
    }
    sync_delay_opt_styles(app);
    if (gtk_widget_get_visible(app->delay_pop)) gtk_popover_popdown(GTK_POPOVER(app->delay_pop));
    else                                        gtk_popover_popup(GTK_POPOVER(app->delay_pop));
}

static void on_autosave_toggled(GtkButton *b, gpointer data) {
    (void)b;
    SnipApp *app = (SnipApp *)data;
    app->auto_save = !app->auto_save;
    hs_save_config(app);
    if (app->lbl_autosave) gtk_label_set_text(GTK_LABEL(app->lbl_autosave), app->auto_save ? "Auto-Save: On" : "Auto-Save: Off");
    GtkStyleContext *sc = gtk_widget_get_style_context(app->btn_autosave);
    if (app->auto_save) gtk_style_context_add_class(sc, "hs-mode-active");
    else                gtk_style_context_remove_class(sc, "hs-mode-active");
}

static void on_ov_cancel_btn(GtkButton *b, gpointer data) { (void)b; hs_ungrab_overlay((SnipApp *)data); gtk_main_quit(); }

static gboolean on_ov_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    SnipApp *app = (SnipApp *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        if (app->delay_pop && gtk_widget_get_visible(app->delay_pop)) {
            gtk_popover_popdown(GTK_POPOVER(app->delay_pop));
            return TRUE;
        }
        hs_ungrab_overlay(app);
        gtk_main_quit();
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_1) { set_snip_mode(app, SNIP_RECT); return TRUE; }
    if (ev->keyval == GDK_KEY_2) { set_snip_mode(app, SNIP_FREE); return TRUE; }
    if (ev->keyval == GDK_KEY_3) { set_snip_mode(app, SNIP_WIN);  return TRUE; }
    if (ev->keyval == GDK_KEY_4 || ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        finish_with_pixbuf(app, gdk_pixbuf_copy(app->screen_pb));
        return TRUE;
    }
    return FALSE;
}

/* ==================== DELAY COUNTDOWN (3s / 5s) ==================== */
static gboolean on_post_cd_capture(gpointer data) {
    SnipApp *app = (SnipApp *)data;
    if (app->screen_pb) g_object_unref(app->screen_pb);
    app->screen_pb = hs_capture_root_screen(&app->scr_w, &app->scr_h);
    hs_scan_x11_windows(app);
    ui_show_overlay(app);
    return G_SOURCE_REMOVE;
}

static gboolean on_cd_tick(gpointer data) {
    SnipApp *app = (SnipApp *)data;
    app->cd_remain--;
    if (app->cd_remain <= 0) {
        app->cd_tid = 0;
        if (app->cd_win) { gtk_widget_hide(app->cd_win); gtk_widget_destroy(app->cd_win); app->cd_win = NULL; }
        g_timeout_add(120, on_post_cd_capture, app);
        return G_SOURCE_REMOVE;
    }
    char b[32];
    snprintf(b, sizeof(b), "Snip in %d...", app->cd_remain);
    gtk_label_set_text(GTK_LABEL(app->cd_lbl), b);
    return G_SOURCE_CONTINUE;
}

static gboolean on_cd_cancel_click(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w; (void)ev;
    SnipApp *app = (SnipApp *)data;
    if (app->cd_tid > 0) { g_source_remove(app->cd_tid); app->cd_tid = 0; }
    if (app->cd_win) { gtk_widget_hide(app->cd_win); gtk_widget_destroy(app->cd_win); app->cd_win = NULL; }
    gtk_main_quit();
    return TRUE;
}

static void start_delay_countdown(SnipApp *app, int secs) {
    app->cd_remain = secs;
    app->cd_win = gtk_window_new(GTK_WINDOW_POPUP);
    hs_set_rgba_visual(app->cd_win);
    gtk_widget_set_name(app->cd_win, "hs-cd-win");
    gtk_window_set_keep_above(GTK_WINDOW(app->cd_win), TRUE);
    gtk_widget_add_events(app->cd_win, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(app->cd_win, "button-press-event", G_CALLBACK(on_cd_cancel_click), app);

    GtkWidget *cd_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(cd_card), "hs-cd-card");
    char b[32];
    snprintf(b, sizeof(b), "Snip in %d...", secs);
    app->cd_lbl = gtk_label_new(b);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->cd_lbl), "hs-cd-lbl");
    GtkWidget *cd_sub = gtk_label_new("Click to cancel");
    gtk_style_context_add_class(gtk_widget_get_style_context(cd_sub), "hs-cd-sub");

    gtk_box_pack_start(GTK_BOX(cd_card), app->cd_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cd_card), cd_sub,      FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(app->cd_win), cd_card);
    gtk_widget_show_all(app->cd_win);

    int cw = 230, ch = 96;
    gtk_window_get_size(GTK_WINDOW(app->cd_win), &cw, &ch);
    gtk_window_move(GTK_WINDOW(app->cd_win), (app->scr_w - cw) / 2, 42);
    app->cd_tid = g_timeout_add(1000, on_cd_tick, app);
}

/* ==================== BUILD & SHOW FROZEN OVERLAY ==================== */
static void ui_show_overlay(SnipApp *app) {
    if (!app->screen_pb) { gtk_main_quit(); return; }
    app->delay_pop = NULL;

    /* GTK_WINDOW_POPUP = X11 Override-Redirect -> ALWAYS stacks ABOVE Taskbar & Start Menu! */
    app->ov_win = gtk_window_new(GTK_WINDOW_POPUP);
    gtk_window_set_decorated(GTK_WINDOW(app->ov_win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(app->ov_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(app->ov_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(app->ov_win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(app->ov_win), app->scr_w, app->scr_h);
    gtk_widget_set_size_request(app->ov_win, app->scr_w, app->scr_h);
    gtk_window_move(GTK_WINDOW(app->ov_win), 0, 0);
    g_signal_connect(app->ov_win, "key-press-event", G_CALLBACK(on_ov_key), app);

    GtkWidget *ov = gtk_overlay_new();

    app->ov_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(app->ov_area, app->scr_w, app->scr_h);
    gtk_widget_add_events(app->ov_area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(app->ov_area, "draw",                 G_CALLBACK(on_ov_draw),    app);
    g_signal_connect(app->ov_area, "button-press-event",   G_CALLBACK(on_ov_press),   app);
    g_signal_connect(app->ov_area, "motion-notify-event",  G_CALLBACK(on_ov_motion),  app);
    g_signal_connect(app->ov_area, "button-release-event", G_CALLBACK(on_ov_release), app);
    gtk_container_add(GTK_CONTAINER(ov), app->ov_area);

    app->bar_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(app->bar_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(app->bar_box, GTK_ALIGN_START);
    gtk_widget_set_margin_top(app->bar_box, 16);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->bar_box), "hs-pill-bar");

    const char *mlbls[4]     = { "Rect", "Freeform", "Window", "Fullscreen" };
    const HsIconKind mics[4] = { HS_IC_RECT, HS_IC_FREE, HS_IC_WIN, HS_IC_FULL };
    const char *mtips[4]     = { "Rectangular Snip (1)", "Freeform Lasso Snip (2)", "Window Snip (3)", "Capture Fullscreen Now (4)" };
    for (int i = 0; i < 4; i++) {
        app->mode_btns[i] = make_icon_btn(mics[i], mlbls[i], NULL);
        gtk_widget_set_tooltip_text(app->mode_btns[i], mtips[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(app->mode_btns[i]), "hs-mode-btn");
        g_object_set_data(G_OBJECT(app->mode_btns[i]), "snip-mode", GINT_TO_POINTER(i));
        g_signal_connect(app->mode_btns[i], "clicked", G_CALLBACK(on_mode_btn_clicked), app);
        gtk_box_pack_start(GTK_BOX(app->bar_box), app->mode_btns[i], FALSE, FALSE, 0);
    }

    GtkWidget *sep1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep1), "hs-pill-sep");
    gtk_box_pack_start(GTK_BOX(app->bar_box), sep1, FALSE, FALSE, 2);

    char dlbl[16];
    snprintf(dlbl, sizeof(dlbl), "%ds ▾", app->delay_sec);
    app->btn_delay = make_icon_btn(HS_IC_TIME, dlbl, &app->lbl_delay);
    gtk_widget_set_tooltip_text(app->btn_delay, "Delay Timer (0s / 3s / 5s / 10s)");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->btn_delay), "hs-mode-btn");
    g_signal_connect(app->btn_delay, "clicked", G_CALLBACK(on_delay_btn_clicked), app);
    gtk_box_pack_start(GTK_BOX(app->bar_box), app->btn_delay, FALSE, FALSE, 0);

    app->btn_autosave = make_icon_btn(HS_IC_SAVE, app->auto_save ? "Auto-Save: On" : "Auto-Save: Off", &app->lbl_autosave);
    gtk_widget_set_tooltip_text(app->btn_autosave, "Automatically save every snip to ~/Pictures/Screenshots");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->btn_autosave), "hs-mode-btn");
    if (app->auto_save) gtk_style_context_add_class(gtk_widget_get_style_context(app->btn_autosave), "hs-mode-active");
    g_signal_connect(app->btn_autosave, "clicked", G_CALLBACK(on_autosave_toggled), app);
    gtk_box_pack_start(GTK_BOX(app->bar_box), app->btn_autosave, FALSE, FALSE, 0);

    GtkWidget *sep2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep2), "hs-pill-sep");
    gtk_box_pack_start(GTK_BOX(app->bar_box), sep2, FALSE, FALSE, 2);

    GtkWidget *b_x = make_icon_btn(HS_IC_CLOSE, NULL, NULL);
    gtk_widget_set_tooltip_text(b_x, "Cancel (Esc)");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_x), "hs-close-btn");
    g_signal_connect(b_x, "clicked", G_CALLBACK(on_ov_cancel_btn), app);
    gtk_box_pack_start(GTK_BOX(app->bar_box), b_x, FALSE, FALSE, 2);

    gtk_overlay_add_overlay(GTK_OVERLAY(ov), app->bar_box);
    gtk_container_add(GTK_CONTAINER(app->ov_win), ov);
    sync_mode_buttons(app);
    gtk_widget_show_all(app->ov_win);

    GdkWindow *gw = gtk_widget_get_window(app->ov_area);
    if (gw) {
        GdkCursor *cur = gdk_cursor_new_for_display(gdk_window_get_display(gw), GDK_CROSSHAIR);
        if (cur) { gdk_window_set_cursor(gw, cur); g_object_unref(cur); }
    }
    gtk_window_move(GTK_WINDOW(app->ov_win), 0, 0);
    gtk_window_resize(GTK_WINDOW(app->ov_win), app->scr_w, app->scr_h);
    hs_raise_overlay_x11(app->ov_win);
    app->grab_tries = 0;
    if (app->grab_tid > 0) g_source_remove(app->grab_tid);
    on_grab_kbd_retry(app);
    if (app->grab_tid == 0 && app->grab_tries > 0) {
        app->grab_tid = g_timeout_add(40, on_grab_kbd_retry, app);
    }
}

/* ==================== BOTTOM-RIGHT PREVIEW TOAST NOTIFICATION ==================== */
static void toast_reset_timer(SnipApp *app, int sec) {
    app->toast_max_ticks = sec * 20;
    app->toast_ticks = 0;
    if (app->toast_prog) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->toast_prog), 1.0);
}

static gboolean on_toast_tick(gpointer data) {
    SnipApp *app = (SnipApp *)data;
    if (app->toast_hover) return G_SOURCE_CONTINUE;
    app->toast_ticks++;
    double frac = 1.0 - ((double)app->toast_ticks / (double)app->toast_max_ticks);
    if (frac < 0.0) frac = 0.0;
    if (app->toast_prog) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->toast_prog), frac);
    if (app->toast_ticks >= app->toast_max_ticks) {
        app->toast_tid = 0;
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_toast_enter(GtkWidget *w, GdkEventCrossing *ev, gpointer d) { (void)w; (void)ev; ((SnipApp *)d)->toast_hover = true; return FALSE; }
static gboolean on_toast_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer d) { (void)w; (void)ev; ((SnipApp *)d)->toast_hover = false; return FALSE; }
static void on_toast_close(GtkButton *b, gpointer d) { (void)b; (void)d; gtk_main_quit(); }

static void on_toast_save(GtkButton *b, gpointer data) {
    (void)b;
    SnipApp *app = (SnipApp *)data;
    if (app->is_saved && app->saved_path[0]) {
        hs_open_folder(app->saved_path);
        gtk_main_quit();
        return;
    }
    char out[768];
    if (hs_save_to_screenshots(app, out, sizeof(out))) {
        const char *sl = strrchr(out, '/');
        char msg[320];
        snprintf(msg, sizeof(msg), "Saved: ~/Pictures/Screenshots/%s", sl ? (sl + 1) : out);
        gtk_label_set_text(GTK_LABEL(app->toast_lbl_sub), msg);
        gtk_button_set_label(GTK_BUTTON(app->toast_btn_save), "✓ Folder");
        toast_reset_timer(app, 4);
    }
}

static void on_toast_save_as(GtkButton *b, gpointer data) {
    (void)b;
    SnipApp *app = (SnipApp *)data;
    app->toast_hover = true;
    GtkWidget *fc = gtk_file_chooser_dialog_new(
        "Save Screenshot As", GTK_WINDOW(app->toast_win), GTK_FILE_CHOOSER_ACTION_SAVE,
        "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(fc), TRUE);

    char defdir[640];
    snprintf(defdir, sizeof(defdir), "%s/Pictures/Screenshots", app->home_dir);
    mkdir(defdir, 0755);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(fc), defdir);

    time_t now = time(NULL);
    char fname[64];
    strftime(fname, sizeof(fname), "Screenshot_%Y%m%d_%H%M%S.png", localtime(&now));
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(fc), fname);

    if (gtk_dialog_run(GTK_DIALOG(fc)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(fc));
        if (fn && hs_save_to_custom_path(app, fn)) {
            gtk_label_set_text(GTK_LABEL(app->toast_lbl_sub), fn);
            gtk_button_set_label(GTK_BUTTON(app->toast_btn_save), "✓ Folder");
        }
        g_free(fn);
    }
    gtk_widget_destroy(fc);
    app->toast_hover = false;
    toast_reset_timer(app, 4);
}

static void on_toast_edit(GtkButton *b, gpointer data) {
    (void)b;
    SnipApp *app = (SnipApp *)data;
    char path[768];
    if (hs_save_to_screenshots(app, path, sizeof(path))) {
        hs_open_in_gallery(path);
    } else if (app->tmp_png[0]) {
        hs_open_in_gallery(app->tmp_png);
    }
    gtk_main_quit();
}

static gboolean on_thumb_click(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    if (ev->button == 1) { on_toast_edit(NULL, data); return TRUE; }
    return FALSE;
}

static void on_toast_ocr(GtkButton *b, gpointer data) {
    (void)b;
    SnipApp *app = (SnipApp *)data;
    app->toast_hover = true;
    const char *src = app->is_saved ? app->saved_path : app->tmp_png;
    char *txt = hs_run_ocr_on_file(src);
    if (txt && txt[0]) {
        hs_copy_text_to_clipboard(txt);
        gtk_button_set_label(GTK_BUTTON(app->toast_btn_ocr), "✓ Text Copied");
        gtk_label_set_text(GTK_LABEL(app->toast_lbl_sub), "Extracted text copied to clipboard (Ctrl+V)");
        g_free(txt);
    } else {
        gtk_button_set_label(GTK_BUTTON(app->toast_btn_ocr), "No Text");
        gtk_label_set_text(GTK_LABEL(app->toast_lbl_sub), "No readable text detected in snip");
    }
    app->toast_hover = false;
    toast_reset_timer(app, 5);
}

static void ui_show_toast(SnipApp *app) {
    if (!app->result_pb) { gtk_main_quit(); return; }
    int rw = gdk_pixbuf_get_width(app->result_pb);
    int rh = gdk_pixbuf_get_height(app->result_pb);

    app->toast_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    hs_set_rgba_visual(app->toast_win);
    gtk_widget_set_name(app->toast_win, "hs-toast");
    gtk_window_set_decorated(GTK_WINDOW(app->toast_win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(app->toast_win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(app->toast_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(app->toast_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(app->toast_win), TRUE);
    gtk_window_stick(GTK_WINDOW(app->toast_win));
    gtk_window_set_type_hint(GTK_WINDOW(app->toast_win), GDK_WINDOW_TYPE_HINT_UTILITY);
    gtk_window_set_accept_focus(GTK_WINDOW(app->toast_win), TRUE);
    gtk_widget_add_events(app->toast_win, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(app->toast_win, "enter-notify-event", G_CALLBACK(on_toast_enter), app);
    g_signal_connect(app->toast_win, "leave-notify-event", G_CALLBACK(on_toast_leave), app);
    g_signal_connect(app->toast_win, "destroy",            G_CALLBACK(gtk_main_quit),  NULL);

    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_size_request(vb, 366, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(vb), "hs-toast-card");

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *lt = gtk_label_new(app->is_saved ? "Snip saved & copied" : "Snip copied to clipboard");
    gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lt), "hs-t-title");

    char dim[32];
    snprintf(dim, sizeof(dim), "%d × %d", rw, rh);
    GtkWidget *lb = gtk_label_new(dim);
    gtk_style_context_add_class(gtk_widget_get_style_context(lb), "hs-t-badge");

    GtkWidget *bx = gtk_button_new_with_label("✕");
    gtk_widget_set_can_focus(bx, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(bx), "hs-t-x");
    g_signal_connect(bx, "clicked", G_CALLBACK(on_toast_close), app);

    gtk_box_pack_start(GTK_BOX(top), lt, TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(top),   bx, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   lb, FALSE, FALSE, 2);

    double sc = dmin(312.0 / (double)rw, 146.0 / (double)rh);
    if (sc > 1.0) sc = 1.0;
    int tw = (int)(rw * sc), th = (int)(rh * sc);
    if (tw < 24) tw = 24;
    if (th < 24) th = 24;
    GdkPixbuf *thumb = gdk_pixbuf_scale_simple(app->result_pb, tw, th, GDK_INTERP_BILINEAR);
    GtkWidget *img = gtk_image_new_from_pixbuf(thumb);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    if (thumb) g_object_unref(thumb);

    GtkWidget *teb = gtk_event_box_new();
    gtk_widget_set_tooltip_text(teb, "Click to save & open in Hikmah Gallery");
    gtk_style_context_add_class(gtk_widget_get_style_context(teb), "hs-thumb-frame");
    gtk_container_add(GTK_CONTAINER(teb), img);
    g_signal_connect(teb, "button-press-event", G_CALLBACK(on_thumb_click), app);

    const char *sub_txt = app->is_saved
        ? "Auto-saved to ~/Pictures/Screenshots  •  Ctrl+V ready"
        : "Ctrl+V to paste anywhere  •  Click Save to store PNG";
    app->toast_lbl_sub = gtk_label_new(sub_txt);
    gtk_label_set_xalign(GTK_LABEL(app->toast_lbl_sub), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(app->toast_lbl_sub), PANGO_ELLIPSIZE_MIDDLE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->toast_lbl_sub), "hs-t-sub");

    GtkWidget *acts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    app->toast_btn_save = gtk_button_new_with_label(app->is_saved ? "✓ Folder" : "Save");
    gtk_widget_set_can_focus(app->toast_btn_save, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->toast_btn_save), "hs-act-primary");
    g_signal_connect(app->toast_btn_save, "clicked", G_CALLBACK(on_toast_save), app);

    GtkWidget *b_sas = gtk_button_new_with_label("Save As");
    gtk_widget_set_can_focus(b_sas, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_sas), "hs-act-btn");
    g_signal_connect(b_sas, "clicked", G_CALLBACK(on_toast_save_as), app);

    GtkWidget *b_ed = gtk_button_new_with_label("Edit");
    gtk_widget_set_can_focus(b_ed, FALSE);
    gtk_widget_set_tooltip_text(b_ed, "Save & open in Hikmah Gallery Editor");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_ed), "hs-act-btn");
    g_signal_connect(b_ed, "clicked", G_CALLBACK(on_toast_edit), app);

    app->toast_btn_ocr = gtk_button_new_with_label("OCR");
    gtk_widget_set_can_focus(app->toast_btn_ocr, FALSE);
    gtk_widget_set_tooltip_text(app->toast_btn_ocr, "Extract text from screenshot to clipboard");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->toast_btn_ocr), "hs-act-btn");
    g_signal_connect(app->toast_btn_ocr, "clicked", G_CALLBACK(on_toast_ocr), app);

    gtk_box_pack_start(GTK_BOX(acts), app->toast_btn_save, TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(acts), b_sas,               FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(acts), b_ed,                FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(acts), app->toast_btn_ocr,  FALSE, FALSE, 0);

    app->toast_prog = gtk_progress_bar_new();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->toast_prog), 1.0);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->toast_prog), "hs-prog");

    gtk_box_pack_start(GTK_BOX(vb), top,                FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), teb,                FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), app->toast_lbl_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), acts,               FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vb), app->toast_prog,    FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(app->toast_win), vb);
    gtk_widget_show_all(app->toast_win);

    int ww = 396, wh = 290;
    gtk_window_get_size(GTK_WINDOW(app->toast_win), &ww, &wh);
    int px = app->scr_w - ww - 18;
    int py = app->scr_h - wh - 66;
    if (px < 12) px = 12;
    if (py < 12) py = 12;
    gtk_window_move(GTK_WINDOW(app->toast_win), px, py);

    toast_reset_timer(app, 6);
    app->toast_tid = g_timeout_add(50, on_toast_tick, app);
}

/* ==================== MAIN ==================== */
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    static SnipApp app;
    memset(&app, 0, sizeof(app));
    app.hover_win = -1;
    app.mode = SNIP_RECT;

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,  sizeof(app.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.sys_conf,  sizeof(app.sys_conf),  "%s/.config/hikmah/taskbar.conf", app.home_dir);
    snprintf(app.snip_conf, sizeof(app.snip_conf), "%s/.config/hikmah/snip.conf",    app.home_dir);

    hs_load_config(&app);
    ui_apply_css(&app);

    bool instant_full = false;
    int init_delay = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--full") == 0)            instant_full = true;
        else if (strcmp(argv[i], "--window") == 0)     app.mode = SNIP_WIN;
        else if (strcmp(argv[i], "--free") == 0)       app.mode = SNIP_FREE;
        else if (strncmp(argv[i], "--delay=", 8) == 0) init_delay = atoi(argv[i] + 8);
    }

    GdkWindow *root = gdk_get_default_root_window();
    if (!root) return 1;
    app.scr_w = gdk_window_get_width(root);
    app.scr_h = gdk_window_get_height(root);

    if (init_delay > 0) {
        app.delay_sec = init_delay;
        start_delay_countdown(&app, init_delay);
    } else {
        app.screen_pb = hs_capture_root_screen(&app.scr_w, &app.scr_h);
        if (!app.screen_pb) return 1;
        if (instant_full) {
            finish_with_pixbuf(&app, gdk_pixbuf_copy(app.screen_pb));
        } else {
            hs_scan_x11_windows(&app);
            ui_show_overlay(&app);
        }
    }

    gtk_main();

    if (app.screen_pb) g_object_unref(app.screen_pb);
    if (app.result_pb) g_object_unref(app.result_pb);
    return 0;
}
