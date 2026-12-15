#include "hikmah-clipboard.h"
#include "hc_catalog.h"

static int g_drag_off_x = 0;
static int g_drag_off_y = 0;

/* ==================== FLUENT-STYLE CAIRO VECTOR ICONS ==================== */
typedef enum {
    HC_IC_CLIP  = 0,
    HC_IC_EMOJI = 1,
    HC_IC_KAO   = 2,
    HC_IC_SYM   = 3,
    HC_IC_PIN   = 4,
    HC_IC_TRASH = 5,
    HC_IC_CLOSE = 6
} HcIconKind;

static gboolean on_rgba_bg_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)w; (void)data;
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.0);
    cairo_paint(cr);
    cairo_restore(cr);
    return FALSE;
}

static void hc_set_rgba_visual(GtkWidget *win) {
    GdkScreen *scr = gtk_widget_get_screen(win);
    if (!scr) return;
    GdkVisual *vis = gdk_screen_get_rgba_visual(scr);
    if (vis) {
        gtk_widget_set_visual(win, vis);
        gtk_widget_set_app_paintable(win, TRUE);
        g_signal_connect(win, "draw", G_CALLBACK(on_rgba_bg_draw), NULL);
    }
}

static void hc_rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r,  0.0,        M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r,  M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r,     y + r,     r,  M_PI,       M_PI * 1.5);
    cairo_close_path(cr);
}

static gboolean on_hc_icon_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    HcIconKind k = (HcIconKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "hc-ic"));
    bool filled  = (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "hc-fill")) != 0);
    GtkStyleContext *sc = gtk_widget_get_style_context(w);
    GdkRGBA fg;
    gtk_style_context_get_color(sc, gtk_style_context_get_state(sc), &fg);
    cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, fg.alpha);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    cairo_translate(cr, (aw - 16.0) * 0.5, (ah - 16.0) * 0.5);

    if (k == HC_IC_CLIP) {
        cairo_set_line_width(cr, 1.45);
        hc_rounded_rect(cr, 3.0, 3.2, 10.0, 11.2, 2.0);
        cairo_stroke(cr);
        hc_rounded_rect(cr, 5.4, 1.4, 5.2, 2.8, 1.0);
        cairo_fill(cr);
        cairo_set_line_width(cr, 1.3);
        cairo_move_to(cr, 5.4, 7.6);  cairo_line_to(cr, 10.6, 7.6);
        cairo_move_to(cr, 5.4, 10.6); cairo_line_to(cr, 9.2, 10.6);
        cairo_stroke(cr);
    } else if (k == HC_IC_EMOJI) {
        cairo_set_line_width(cr, 1.45);
        cairo_arc(cr, 8.0, 8.0, 6.0, 0, 2.0 * M_PI);
        cairo_stroke(cr);
        cairo_arc(cr, 6.0, 6.8, 0.9, 0, 2.0 * M_PI); cairo_fill(cr);
        cairo_arc(cr, 10.0, 6.8, 0.9, 0, 2.0 * M_PI); cairo_fill(cr);
        cairo_arc(cr, 8.0, 8.2, 3.2, 0.18 * M_PI, 0.82 * M_PI);
        cairo_stroke(cr);
    } else if (k == HC_IC_KAO) {
        cairo_set_line_width(cr, 1.5);
        cairo_arc(cr, 5.2, 6.2, 1.05, 0, 2.0 * M_PI); cairo_fill(cr);
        cairo_move_to(cr, 9.2, 6.2);  cairo_line_to(cr, 12.2, 6.2);
        cairo_stroke(cr);
        cairo_arc(cr, 8.0, 8.8, 3.0, 0.15 * M_PI, 0.85 * M_PI);
        cairo_stroke(cr);
        cairo_arc(cr, 2.2, 8.0, 4.8, -0.35 * M_PI, 0.35 * M_PI);
        cairo_stroke(cr);
        cairo_arc(cr, 13.8, 8.0, 4.8, 0.65 * M_PI, 1.35 * M_PI);
        cairo_stroke(cr);
    } else if (k == HC_IC_SYM) {
        cairo_set_line_width(cr, 1.55);
        cairo_arc(cr, 8.0, 7.2, 4.6, 0.72 * M_PI, 2.28 * M_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, 2.6, 13.0); cairo_line_to(cr, 5.8, 13.0);
        cairo_move_to(cr, 10.2, 13.0); cairo_line_to(cr, 13.4, 13.0);
        cairo_move_to(cr, 5.2, 10.8); cairo_line_to(cr, 5.8, 13.0);
        cairo_move_to(cr, 10.8, 10.8); cairo_line_to(cr, 10.2, 13.0);
        cairo_stroke(cr);
    } else if (k == HC_IC_PIN) {
        cairo_save(cr);
        cairo_translate(cr, 8.0, 8.0);
        cairo_rotate(cr, M_PI * 0.25);
        cairo_set_line_width(cr, 1.45);
        cairo_move_to(cr, -3.0, -5.2);
        cairo_line_to(cr,  3.0, -5.2);
        cairo_line_to(cr,  2.2, -0.4);
        cairo_line_to(cr,  4.0,  1.4);
        cairo_line_to(cr, -4.0,  1.4);
        cairo_line_to(cr, -2.2, -0.4);
        cairo_close_path(cr);
        if (filled) cairo_fill_preserve(cr);
        cairo_stroke(cr);
        cairo_move_to(cr, 0.0, 1.4);
        cairo_line_to(cr, 0.0, 6.2);
        cairo_stroke(cr);
        cairo_restore(cr);
    } else if (k == HC_IC_TRASH) {
        cairo_set_line_width(cr, 1.4);
        cairo_move_to(cr, 2.5, 4.2); cairo_line_to(cr, 13.5, 4.2);
        cairo_move_to(cr, 6.0, 2.2); cairo_line_to(cr, 10.0, 2.2);
        cairo_move_to(cr, 4.0, 4.2); cairo_line_to(cr, 4.8, 13.5);
        cairo_line_to(cr, 11.2, 13.5); cairo_line_to(cr, 12.0, 4.2);
        cairo_move_to(cr, 6.8, 6.8); cairo_line_to(cr, 6.8, 11.2);
        cairo_move_to(cr, 9.2, 6.8); cairo_line_to(cr, 9.2, 11.2);
        cairo_stroke(cr);
    } else if (k == HC_IC_CLOSE) {
        cairo_set_line_width(cr, 1.8);
        cairo_move_to(cr, 4.0, 4.0);  cairo_line_to(cr, 12.0, 12.0);
        cairo_move_to(cr, 12.0, 4.0); cairo_line_to(cr, 4.0, 12.0);
        cairo_stroke(cr);
    }
    return FALSE;
}

