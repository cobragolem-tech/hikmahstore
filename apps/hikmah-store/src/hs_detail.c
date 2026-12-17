#include "hikmah-store.h"

void hstore_add_cls(GtkWidget *w, const char *c) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), c);
}

GtkWidget *hstore_make_pill(const char *txt, const char *cls) {
    GtkWidget *l = gtk_label_new(txt);
    hstore_add_cls(l, cls);
    return l;
}

void hstore_format_stars(int n, char *out, size_t sz) {
    if (n < 0) n = 0;
    if (n > 5) n = 5;
    out[0] = '\0';
    for (int i = 0; i < 5; i++) strncat(out, (i < n) ? "★" : "☆", sz - strlen(out) - 1);
}

static gboolean on_shot_click(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    if (ev->button != 1) return FALSE;
    const char *path = (const char *)d;
    if (!path || access(path, R_OK) != 0) return FALSE;
    GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, 960, 620, TRUE, NULL);
    if (!pb) return FALSE;
    GtkWidget *pop = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(pop), "Screenshot Preview");
    gtk_window_set_position(GTK_WINDOW(pop), GTK_WIN_POS_CENTER);
    hstore_add_cls(pop, "hst-win");
    GtkWidget *img = gtk_image_new_from_pixbuf(pb);
    g_object_unref(pb);
    gtk_container_set_border_width(GTK_CONTAINER(pop), 10);
    gtk_container_add(GTK_CONTAINER(pop), img);
    gtk_widget_show_all(pop);
    return TRUE;
}

static GtkWidget *make_info_tile(const char *val, const char *lbl) {
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    hstore_add_cls(vb, "hst-info-tile");
    GtkWidget *v = gtk_label_new(val && val[0] ? val : "—");
    gtk_label_set_ellipsize(GTK_LABEL(v), PANGO_ELLIPSIZE_END);
    hstore_add_cls(v, "hst-info-val");
    GtkWidget *l = gtk_label_new(lbl);
    hstore_add_cls(l, "hst-info-lbl");
    gtk_box_pack_start(GTK_BOX(vb), v, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), l, FALSE, FALSE, 0);
    return vb;
}

static void on_det_back(GtkButton *b, gpointer d)    { (void)b; hstore_ui_close_detail((StoreApp *)d); }
static void on_det_install(GtkButton *b, gpointer d) { (void)b; StoreApp *a = d; hstore_ui_action(a, 1, &a->detail_entry); }
static void on_det_update(GtkButton *b, gpointer d)  { (void)b; StoreApp *a = d; hstore_ui_action(a, 2, &a->detail_entry); }
static void on_det_remove(GtkButton *b, gpointer d)  { (void)b; StoreApp *a = d; hstore_ui_action(a, 3, &a->detail_entry); }
static void on_det_open(GtkButton *b, gpointer d)    { (void)b; StoreApp *a = d; hstore_ui_action(a, 4, &a->detail_entry); }