static GtkWidget *make_hc_icon_btn(HcIconKind kind, bool filled, const char *text) {
    GtkWidget *btn = gtk_button_new();
    gtk_widget_set_can_focus(btn, FALSE);
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, text ? 5 : 0);
    gtk_widget_set_halign(hb, GTK_ALIGN_CENTER);
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, 16, 16);
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(da), "hc-ic", GINT_TO_POINTER(kind));
    g_object_set_data(G_OBJECT(da), "hc-fill", GINT_TO_POINTER(filled ? 1 : 0));
    g_signal_connect(da, "draw", G_CALLBACK(on_hc_icon_draw), NULL);
    gtk_box_pack_start(GTK_BOX(hb), da, FALSE, FALSE, 0);
    if (text) {
        GtkWidget *lb = gtk_label_new(text);
        gtk_box_pack_start(GTK_BOX(hb), lb, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(btn), hb);
    return btn;
}

/* ==================== CSS (WINDOWS 11 DARK/LIGHT + AUTO-CONTRAST ACCENT) ==================== */
void hc_ui_apply_css(ClipApp *app) {
    bool dk = app->sys_dark;
    const char *win_bg  = dk ? "rgba(22,25,33,0.97)" : "rgba(248,250,253,0.98)";
    const char *card    = dk ? "#20242f" : "#ffffff";
    const char *card_hv = dk ? "#292f3e" : "#eef2f8";
    const char *fg      = dk ? "#f3f4f6" : "#15171c";
    const char *sub     = dk ? "#949cab" : "#616878";
    const char *bdr     = dk ? "#313747" : "#d5dce8";
    const char *grip    = dk ? "rgba(255,255,255,0.22)" : "rgba(0,0,0,0.20)";
    const char *accent  = app->accent_hex[0] ? app->accent_hex : HC_DEFAULT_ACCENT;
    const char *acc_fg  = app->accent_is_light ? "#0b111c" : "#ffffff";

    gchar *css = g_strdup_printf(
        "#hc-win { background-color: transparent; }\n"
        ".hc-root { background-color: %s; color: %s; border: 1.5px solid %s; border-radius: 14px; }\n"
        ".hc-drag-strip { padding: 6px 12px 2px 12px; }\n"
        ".hc-drag-pill { background-color: %s; border-radius: 999px; min-width: 44px; min-height: 4px; }\n"
        ".hc-hdr { padding: 4px 10px 6px 10px; }\n"
        "button.hc-tab-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 999px; padding: 5px 9px; font-size: 12px; font-weight: 700; min-height: 28px; }\n"
        "button.hc-tab-btn:hover { background-color: %s; color: %s; }\n"
        "button.hc-tab-active { background-color: %s; color: %s; }\n"
        "button.hc-tab-active:hover { background-color: %s; color: %s; }\n"
        "button.hc-clear-btn { background-color: transparent; background-image: none; color: %s; border: 1px solid %s; border-radius: 999px; padding: 2px 9px; font-size: 11px; font-weight: 600; min-height: 24px; }\n"
        "button.hc-clear-btn:hover { background-color: rgba(229,57,53,0.18); color: #ff6b72; border-color: rgba(229,57,53,0.45); }\n"
        "button.hc-x-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 999px; min-width: 26px; min-height: 26px; padding: 0; }\n"
        "button.hc-x-btn:hover { background-color: rgba(229,57,53,0.22); color: #ff5c63; }\n"
        ".hc-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; min-height: 30px; padding: 0 11px; font-size: 12.5px; }\n"
        ".hc-search:focus { border-color: %s; }\n"
        ".hc-cat-title { color: %s; font-size: 11px; font-weight: 700; padding: 2px 12px 4px 12px; }\n"
        "list.hc-list { background-color: transparent; }\n"
        "list.hc-list row { background-color: transparent; padding: 3px 10px; }\n"
        "list.hc-list row:selected { background-color: transparent; }\n"
        ".hc-card { background-color: %s; border: 1px solid %s; border-radius: 10px; padding: 9px 10px; }\n"
        "list.hc-list row:hover .hc-card { background-color: %s; }\n"
        "list.hc-list row:selected .hc-card { border: 1.5px solid %s; background-color: %s; }\n"
        ".hc-card-pinned { border-left: 3.5px solid %s; }\n"
        ".hc-item-text { color: %s; font-size: 12.5px; }\n"
        ".hc-item-meta { color: %s; font-size: 10.5px; font-weight: 600; }\n"
        ".hc-pin-badge { color: %s; font-size: 10.5px; font-weight: 700; }\n"
        ".hc-thumb-wrap { background-color: #0e1016; border: 1px solid %s; border-radius: 7px; padding: 3px; }\n"
        "button.hc-mini-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 7px; min-width: 26px; min-height: 26px; padding: 0; }\n"
        "button.hc-mini-btn:hover { background-color: rgba(128,128,128,0.22); color: %s; }\n"
        "button.hc-pin-on { color: %s; }\n"
        "button.hc-del-btn:hover { background-color: rgba(229,57,53,0.22); color: #ff6b72; }\n"
        "button.hc-emoji-btn { background-color: transparent; background-image: none; color: %s; border: 1px solid transparent; border-radius: 9px; font-size: 21px; min-width: 44px; min-height: 40px; padding: 0; }\n"
        "button.hc-emoji-btn:hover { background-color: %s; border-color: %s; }\n"
        "button.hc-kao-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 9px; font-size: 12.5px; padding: 7px 9px; min-height: 34px; }\n"
        "button.hc-kao-btn:hover { background-color: %s; border-color: %s; }\n"
        "button.hc-sym-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 9px; font-size: 17px; min-width: 44px; min-height: 38px; padding: 0; }\n"
        "button.hc-sym-btn:hover { background-color: %s; border-color: %s; }\n"
        ".hc-cat-bar { border-top: 1px solid %s; padding: 5px 8px; }\n"
        "button.hc-cat-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 8px; padding: 4px 7px; font-size: 12.5px; font-weight: 700; min-width: 30px; min-height: 28px; }\n"
        "button.hc-cat-btn:hover { background-color: %s; color: %s; }\n"
        "button.hc-cat-active { background-color: %s; color: %s; }\n"
        "button.hc-cat-active:hover { background-color: %s; color: %s; }\n"
        ".hc-empty { color: %s; font-size: 12.5px; padding: 36px 20px; }\n"
        ".hc-footer { border-top: 1px solid %s; padding: 6px 12px; font-size: 11px; color: %s; }\n"
        "scrollbar { background-color: transparent; border: none; }\n"
        "scrollbar trough { background-color: transparent; border: none; min-width: 8px; }\n"
        "scrollbar slider { background-color: rgba(140,148,165,0.32); border-radius: 999px; min-width: 5px; min-height: 32px; margin: 2px; border: none; }\n"
        "scrollbar slider:hover { background-color: rgba(140,148,165,0.58); }\n"
        "button:focus, entry:focus { outline: none; }\n",
        win_bg, fg, bdr,
        grip,
        sub, card_hv, fg, accent, acc_fg, accent, acc_fg,
        sub, bdr,
        sub,
        card, fg, bdr, accent,
        sub,
        card, bdr, card_hv, accent, card_hv, accent,
        fg, sub, accent, bdr,
        sub, fg, accent,
        fg, card_hv, accent,
        card, fg, bdr, card_hv, accent,
        card, fg, bdr, card_hv, accent,
        bdr,
        sub, card_hv, fg, accent, acc_fg, accent, acc_fg,
        sub,
        bdr, sub
    );

    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 15);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
}

/* ==================== SEARCH BAR MANUAL-CLICK-ONLY FOCUS ==================== */
static void disarm_search_focus(ClipApp *app) {
    if (!app->search_entry) return;
    gtk_widget_set_can_focus(app->search_entry, FALSE);
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
}

static gboolean on_search_clicked(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)ev; (void)data;
    gtk_widget_set_can_focus(w, TRUE);
    gtk_widget_grab_focus(w);
    return FALSE;
}

/* ==================== DRAGGABLE TOP BAR (PRESS/LONG-PRESS/TOUCHPAD DRAG) ==================== */
static gboolean on_drag_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    ClipApp *app = (ClipApp *)data;
    if (ev->button == 3) {
        app->custom_pos = false;
        return TRUE;
    }
    if (ev->button == 1 && (ev->type == GDK_BUTTON_PRESS || ev->type == GDK_2BUTTON_PRESS)) {
        int wx = 0, wy = 0;
        gtk_window_get_position(GTK_WINDOW(app->win), &wx, &wy);
        g_drag_off_x = (int)ev->x_root - wx;
        g_drag_off_y = (int)ev->y_root - wy;
        app->dragging_win = true;
        disarm_search_focus(app);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_drag_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data) {
    (void)w;
    ClipApp *app = (ClipApp *)data;
    if (!app->dragging_win) return FALSE;
    int nx = (int)ev->x_root - g_drag_off_x;
    int ny = (int)ev->y_root - g_drag_off_y;
    gtk_window_move(GTK_WINDOW(app->win), nx, ny);
    app->saved_x = nx;
    app->saved_y = ny;
    app->custom_pos = true;
    return TRUE;
}

static gboolean on_drag_release(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    ClipApp *app = (ClipApp *)data;
    if (ev->button == 1 && app->dragging_win) {
        app->dragging_win = false;
        return TRUE;
    }
    return FALSE;
}

/* ==================== CLIPBOARD LIST CARDS ==================== */
static void make_preview_snippet(const char *src, char *out, size_t n) {
    size_t j = 0;
    bool prev_ws = false;
    int lines = 0;
    for (size_t i = 0; src && src[i] && j + 4 < n; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\r') continue;
        if (c == '\n') {
            lines++;
            if (lines >= 3) break;
            if (j > 0 && out[j - 1] != '\n') out[j++] = '\n';
            prev_ws = true;
            continue;
        }
        if (c == '\t' || c == ' ') {
            if (!prev_ws && j > 0) out[j++] = ' ';
            prev_ws = true;
            continue;
        }
        out[j++] = (char)c;
        prev_ws = false;
    }
    while (j > 0 && (out[j - 1] == ' ' || out[j - 1] == '\n')) j--;
    out[j] = '\0';
}

static void on_card_pin_clicked(GtkButton *b, gpointer data) {
    ClipApp *app = (ClipApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "item-idx"));
    hc_toggle_pin(app, idx);
    hc_ui_rebuild_list(app);
}

static void on_card_del_clicked(GtkButton *b, gpointer data) {
    ClipApp *app = (ClipApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "item-idx"));
    hc_delete_item(app, idx);
    hc_ui_rebuild_list(app);
}

static void on_row_activated(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    if (!row) return;
    ClipApp *app = (ClipApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "item-idx"));
    if (idx < 0 || idx >= app->count) return;
    hc_put_item_and_paste(app, idx, true);
}