void hstore_render_detail_page(StoreApp *a, const StoreAppEntry *e) {
    a->in_detail = true;
    a->detail_entry = *e;
    if (a->hdr_wrap) gtk_widget_hide(a->hdr_wrap);

    GList *kids = gtk_container_get_children(GTK_CONTAINER(a->detail_box));
    for (GList *l = kids; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(kids);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *bk = gtk_button_new_with_label("← Back");
    hstore_add_cls(bk, "hst-btn");
    g_signal_connect(bk, "clicked", G_CALLBACK(on_det_back), a);
    gtk_box_pack_start(GTK_BOX(top), bk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(a->detail_box), top, FALSE, FALSE, 0);

    bool has_det = (e->is_flatpak && a->detail_data.loaded && !strcmp(a->detail_data.app_id, e->flatpak_id));

    /* GNOME-Software-style Header Card: Icon | Name + Verified + Stars | Install/Open/Uninstall */
    GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    hstore_add_cls(hero, "hst-card");
    GtkWidget *ic = e->is_flatpak ? hstore_make_fp_icon(a, e, 72) : hstore_make_app_badge_icon(a, e->id, e->category);
    gtk_widget_set_valign(ic, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(hero), ic, FALSE, FALSE, 0);

    GtkWidget *meta = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_widget_set_valign(meta, GTK_ALIGN_CENTER);
    GtkWidget *nm = gtk_label_new(e->name);
    gtk_label_set_xalign(GTK_LABEL(nm), 0.0f);
    hstore_add_cls(nm, "hst-htitle");
    gtk_box_pack_start(GTK_BOX(meta), nm, FALSE, FALSE, 0);

    GtkWidget *pills = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(pills), hstore_make_pill(
        e->is_flatpak ? "Flathub Verified" : "Hikmah Official",
        e->is_flatpak ? "hst-pill-fp" : "hst-pill-core"), FALSE, FALSE, 0);
    if (e->category[0] && strcasecmp(e->category, "Flathub") != 0 && strcasecmp(e->category, "App") != 0)
        gtk_box_pack_start(GTK_BOX(pills), hstore_make_pill(e->category, "hst-pill"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(meta), pills, FALSE, FALSE, 0);

    if (e->is_flatpak) {
        GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        if (!has_det) {
            GtkWidget *sl = gtk_label_new("Loading ratings & screenshots...");
            hstore_add_cls(sl, "hst-sub");
            gtk_box_pack_start(GTK_BOX(srow), sl, FALSE, FALSE, 0);
        } else if (a->detail_data.total_ratings > 0) {
            char stars_s[32], cnt_s[64];
            hstore_format_stars((int)round(a->detail_data.avg_stars), stars_s, sizeof(stars_s));
            snprintf(cnt_s, sizeof(cnt_s), "%.1f  (%d ratings)", a->detail_data.avg_stars, a->detail_data.total_ratings);
            GtkWidget *st = gtk_label_new(stars_s); hstore_add_cls(st, "hst-stars");
            GtkWidget *ct = gtk_label_new(cnt_s);   hstore_add_cls(ct, "hst-sub");
            gtk_box_pack_start(GTK_BOX(srow), st, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(srow), ct, FALSE, FALSE, 0);
        } else {
            GtkWidget *sl = gtk_label_new("☆☆☆☆☆  No ratings yet");
            hstore_add_cls(sl, "hst-sub");
            gtk_box_pack_start(GTK_BOX(srow), sl, FALSE, FALSE, 0);
        }
        gtk_box_pack_start(GTK_BOX(meta), srow, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(hero), meta, TRUE, TRUE, 0);

    GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_valign(act, GTK_ALIGN_CENTER);
    const char *_dk = e->is_flatpak ? e->flatpak_id : e->id;
    bool _det_busy = (a->busy && a->busy_pkg[0] && strcmp(a->busy_pkg, _dk) == 0);
    if (_det_busy) {
        GtkWidget *pvb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        GtkWidget *bb = gtk_button_new_with_label("Installing...");
        hstore_add_cls(bb, "hst-btn-busy");
        gtk_widget_set_sensitive(bb, FALSE);
        GtkWidget *dpb = gtk_progress_bar_new();
        hstore_add_cls(dpb, "hst-inline");
        gtk_widget_set_size_request(dpb, 160, -1);
        gtk_box_pack_start(GTK_BOX(pvb), bb, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(pvb), dpb, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(act), pvb, FALSE, FALSE, 0);
        hstore_ui_bind_detail_prog(bb, dpb);
    } else if (!e->installed) {
        GtkWidget *bi = gtk_button_new_with_label("Install"); hstore_add_cls(bi, "hst-btn-pri");
        g_signal_connect(bi, "clicked", G_CALLBACK(on_det_install), a);
        gtk_box_pack_start(GTK_BOX(act), bi, FALSE, FALSE, 0);
    } else {
        if (e->update_avail) {
            GtkWidget *bu = gtk_button_new_with_label("Update"); hstore_add_cls(bu, "hst-btn-pri");
            g_signal_connect(bu, "clicked", G_CALLBACK(on_det_update), a);
            gtk_box_pack_start(GTK_BOX(act), bu, FALSE, FALSE, 0);
        }
        GtkWidget *bo = gtk_button_new_with_label("Open"); hstore_add_cls(bo, "hst-btn");
        g_signal_connect(bo, "clicked", G_CALLBACK(on_det_open), a);
        gtk_box_pack_start(GTK_BOX(act), bo, FALSE, FALSE, 0);
        if (e->is_protected) {
            gtk_box_pack_start(GTK_BOX(act), hstore_make_pill("Core System", "hst-pill-core"), FALSE, FALSE, 0);
        } else {
            GtkWidget *bd = gtk_button_new_with_label("Uninstall"); hstore_add_cls(bd, "hst-btn-del");
            g_signal_connect(bd, "clicked", G_CALLBACK(on_det_remove), a);
            gtk_box_pack_start(GTK_BOX(act), bd, FALSE, FALSE, 0);
        }
    }
    gtk_box_pack_end(GTK_BOX(hero), act, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(a->detail_box), hero, FALSE, FALSE, 0);

    /* Real Developer Screenshots Carousel (clickable lightbox) */
    if (has_det && a->detail_data.shot_cnt > 0) {
        GtkWidget *ssc = gtk_scrolled_window_new(NULL, NULL);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(ssc), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
        gtk_widget_set_size_request(ssc, -1, 248);
        GtkWidget *shb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        for (int i = 0; i < a->detail_data.shot_cnt; i++) {
            GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(a->detail_data.shot_paths[i], -1, 224, TRUE, NULL);
            if (!pb) continue;
            GtkWidget *eb = gtk_event_box_new();
            hstore_add_cls(eb, "hst-shot-frame");
            gtk_widget_add_events(eb, GDK_BUTTON_PRESS_MASK);
            char *pdup = g_strdup(a->detail_data.shot_paths[i]);
            g_object_set_data_full(G_OBJECT(eb), "sp", pdup, g_free);
            g_signal_connect(eb, "button-press-event", G_CALLBACK(on_shot_click), pdup);
            GtkWidget *im = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            gtk_container_add(GTK_CONTAINER(eb), im);
            gtk_box_pack_start(GTK_BOX(shb), eb, FALSE, FALSE, 0);
        }
        gtk_container_add(GTK_CONTAINER(ssc), shb);
        gtk_box_pack_start(GTK_BOX(a->detail_box), ssc, FALSE, FALSE, 2);
    }

    /* About Card */
    GtkWidget *dcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    hstore_add_cls(dcard, "hst-card");
    GtkWidget *dh = gtk_label_new("About");
    gtk_label_set_xalign(GTK_LABEL(dh), 0.0f); hstore_add_cls(dh, "hst-sec-title");
    const char *txt = (has_det && a->detail_data.full_desc[0]) ? a->detail_data.full_desc
                      : (e->desc[0] ? e->desc : "No description available.");
    GtkWidget *dl = gtk_label_new(txt);
    gtk_label_set_line_wrap(GTK_LABEL(dl), TRUE); gtk_label_set_xalign(GTK_LABEL(dl), 0.0f);
    hstore_add_cls(dl, "hst-cdesc");
    gtk_box_pack_start(GTK_BOX(dcard), dh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dcard), dl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(a->detail_box), dcard, FALSE, FALSE, 0);

    /* GNOME-Software-Style 4-Tile Info Strip */
    GtkWidget *tgrid = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(tgrid), TRUE);
    gtk_grid_set_column_spacing(GTK_GRID(tgrid), 10);
    const char *sz_v  = (has_det && a->detail_data.download_size[0]) ? a->detail_data.download_size : (e->is_flatpak ? "Flathub" : "Native C");
    const char *lic_v = (has_det && a->detail_data.license[0]) ? a->detail_data.license : "Open Source";
    const char *ver_v = (has_det && a->detail_data.version[0]) ? a->detail_data.version : (e->version[0] ? e->version : "Latest");
    gtk_grid_attach(GTK_GRID(tgrid), make_info_tile(sz_v,  "Download Size"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(tgrid), make_info_tile(lic_v, "License"),       1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(tgrid), make_info_tile(e->is_flatpak ? "Flathub" : "Hikmah OS", "Source"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(tgrid), make_info_tile(ver_v, "Version"),       3, 0, 1, 1);
    gtk_box_pack_start(GTK_BOX(a->detail_box), tgrid, FALSE, FALSE, 0);

    /* Real ODRS User Reviews Section */
    if (e->is_flatpak && has_det) {
        GtkWidget *rh = gtk_label_new("User Reviews");
        gtk_label_set_xalign(GTK_LABEL(rh), 0.0f); hstore_add_cls(rh, "hst-sec-title");
        gtk_box_pack_start(GTK_BOX(a->detail_box), rh, FALSE, FALSE, 2);
        if (a->detail_data.rev_cnt == 0) {
            GtkWidget *nr = gtk_label_new("No user reviews submitted on ODRS yet for this app.");
            gtk_label_set_xalign(GTK_LABEL(nr), 0.0f); hstore_add_cls(nr, "hst-sub");
            gtk_box_pack_start(GTK_BOX(a->detail_box), nr, FALSE, FALSE, 0);
        } else {
            for (int i = 0; i < a->detail_data.rev_cnt; i++) {
                const StoreReview *rv = &a->detail_data.reviews[i];
                GtkWidget *rc = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4); hstore_add_cls(rc, "hst-card");
                GtkWidget *rhdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
                char st[32]; hstore_format_stars(rv->stars, st, sizeof(st));
                GtkWidget *stl = gtk_label_new(st); hstore_add_cls(stl, "hst-stars");
                GtkWidget *sum = gtk_label_new(rv->summary[0] ? rv->summary : "Review");
                gtk_label_set_xalign(GTK_LABEL(sum), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(sum), PANGO_ELLIPSIZE_END);
                hstore_add_cls(sum, "hst-cname");
                GtkWidget *usr = gtk_label_new(rv->user); hstore_add_cls(usr, "hst-sub");
                gtk_box_pack_start(GTK_BOX(rhdr), stl, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(rhdr), sum, TRUE, TRUE, 0);
                gtk_box_pack_end(GTK_BOX(rhdr), usr, FALSE, FALSE, 0);
                gtk_box_pack_start(GTK_BOX(rc), rhdr, FALSE, FALSE, 0);
                if (rv->body[0]) {
                    GtkWidget *bd = gtk_label_new(rv->body);
                    gtk_label_set_line_wrap(GTK_LABEL(bd), TRUE); gtk_label_set_xalign(GTK_LABEL(bd), 0.0f);
                    hstore_add_cls(bd, "hst-cdesc");
                    gtk_box_pack_start(GTK_BOX(rc), bd, FALSE, FALSE, 0);
                }
                gtk_box_pack_start(GTK_BOX(a->detail_box), rc, FALSE, FALSE, 0);
            }
        }
    }

    gtk_widget_show_all(a->detail_box);
    gtk_stack_set_visible_child_name(GTK_STACK(a->main_stack), "detail");
}