void hc_ui_rebuild_list(ClipApp *app) {
    if (!app->clip_list_box) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->clip_list_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    const char *q = (app->active_tab == 0 && app->search_entry) ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";
    int shown = 0;
    int pinned_cnt = 0;

    for (int i = 0; i < app->count; i++) {
        const ClipItem *it = &app->items[i];
        if (it->pinned) pinned_cnt++;

        if (q && q[0]) {
            if (it->kind == CLIP_TEXT) {
                if (!it->text || !strcasestr(it->text, q)) continue;
            } else {
                if (!strcasestr("image screenshot png photo", q)) continue;
            }
        }

        GtkWidget *row = gtk_list_box_row_new();
        g_object_set_data(G_OBJECT(row), "item-idx", GINT_TO_POINTER(i));

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "hc-card");
        if (it->pinned) gtk_style_context_add_class(gtk_widget_get_style_context(card), "hc-card-pinned");

        if (it->kind == CLIP_TEXT && it->text) {
            char snip[260];
            make_preview_snippet(it->text, snip, sizeof(snip));
            GtkWidget *lt = gtk_label_new(snip);
            gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
            gtk_label_set_line_wrap(GTK_LABEL(lt), TRUE);
            gtk_label_set_line_wrap_mode(GTK_LABEL(lt), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_lines(GTK_LABEL(lt), 3);
            gtk_label_set_ellipsize(GTK_LABEL(lt), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(lt), "hc-item-text");
            gtk_box_pack_start(GTK_BOX(card), lt, FALSE, FALSE, 0);
        } else if (it->kind == CLIP_IMAGE) {
            GtkWidget *tw = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
            gtk_widget_set_halign(tw, GTK_ALIGN_CENTER);
            gtk_style_context_add_class(gtk_widget_get_style_context(tw), "hc-thumb-wrap");
            if (it->thumb) {
                GtkWidget *img = gtk_image_new_from_pixbuf(it->thumb);
                gtk_box_pack_start(GTK_BOX(tw), img, FALSE, FALSE, 0);
            }
            gtk_box_pack_start(GTK_BOX(card), tw, FALSE, FALSE, 0);
        }

        GtkWidget *foot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        char rel[32], meta[128];
        hc_fmt_rel_time(it->ts, rel, sizeof(rel));
        if (it->kind == CLIP_TEXT) {
            size_t clen = it->text ? strlen(it->text) : 0;
            snprintf(meta, sizeof(meta), "%s  •  %zu chars", rel, clen);
        } else {
            snprintf(meta, sizeof(meta), "%s  •  Image %d×%d", rel, it->img_w, it->img_h);
        }

        if (it->pinned) {
            GtkWidget *lp = gtk_label_new("PINNED  •");
            gtk_style_context_add_class(gtk_widget_get_style_context(lp), "hc-pin-badge");
            gtk_box_pack_start(GTK_BOX(foot), lp, FALSE, FALSE, 0);
        }
        GtkWidget *lm = gtk_label_new(meta);
        gtk_label_set_xalign(GTK_LABEL(lm), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(lm), "hc-item-meta");

        GtkWidget *b_pin = make_hc_icon_btn(HC_IC_PIN, it->pinned, NULL);
        gtk_widget_set_tooltip_text(b_pin, it->pinned ? "Unpin item" : "Pin item");
        gtk_style_context_add_class(gtk_widget_get_style_context(b_pin), "hc-mini-btn");
        if (it->pinned) gtk_style_context_add_class(gtk_widget_get_style_context(b_pin), "hc-pin-on");
        g_object_set_data(G_OBJECT(b_pin), "item-idx", GINT_TO_POINTER(i));
        g_signal_connect(b_pin, "clicked", G_CALLBACK(on_card_pin_clicked), app);

        GtkWidget *b_del = make_hc_icon_btn(HC_IC_TRASH, false, NULL);
        gtk_widget_set_tooltip_text(b_del, "Delete item");
        gtk_style_context_add_class(gtk_widget_get_style_context(b_del), "hc-mini-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(b_del), "hc-del-btn");
        g_object_set_data(G_OBJECT(b_del), "item-idx", GINT_TO_POINTER(i));
        g_signal_connect(b_del, "clicked", G_CALLBACK(on_card_del_clicked), app);

        gtk_box_pack_start(GTK_BOX(foot), lm, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(foot), b_del, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(foot), b_pin, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(card), foot, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(row), card);
        gtk_list_box_insert(GTK_LIST_BOX(app->clip_list_box), row, -1);
        shown++;
    }

    if (shown == 0) {
        GtkWidget *erow = gtk_list_box_row_new();
        gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(erow), FALSE);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(erow), FALSE);
        g_object_set_data(G_OBJECT(erow), "item-idx", GINT_TO_POINTER(-1));
        GtkWidget *el = gtk_label_new((q && q[0])
            ? "No matching clipboard items."
            : "Your clipboard is empty.\nCopy text (Ctrl+C) or take a screenshot (PrintScreen).");
        gtk_label_set_justify(GTK_LABEL(el), GTK_JUSTIFY_CENTER);
        gtk_label_set_line_wrap(GTK_LABEL(el), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(el), "hc-empty");
        gtk_container_add(GTK_CONTAINER(erow), el);
        gtk_list_box_insert(GTK_LIST_BOX(app->clip_list_box), erow, -1);
    }

    gtk_widget_show_all(app->clip_list_box);

    if (shown > 0) {
        GtkListBoxRow *first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(app->clip_list_box), 0);
        if (first) gtk_list_box_select_row(GTK_LIST_BOX(app->clip_list_box), first);
    }

    if (app->lbl_footer && app->active_tab == 0) {
        char fb[128];
        snprintf(fb, sizeof(fb), "%d / %d saved  •  %d pinned  •  Super+. for Emoji",
                 app->count, HC_MAX_ITEMS, pinned_cnt);
        gtk_label_set_text(GTK_LABEL(app->lbl_footer), fb);
    }
}

/* ==================== CATALOG GRIDS (EMOJI, KAOMOJI, SYMBOLS) ==================== */
static void clear_container(GtkWidget *box) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
}

static void on_glyph_clicked(GtkButton *b, gpointer data) {
    ClipApp *app = (ClipApp *)data;
    const char *glyph = (const char *)g_object_get_data(G_OBJECT(b), "hc-glyph");
    if (!glyph || !glyph[0]) return;
    hc_record_recent(app, glyph);
    hc_put_text_and_paste(app, glyph, true);
}

static void rebuild_catalog_grid(ClipApp *app) {
    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";
    bool searching = (q && q[0] != '\0');

    if (app->active_tab == 1) {
        clear_container(app->emoji_flow);
        int shown = 0;
        if (searching) {
            gtk_label_set_text(GTK_LABEL(app->lbl_cat_title), "Search Results — Emojis");
            for (int i = 0; i < HC_EMOJIS_COUNT; i++) {
                if (!strcasestr(HC_EMOJIS[i].kw, q) && !strstr(HC_EMOJIS[i].glyph, q)) continue;
                GtkWidget *b = gtk_button_new_with_label(HC_EMOJIS[i].glyph);
                gtk_widget_set_can_focus(b, FALSE);
                gtk_widget_set_tooltip_text(b, HC_EMOJIS[i].kw);
                gtk_style_context_add_class(gtk_widget_get_style_context(b), "hc-emoji-btn");
                g_object_set_data(G_OBJECT(b), "hc-glyph", (gpointer)HC_EMOJIS[i].glyph);
                g_signal_connect(b, "clicked", G_CALLBACK(on_glyph_clicked), app);
                gtk_flow_box_insert(GTK_FLOW_BOX(app->emoji_flow), b, -1);
                shown++;
            }
        } else if (app->emoji_cat == 0) {
            gtk_label_set_text(GTK_LABEL(app->lbl_cat_title), HC_EMOJI_CAT_NAMES[0]);
            for (int i = 0; i < app->recent_cnt; i++) {
                GtkWidget *b = gtk_button_new_with_label(app->recents[i]);
                gtk_widget_set_can_focus(b, FALSE);
                gtk_style_context_add_class(gtk_widget_get_style_context(b), "hc-emoji-btn");
                g_object_set_data(G_OBJECT(b), "hc-glyph", (gpointer)app->recents[i]);
                g_signal_connect(b, "clicked", G_CALLBACK(on_glyph_clicked), app);
                gtk_flow_box_insert(GTK_FLOW_BOX(app->emoji_flow), b, -1);
                shown++;
            }
        } else {
            gtk_label_set_text(GTK_LABEL(app->lbl_cat_title), HC_EMOJI_CAT_NAMES[app->emoji_cat]);
            for (int i = 0; i < HC_EMOJIS_COUNT; i++) {
                if (HC_EMOJIS[i].cat != app->emoji_cat) continue;
                GtkWidget *b = gtk_button_new_with_label(HC_EMOJIS[i].glyph);
                gtk_widget_set_can_focus(b, FALSE);
                gtk_widget_set_tooltip_text(b, HC_EMOJIS[i].kw);
                gtk_style_context_add_class(gtk_widget_get_style_context(b), "hc-emoji-btn");
                g_object_set_data(G_OBJECT(b), "hc-glyph", (gpointer)HC_EMOJIS[i].glyph);
                g_signal_connect(b, "clicked", G_CALLBACK(on_glyph_clicked), app);
                gtk_flow_box_insert(GTK_FLOW_BOX(app->emoji_flow), b, -1);
                shown++;
            }
        }
        if (shown == 0) {
            GtkWidget *el = gtk_label_new(searching ? "No matching emojis." : "No recent items yet.\nPick any emoji or symbol to save it here.");
            gtk_label_set_justify(GTK_LABEL(el), GTK_JUSTIFY_CENTER);
            gtk_style_context_add_class(gtk_widget_get_style_context(el), "hc-empty");
            gtk_flow_box_insert(GTK_FLOW_BOX(app->emoji_flow), el, -1);
        }
        gtk_widget_show_all(app->emoji_flow);
    } else if (app->active_tab == 2) {
        clear_container(app->kao_flow);
        int shown = 0;
        gtk_label_set_text(GTK_LABEL(app->lbl_cat_title),
            searching ? "Search Results — Kaomoji" : HC_KAOMOJI_CAT_NAMES[app->kao_cat]);
        for (int i = 0; i < HC_KAOMOJIS_COUNT; i++) {
            if (searching) {
                if (!strcasestr(HC_KAOMOJIS[i].kw, q) && !strstr(HC_KAOMOJIS[i].glyph, q)) continue;
            } else if (HC_KAOMOJIS[i].cat != app->kao_cat) {
                continue;
            }
            GtkWidget *b = gtk_button_new_with_label(HC_KAOMOJIS[i].glyph);
            gtk_widget_set_can_focus(b, FALSE);
            gtk_widget_set_tooltip_text(b, HC_KAOMOJIS[i].kw);
            gtk_style_context_add_class(gtk_widget_get_style_context(b), "hc-kao-btn");
            g_object_set_data(G_OBJECT(b), "hc-glyph", (gpointer)HC_KAOMOJIS[i].glyph);
            g_signal_connect(b, "clicked", G_CALLBACK(on_glyph_clicked), app);
            gtk_flow_box_insert(GTK_FLOW_BOX(app->kao_flow), b, -1);
            shown++;
        }
        if (shown == 0) {
            GtkWidget *el = gtk_label_new("No matching kaomoji.");
            gtk_style_context_add_class(gtk_widget_get_style_context(el), "hc-empty");
            gtk_flow_box_insert(GTK_FLOW_BOX(app->kao_flow), el, -1);
        }
        gtk_widget_show_all(app->kao_flow);
    } else if (app->active_tab == 3) {
        clear_container(app->sym_flow);
        int shown = 0;
        gtk_label_set_text(GTK_LABEL(app->lbl_cat_title),
            searching ? "Search Results — Symbols" : HC_SYM_CAT_NAMES[app->sym_cat]);
        for (int i = 0; i < HC_SYMBOLS_COUNT; i++) {
            if (searching) {
                if (!strcasestr(HC_SYMBOLS[i].kw, q) && !strstr(HC_SYMBOLS[i].glyph, q)) continue;
            } else if (HC_SYMBOLS[i].cat != app->sym_cat) {
                continue;
            }
            GtkWidget *b = gtk_button_new_with_label(HC_SYMBOLS[i].glyph);
            gtk_widget_set_can_focus(b, FALSE);
            gtk_widget_set_tooltip_text(b, HC_SYMBOLS[i].kw);
            gtk_style_context_add_class(gtk_widget_get_style_context(b), "hc-sym-btn");
            g_object_set_data(G_OBJECT(b), "hc-glyph", (gpointer)HC_SYMBOLS[i].glyph);
            g_signal_connect(b, "clicked", G_CALLBACK(on_glyph_clicked), app);
            gtk_flow_box_insert(GTK_FLOW_BOX(app->sym_flow), b, -1);
            shown++;
        }
        if (shown == 0) {
            GtkWidget *el = gtk_label_new("No matching symbols.");
            gtk_style_context_add_class(gtk_widget_get_style_context(el), "hc-empty");
            gtk_flow_box_insert(GTK_FLOW_BOX(app->sym_flow), el, -1);
        }
        gtk_widget_show_all(app->sym_flow);
    }
}

/* ==================== BOTTOM CATEGORY SUB-BAR ==================== */
static void rebuild_cat_bar(ClipApp *app);

static void on_cat_btn_clicked(GtkButton *b, gpointer data) {
    ClipApp *app = (ClipApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "cat-idx"));
    if (app->active_tab == 1)      app->emoji_cat = idx;
    else if (app->active_tab == 2) app->kao_cat = idx;
    else if (app->active_tab == 3) app->sym_cat = idx;
    rebuild_cat_bar(app);
    rebuild_catalog_grid(app);
}

static void rebuild_cat_bar(ClipApp *app) {
    if (!app->cat_bar) return;
    clear_container(app->cat_bar);

    if (app->active_tab == 0) {
        gtk_widget_hide(app->cat_bar);
        gtk_widget_hide(app->lbl_cat_title);
        gtk_widget_show(app->lbl_footer);
        return;
    }

    gtk_widget_hide(app->lbl_footer);
    gtk_widget_show(app->lbl_cat_title);
    gtk_widget_show(app->cat_bar);

    static const char *e_icons[9] = { "🕒", "😀", "👋", "🦁", "☕", "🕌", "🎯", "💻", "✅" };
    static const char *k_icons[7] = { "ツ", "^▽^", "ノ", "♥", "T_T", "┻", "⊙" };
    static const char *s_icons[7] = { "§", "₹", "é", "→", "∑", "⌘", "Ω" };

    int cnt = (app->active_tab == 1) ? 9 : 7;
    int cur = (app->active_tab == 1) ? app->emoji_cat : ((app->active_tab == 2) ? app->kao_cat : app->sym_cat);
    const char **lbls = (app->active_tab == 1) ? e_icons : ((app->active_tab == 2) ? k_icons : s_icons);
    const char **tips = (app->active_tab == 1) ? HC_EMOJI_CAT_NAMES : ((app->active_tab == 2) ? HC_KAOMOJI_CAT_NAMES : HC_SYM_CAT_NAMES);

    for (int i = 0; i < cnt; i++) {
        GtkWidget *cb = gtk_button_new_with_label(lbls[i]);
        gtk_widget_set_can_focus(cb, FALSE);
        gtk_widget_set_tooltip_text(cb, tips[i]);
        GtkStyleContext *sc = gtk_widget_get_style_context(cb);
        gtk_style_context_add_class(sc, "hc-cat-btn");
        if (i == cur) gtk_style_context_add_class(sc, "hc-cat-active");
        g_object_set_data(G_OBJECT(cb), "cat-idx", GINT_TO_POINTER(i));
        g_signal_connect(cb, "clicked", G_CALLBACK(on_cat_btn_clicked), app);
        gtk_box_pack_start(GTK_BOX(app->cat_bar), cb, TRUE, TRUE, 1);
    }
    gtk_widget_show_all(app->cat_bar);
}

/* ==================== TABS, SEARCH, KEYBOARD & POPUP CONTROL ==================== */
static void switch_tab(ClipApp *app, int tab) {
    if (tab < 0 || tab > 3) tab = 0;
    app->active_tab = tab;

    static const char *pages[4] = { "clip", "emoji", "kao", "sym" };
    static const char *ph[4] = {
        "Search clipboard history...",
        "Search emojis (e.g. heart, fire, india, coffee)...",
        "Search kaomoji (e.g. shrug, happy, flip, hug)...",
        "Search symbols (e.g. rupee, arrow, pi, sallallahu)..."
    };

    gtk_stack_set_visible_child_name(GTK_STACK(app->stack), pages[tab]);
    if (app->search_entry) {
        gtk_entry_set_placeholder_text(GTK_ENTRY(app->search_entry), ph[tab]);
        gtk_entry_set_text(GTK_ENTRY(app->search_entry), "");
    }
    disarm_search_focus(app);

    for (int i = 0; i < 4; i++) {
        if (!app->tab_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(app->tab_btns[i]);
        if (i == tab) gtk_style_context_add_class(sc, "hc-tab-active");
        else          gtk_style_context_remove_class(sc, "hc-tab-active");
        gtk_widget_queue_draw(app->tab_btns[i]);
    }

    if (tab == 0) {
        gtk_widget_show(app->btn_clear);
        rebuild_cat_bar(app);
        hc_ui_rebuild_list(app);
    } else {
        gtk_widget_hide(app->btn_clear);
        if (tab == 1 && app->emoji_cat == 0 && app->recent_cnt == 0) app->emoji_cat = 1;
        rebuild_cat_bar(app);
        rebuild_catalog_grid(app);
    }
}

static void on_tab_btn_clicked(GtkButton *b, gpointer d) {
    int t = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "tab-idx"));
    switch_tab((ClipApp *)d, t);
}

static void on_clear_btn(GtkButton *b, gpointer d) { (void)b; ClipApp *a = (ClipApp *)d; hc_clear_unpinned(a); hc_ui_rebuild_list(a); }
static void on_close_btn(GtkButton *b, gpointer d) { (void)b; hc_ui_hide_popup((ClipApp *)d); }

static void on_search_changed(GtkSearchEntry *se, gpointer d) {
    (void)se;
    ClipApp *app = (ClipApp *)d;
    if (app->active_tab == 0) hc_ui_rebuild_list(app);
    else                      rebuild_catalog_grid(app);
}

static gboolean on_win_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer data) {
    (void)w; (void)ev;
    ClipApp *app = (ClipApp *)data;
    if (app->popup_open && !app->dragging_win) hc_ui_hide_popup(app);
    return FALSE;
}

static gboolean on_win_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    ClipApp *app = (ClipApp *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        if (app->search_entry && gtk_widget_has_focus(app->search_entry)) {
            const char *txt = gtk_entry_get_text(GTK_ENTRY(app->search_entry));
            if (txt && txt[0]) {
                gtk_entry_set_text(GTK_ENTRY(app->search_entry), "");
                return TRUE;
            }
            disarm_search_focus(app);
            return TRUE;
        }
        hc_ui_hide_popup(app);
        return TRUE;
    }

    if (app->active_tab != 0) return FALSE;

    if (ev->keyval == GDK_KEY_Down || ev->keyval == GDK_KEY_Up) {
        GtkListBoxRow *cur = gtk_list_box_get_selected_row(GTK_LIST_BOX(app->clip_list_box));
        int ci = cur ? gtk_list_box_row_get_index(cur) : -1;
        int ni = (ev->keyval == GDK_KEY_Down) ? (ci + 1) : (ci - 1);
        if (ni < 0) ni = 0;
        GtkListBoxRow *nxt = gtk_list_box_get_row_at_index(GTK_LIST_BOX(app->clip_list_box), ni);
        if (nxt && gtk_list_box_row_get_selectable(nxt)) {
            gtk_list_box_select_row(GTK_LIST_BOX(app->clip_list_box), nxt);
        }
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        GtkListBoxRow *cur = gtk_list_box_get_selected_row(GTK_LIST_BOX(app->clip_list_box));
        if (cur) {
            int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(cur), "item-idx"));
            if (idx >= 0 && idx < app->count) {
                bool auto_p = ((ev->state & GDK_SHIFT_MASK) == 0);
                hc_put_item_and_paste(app, idx, auto_p);
                return TRUE;
            }
        }
    }
    return FALSE;
}

void hc_ui_hide_popup(ClipApp *app) {
    app->popup_open = false;
    app->dragging_win = false;
    disarm_search_focus(app);
    if (app->win) gtk_widget_hide(app->win);
}

void hc_ui_show_popup(ClipApp *app, int target_tab) {
    struct stat st;
    if (stat(app->sys_conf, &st) == 0 && st.st_mtime != app->sys_mtime) {
        hc_read_sys_theme(app);
        hc_ui_apply_css(app);
    }

    if (!app->popup_open) hc_capture_prev_window(app);

    int pw = 394, ph = 508;
    int px = 120, py = 120;
    GdkDisplay *gdpy = gdk_display_get_default();
    GdkSeat *seat = gdpy ? gdk_display_get_default_seat(gdpy) : NULL;
    GdkDevice *ptr = seat ? gdk_seat_get_pointer(seat) : NULL;
    if (app->custom_pos) {
        px = app->saved_x;
        py = app->saved_y;
    } else if (ptr && gdpy) {
        int mx = 0, my = 0;
        gdk_device_get_position(ptr, NULL, &mx, &my);
        GdkMonitor *mon = gdk_display_get_monitor_at_point(gdpy, mx, my);
        GdkRectangle mg = { 0, 0, 1366, 768 };
        if (mon) gdk_monitor_get_geometry(mon, &mg);

        px = mx - 40;
        py = my - 24;
        if (px + pw > mg.x + mg.width - 14)  px = mg.x + mg.width - pw - 14;
        if (py + ph > mg.y + mg.height - 62) py = mg.y + mg.height - ph - 62;
        if (px < mg.x + 12) px = mg.x + 12;
        if (py < mg.y + 12) py = mg.y + 12;
    }

    app->popup_open = true;
    gtk_window_move(GTK_WINDOW(app->win), px, py);
    gtk_widget_show_all(app->win);
    switch_tab(app, target_tab);
    gtk_window_move(GTK_WINDOW(app->win), px, py);
    gtk_window_present_with_time(GTK_WINDOW(app->win), GDK_CURRENT_TIME);
    /* Explicitly NO auto-focus on search bar until user clicks it */
    disarm_search_focus(app);
}

void hc_ui_init(ClipApp *app) {
    app->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    hc_set_rgba_visual(app->win);
    gtk_widget_set_name(app->win, "hc-win");
    gtk_window_set_title(GTK_WINDOW(app->win), "Hikmah Clipboard");
    gtk_window_set_decorated(GTK_WINDOW(app->win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(app->win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(app->win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(app->win), TRUE);
    gtk_window_set_type_hint(GTK_WINDOW(app->win), GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_window_set_default_size(GTK_WINDOW(app->win), 394, 508);
    gtk_widget_set_size_request(app->win, 394, 508);
    g_signal_connect(app->win, "focus-out-event", G_CALLBACK(on_win_focus_out), app);
    g_signal_connect(app->win, "key-press-event", G_CALLBACK(on_win_key),       app);
    g_signal_connect(app->win, "delete-event",    G_CALLBACK(gtk_widget_hide_on_delete), NULL);

    app->card_root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->card_root), "hc-root");

    /* Top Draggable Grip Strip + Empty Header Area (drag to move, right-click to reset) */
    GtkWidget *drag_eb = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(drag_eb), FALSE);
    gtk_widget_add_events(drag_eb, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    gtk_widget_set_tooltip_text(drag_eb, "Drag to move window (Right-click to reset position)");
    g_signal_connect(drag_eb, "button-press-event",   G_CALLBACK(on_drag_press),   app);
    g_signal_connect(drag_eb, "motion-notify-event",  G_CALLBACK(on_drag_motion),  app);
    g_signal_connect(drag_eb, "button-release-event", G_CALLBACK(on_drag_release), app);

    GtkWidget *drag_vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *grip_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(grip_box), "hc-drag-strip");
    GtkWidget *grip_pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(grip_pill, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(grip_pill), "hc-drag-pill");
    gtk_box_pack_start(GTK_BOX(grip_box), grip_pill, TRUE, FALSE, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "hc-hdr");

    const HcIconKind tics[4] = { HC_IC_CLIP, HC_IC_EMOJI, HC_IC_KAO, HC_IC_SYM };
    const char *tlbls[4]     = { "Clip", "Emoji", "Kaomoji", "Symbols" };
    const char *ttips[4]     = {
        "Clipboard History (Super+V)",
        "Emoji Picker (Super+.)",
        "Kaomoji Faces",
        "Unicode & Islamic/Math Symbols"
    };
    for (int i = 0; i < 4; i++) {
        app->tab_btns[i] = make_hc_icon_btn(tics[i], false, tlbls[i]);
        gtk_widget_set_tooltip_text(app->tab_btns[i], ttips[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(app->tab_btns[i]), "hc-tab-btn");
        g_object_set_data(G_OBJECT(app->tab_btns[i]), "tab-idx", GINT_TO_POINTER(i));
        g_signal_connect(app->tab_btns[i], "clicked", G_CALLBACK(on_tab_btn_clicked), app);
        gtk_box_pack_start(GTK_BOX(hdr), app->tab_btns[i], FALSE, FALSE, 0);
    }

    GtkWidget *bx = make_hc_icon_btn(HC_IC_CLOSE, false, NULL);
    gtk_widget_set_tooltip_text(bx, "Close (Esc)");
    gtk_style_context_add_class(gtk_widget_get_style_context(bx), "hc-x-btn");
    g_signal_connect(bx, "clicked", G_CALLBACK(on_close_btn), app);
    gtk_box_pack_end(GTK_BOX(hdr), bx, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(drag_vb), grip_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(drag_vb), hdr,      FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(drag_eb), drag_vb);

    /* Search Row + Clear All button (Manual-click focus ONLY!) */
    GtkWidget *s_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(s_wrap, 10);
    gtk_widget_set_margin_end(s_wrap, 10);
    gtk_widget_set_margin_bottom(s_wrap, 6);

    app->search_entry = gtk_search_entry_new();
    gtk_widget_set_can_focus(app->search_entry, FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->search_entry), "Search clipboard history...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->search_entry), "hc-search");
    g_signal_connect(app->search_entry, "button-press-event", G_CALLBACK(on_search_clicked), app);
    g_signal_connect(app->search_entry, "search-changed",     G_CALLBACK(on_search_changed), app);

    app->btn_clear = gtk_button_new_with_label("Clear all");
    gtk_widget_set_can_focus(app->btn_clear, FALSE);
    gtk_widget_set_tooltip_text(app->btn_clear, "Clear all unpinned items");
    gtk_style_context_add_class(gtk_widget_get_style_context(app->btn_clear), "hc-clear-btn");
    g_signal_connect(app->btn_clear, "clicked", G_CALLBACK(on_clear_btn), app);

    gtk_box_pack_start(GTK_BOX(s_wrap), app->search_entry, TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(s_wrap),   app->btn_clear,    FALSE, FALSE, 0);

    /* Active Category Title (visible on Emoji / Kaomoji / Symbols tabs) */
    app->lbl_cat_title = gtk_label_new("Smileys & Emotion");
    gtk_label_set_xalign(GTK_LABEL(app->lbl_cat_title), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->lbl_cat_title), "hc-cat-title");

    /* Content Stack */
    app->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(app->stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(app->stack), 85);

    /* Page 0: Clipboard List */
    app->clip_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app->clip_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app->clip_list_box = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->clip_list_box), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(app->clip_list_box), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->clip_list_box), "hc-list");
    g_signal_connect(app->clip_list_box, "row-activated", G_CALLBACK(on_row_activated), app);
    gtk_container_add(GTK_CONTAINER(app->clip_scroll), app->clip_list_box);
    gtk_stack_add_named(GTK_STACK(app->stack), app->clip_scroll, "clip");

    /* Page 1: Emoji Grid */
    GtkWidget *esc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(esc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app->emoji_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->emoji_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->emoji_flow), 7);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->emoji_flow), 7);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->emoji_flow), 3);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->emoji_flow), 3);
    gtk_container_set_border_width(GTK_CONTAINER(app->emoji_flow), 8);
    gtk_container_add(GTK_CONTAINER(esc), app->emoji_flow);
    gtk_stack_add_named(GTK_STACK(app->stack), esc, "emoji");

    /* Page 2: Kaomoji Grid */
    GtkWidget *ksc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(ksc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app->kao_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->kao_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->kao_flow), 3);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->kao_flow), 2);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->kao_flow), 6);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->kao_flow), 6);
    gtk_container_set_border_width(GTK_CONTAINER(app->kao_flow), 8);
    gtk_container_add(GTK_CONTAINER(ksc), app->kao_flow);
    gtk_stack_add_named(GTK_STACK(app->stack), ksc, "kao");

    /* Page 3: Symbols Grid */
    GtkWidget *ssc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(ssc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app->sym_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->sym_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->sym_flow), 7);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->sym_flow), 7);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->sym_flow), 4);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->sym_flow), 4);
    gtk_container_set_border_width(GTK_CONTAINER(app->sym_flow), 8);
    gtk_container_add(GTK_CONTAINER(ssc), app->sym_flow);
    gtk_stack_add_named(GTK_STACK(app->stack), ssc, "sym");

    /* Bottom Category Bar (Emoji/Kaomoji/Symbols) + Clipboard Footer */
    app->cat_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->cat_bar), "hc-cat-bar");

    app->lbl_footer = gtk_label_new("0 / 30 saved");
    gtk_label_set_xalign(GTK_LABEL(app->lbl_footer), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->lbl_footer), "hc-footer");

    gtk_box_pack_start(GTK_BOX(app->card_root), drag_eb,            FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->card_root), s_wrap,             FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->card_root), app->lbl_cat_title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->card_root), app->stack,         TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(app->card_root),   app->cat_bar,       FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app->card_root),   app->lbl_footer,    FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(app->win), app->card_root);

    hc_ui_apply_css(app);
}

/* ==================== BACKGROUND X11 CLIPBOARD MONITOR ==================== */
static void on_clip_image_got(GtkClipboard *cb, GdkPixbuf *pb, gpointer data) {
    (void)cb;
    ClipApp *app = (ClipApp *)data;
    if (!pb || app->self_setting) return;
    hc_add_image_pixbuf(app, pb, false, time(NULL));
    hc_save_persistent(app);
    if (app->popup_open && app->active_tab == 0) hc_ui_rebuild_list(app);
}

static void on_clip_text_got(GtkClipboard *cb, const gchar *text, gpointer data) {
    (void)cb;
    ClipApp *app = (ClipApp *)data;
    if (!text || !text[0] || app->self_setting) return;
    hc_add_text(app, text, false, time(NULL));
    hc_save_persistent(app);
    if (app->popup_open && app->active_tab == 0) hc_ui_rebuild_list(app);
}

static void on_clip_targets_got(GtkClipboard *cb, GdkAtom *atoms, gint n_atoms, gpointer data) {
    ClipApp *app = (ClipApp *)data;
    if (app->self_setting || !atoms || n_atoms <= 0) return;

    bool has_img = false, has_txt = false;
    for (gint i = 0; i < n_atoms; i++) {
        gchar *name = gdk_atom_name(atoms[i]);
        if (!name) continue;
        if (strcmp(name, "image/png") == 0 || strcmp(name, "image/jpeg") == 0 || strcmp(name, "image/bmp") == 0)
            has_img = true;
        else if (strcmp(name, "UTF8_STRING") == 0 || strcmp(name, "text/plain;charset=utf-8") == 0 ||
                 strcmp(name, "text/plain") == 0 || strcmp(name, "STRING") == 0)
            has_txt = true;
        g_free(name);
    }

    if (has_img)      gtk_clipboard_request_image(cb, on_clip_image_got, app);
    else if (has_txt) gtk_clipboard_request_text(cb,  on_clip_text_got,  app);
}

static void on_clip_owner_change(GtkClipboard *cb, GdkEvent *ev, gpointer data) {
    (void)ev;
    ClipApp *app = (ClipApp *)data;
    if (app->self_setting) return;
    gtk_clipboard_request_targets(cb, on_clip_targets_got, app);
}

/* ==================== SIGNAL HANDLERS & SINGLE-INSTANCE MAIN ==================== */
static void on_sigusr1(int s) { (void)s; g_hc_toggle_req = 1; }
static void on_sigusr2(int s) { (void)s; g_hc_emoji_req  = 1; }
static void on_sigterm(int s) { (void)s; g_hc_quit_req   = 1; }

static gboolean on_signal_poll(gpointer data) {
    ClipApp *app = (ClipApp *)data;
    if (g_hc_quit_req) {
        g_hc_quit_req = 0;
        hc_save_persistent(app);
        unlink(app->pid_file);
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }
    if (g_hc_toggle_req) {
        g_hc_toggle_req = 0;
        if (app->popup_open && app->active_tab == 0) hc_ui_hide_popup(app);
        else                                         hc_ui_show_popup(app, 0);
    }
    if (g_hc_emoji_req) {
        g_hc_emoji_req = 0;
        if (app->popup_open && app->active_tab == 1) hc_ui_hide_popup(app);
        else                                         hc_ui_show_popup(app, 1);
    }
    return G_SOURCE_CONTINUE;
}

static pid_t read_running_daemon_pid(const char *pid_file) {
    FILE *f = fopen(pid_file, "r");
    if (!f) return 0;
    long p = 0;
    if (fscanf(f, "%ld", &p) != 1) p = 0;
    fclose(f);
    if (p > 1 && kill((pid_t)p, 0) == 0) return (pid_t)p;
    return 0;
}

int main(int argc, char **argv) {
    bool daemon_only = false;
    bool open_emoji  = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--daemon") == 0)     daemon_only = true;
        else if (strcmp(argv[i], "--emoji") == 0) open_emoji  = true;
    }

    char pid_file[256];
    snprintf(pid_file, sizeof(pid_file), "/tmp/hikmah-clipboard-%d.pid", (int)getuid());

    pid_t existing = read_running_daemon_pid(pid_file);
    if (existing > 0) {
        if (!daemon_only) kill(existing, open_emoji ? SIGUSR2 : SIGUSR1);
        return 0;
    }

    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);
    signal(SIGUSR2, on_sigusr2);
    signal(SIGTERM, on_sigterm);
    signal(SIGINT,  on_sigterm);

    static ClipApp app;
    memset(&app, 0, sizeof(app));
    app.emoji_cat = 1;
    snprintf(app.pid_file, sizeof(app.pid_file), "%s", pid_file);

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir, sizeof(app.home_dir), "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.sys_conf, sizeof(app.sys_conf), "%s/.config/hikmah/taskbar.conf", app.home_dir);

    char d1[600], d2[620], d3[640];
    snprintf(d1, sizeof(d1), "%s/.local", app.home_dir);                   mkdir(d1, 0755);
    snprintf(d2, sizeof(d2), "%s/.local/share", app.home_dir);             mkdir(d2, 0755);
    snprintf(d3, sizeof(d3), "%s/.local/share/hikmah", app.home_dir);      mkdir(d3, 0755);
    snprintf(app.data_dir,    sizeof(app.data_dir),    "%s/clipboard", d3); mkdir(app.data_dir, 0700);
    snprintf(app.store_file,  sizeof(app.store_file),  "%s/history.bin", app.data_dir);
    snprintf(app.recent_file, sizeof(app.recent_file), "%s/recent.dat",  app.data_dir);

    FILE *pf = fopen(app.pid_file, "w");
    if (pf) { fprintf(pf, "%d\n", (int)getpid()); fclose(pf); }

    hc_read_sys_theme(&app);
    hc_load_persistent(&app);
    hc_load_recents(&app);
    hc_ui_init(&app);

    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (cb) {
        g_signal_connect(cb, "owner-change", G_CALLBACK(on_clip_owner_change), &app);
        gtk_clipboard_request_targets(cb, on_clip_targets_got, &app);
    }

    g_timeout_add(35, on_signal_poll, &app);

    if (!daemon_only) hc_ui_show_popup(&app, open_emoji ? 1 : 0);

    gtk_main();

    hc_free_all(&app);
    unlink(app.pid_file);
    return 0;
}
