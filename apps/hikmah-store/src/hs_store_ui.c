#include "hikmah-store.h"

typedef enum { JOB_FETCH = 0, JOB_INSTALL = 1, JOB_REMOVE = 2, JOB_UPDATE_ALL = 3 } StoreJobKind;
typedef struct { StoreApp *app; StoreJobKind kind; StoreAppEntry entry; bool ok; char msg[256]; } StoreJob;

static void rebuild_grid(StoreApp *app);
static void update_sidebar_counts(StoreApp *app);
static void start_job(StoreApp *app, StoreJobKind kind, const StoreAppEntry *e);

static void apply_css(StoreApp *app) {
    bool dk = app->sys_dark;
    const char *bg   = dk ? "#10141c" : "#f3f6fb";
    const char *side = dk ? "#151a24" : "#e9eef7";
    const char *card = dk ? "#1a202d" : "#ffffff";
    const char *hv   = dk ? "#21293a" : "#f1f5fb";
    const char *fg   = dk ? "#f1f5f9" : "#141821";
    const char *sub  = dk ? "#94a3b8" : "#5d6678";
    const char *bdr  = dk ? "#283142" : "#d3dce9";
    const char *acc  = app->accent_hex[0] ? app->accent_hex : HSTORE_DEFAULT_ACCENT;
    const char *afg  = app->accent_is_light ? "#0b111c" : "#ffffff";

    gchar *css = g_strdup_printf(
        "window.hst-win { background-color: %s; color: %s; }\n"
        ".hst-side { background-color: %s; border-right: 1px solid %s; padding: 14px 10px; }\n"
        ".hst-brand { font-size: 16px; font-weight: 800; color: %s; }\n"
        ".hst-brand-sub { font-size: 11px; font-weight: 600; color: %s; }\n"
        "button.hst-nav { background-color: transparent; background-image: none; color: %s;\n"
        "  border: none; border-radius: 10px; padding: 8px 12px; font-size: 13px;\n"
        "  font-weight: 600; min-height: 36px; }\n"
        "button.hst-nav:hover { background-color: %s; color: %s; }\n"
        "button.hst-nav-on, button.hst-nav-on:hover { background-color: %s; color: %s; }\n"
        ".hst-top { padding: 14px 18px 10px 18px; border-bottom: 1px solid %s; }\n"
        ".hst-title { font-size: 19px; font-weight: 800; color: %s; }\n"
        ".hst-sub { font-size: 12px; color: %s; }\n"
        ".hst-search { background-color: %s; color: %s; border: 1px solid %s;\n"
        "  border-radius: 999px; min-height: 34px; min-width: 230px; padding: 0 12px; }\n"
        ".hst-search:focus { border-color: %s; }\n"
        ".hst-card { background-color: %s; border: 1px solid %s; border-radius: 13px; padding: 14px; }\n"
        ".hst-card:hover { background-color: %s; border-color: %s; }\n"
        ".hst-icon-well { background-color: %s; border: 1px solid %s; border-radius: 12px;\n"
        "  padding: 8px; min-width: 44px; min-height: 44px; }\n"
        ".hst-app-name { font-size: 14.5px; font-weight: 700; color: %s; }\n"
        ".hst-app-desc { font-size: 12px; color: %s; }\n"
        ".hst-pill { background-color: rgba(148,163,184,0.14); color: %s;\n"
        "  border-radius: 6px; padding: 2px 7px; font-size: 10.5px; font-weight: 700; }\n"
        ".hst-pill-core { background-color: rgba(56,189,248,0.16); color: #38bdf8;\n"
        "  border-radius: 6px; padding: 2px 7px; font-size: 10.5px; font-weight: 700; }\n"
        ".hst-pill-ok { background-color: rgba(34,197,94,0.16); color: #4ade80;\n"
        "  border-radius: 6px; padding: 2px 8px; font-size: 11px; font-weight: 700; }\n"
        ".hst-pill-upd { background-color: rgba(245,158,11,0.18); color: #fbbf24;\n"
        "  border-radius: 6px; padding: 2px 8px; font-size: 11px; font-weight: 700; }\n"
        "button.hst-btn-pri { background-color: %s; background-image: none; color: %s;\n"
        "  border: none; border-radius: 9px; padding: 6px 14px; font-size: 12px;\n"
        "  font-weight: 700; min-height: 31px; }\n"
        "button.hst-btn-pri:hover { opacity: 0.90; }\n"
        "button.hst-btn-sec { background-color: %s; background-image: none; color: %s;\n"
        "  border: 1px solid %s; border-radius: 9px; padding: 6px 12px; font-size: 12px;\n"
        "  font-weight: 600; min-height: 31px; }\n"
        "button.hst-btn-sec:hover { border-color: %s; color: %s; }\n"
        "button.hst-btn-del { background-color: transparent; background-image: none; color: %s;\n"
        "  border: 1px solid %s; border-radius: 9px; padding: 5px 9px; min-height: 31px; }\n"
        "button.hst-btn-del:hover { background-color: rgba(239,68,68,0.18); color: #f87171;\n"
        "  border-color: rgba(239,68,68,0.45); }\n"
        ".hst-foot { background-color: %s; border-top: 1px solid %s; padding: 7px 16px; }\n"
        ".hst-foot-lbl { font-size: 11.5px; color: %s; font-weight: 600; }\n"
        "progressbar.hst-prog trough { background-color: rgba(148,163,184,0.2);\n"
        "  min-height: 5px; border-radius: 99px; border: none; }\n"
        "progressbar.hst-prog progress { background-color: %s; min-height: 5px;\n"
        "  border-radius: 99px; border: none; }\n"
        ".hst-empty { color: %s; font-size: 13.5px; padding: 56px 24px; }\n"
        "button:focus, entry:focus { outline: none; }\n",
        bg, fg, side, bdr, fg, sub, sub, hv, fg, acc, afg,
        bdr, fg, sub, card, fg, bdr, acc, card, bdr, hv, acc, side, bdr,
        fg, sub, sub, acc, afg, hv, fg, bdr, acc, fg, sub, bdr,
        side, bdr, sub, acc, sub
    );
    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *s = gdk_screen_get_default();
        if (s) gtk_style_context_add_provider_for_screen(s, GTK_STYLE_PROVIDER(app->css_prov),
                                                         GTK_STYLE_PROVIDER_PRIORITY_USER + 15);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
}

static gboolean on_pulse_tick(gpointer d) {
    StoreApp *a = (StoreApp *)d;
    if (!a->busy) { gtk_widget_hide(a->prog_bar); return G_SOURCE_REMOVE; }
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(a->prog_bar));
    return G_SOURCE_CONTINUE;
}

static gboolean on_job_done_idle(gpointer d) {
    StoreJob *j = (StoreJob *)d;
    StoreApp *a = j->app;
    a->busy = false; a->busy_pkg[0] = '\0';
    gtk_widget_hide(a->prog_bar);
    gtk_widget_set_sensitive(a->btn_refresh, TRUE);
    gtk_widget_set_sensitive(a->btn_update_all, TRUE);
    gtk_label_set_text(GTK_LABEL(a->lbl_status), j->msg);
    update_sidebar_counts(a);
    rebuild_grid(a);
    free(j);
    return G_SOURCE_REMOVE;
}

static void *job_thread_fn(void *arg) {
    StoreJob *j = (StoreJob *)arg;
    StoreApp *a = j->app;
    if (j->kind == JOB_FETCH)       j->ok = hstore_fetch_catalog(a, j->msg, sizeof(j->msg));
    else if (j->kind == JOB_INSTALL) j->ok = hstore_install_or_update(a, &j->entry, j->msg, sizeof(j->msg));
    else if (j->kind == JOB_REMOVE)  j->ok = hstore_remove_pkg(a, &j->entry, j->msg, sizeof(j->msg));
    else if (j->kind == JOB_UPDATE_ALL) {
        int done = 0, fail = 0;
        for (int i = 0; i < a->app_cnt; i++) {
            if (a->apps[i].installed && a->apps[i].update_avail) {
                char em[160] = "";
                if (hstore_install_or_update(a, &a->apps[i], em, sizeof(em))) done++;
                else fail++;
            }
        }
        j->ok = (fail == 0);
        snprintf(j->msg, sizeof(j->msg), "Updated %d app(s)%s",
                 done, fail ? " (some skipped)" : " — all up to date!");
    }
    g_idle_add(on_job_done_idle, j);
    return NULL;
}

static void start_job(StoreApp *a, StoreJobKind kind, const StoreAppEntry *e) {
    if (a->busy) return;
    StoreJob *j = calloc(1, sizeof(StoreJob));
    if (!j) return;
    j->app = a; j->kind = kind;
    if (e) j->entry = *e;
    a->busy = true;
    snprintf(a->busy_pkg, sizeof(a->busy_pkg), "%s", e ? e->id : "");
    gtk_widget_set_sensitive(a->btn_refresh, FALSE);
    gtk_widget_set_sensitive(a->btn_update_all, FALSE);

    char st[192];
    if (kind == JOB_FETCH)        snprintf(st, sizeof(st), "Syncing catalog from GitHub...");
    else if (kind == JOB_INSTALL) snprintf(st, sizeof(st), "%s %s v%s...",
                                           (e && e->installed) ? "Updating" : "Installing", e ? e->name : "", e ? e->version : "");
    else if (kind == JOB_REMOVE)  snprintf(st, sizeof(st), "Removing %s...", e ? e->name : "");
    else                          snprintf(st, sizeof(st), "Updating all outdated Hikmah apps...");

    gtk_label_set_text(GTK_LABEL(a->lbl_status), st);
    gtk_widget_show(a->prog_bar);
    g_timeout_add(90, on_pulse_tick, a);
    pthread_t th;
    if (pthread_create(&th, NULL, job_thread_fn, j) == 0) pthread_detach(th);
    else { a->busy = false; free(j); }
}

static bool matches_cat(const StoreAppEntry *e, int c) {
    if (c == 0) return true;
    if (c == 1) return strcasestr(e->category, "system") != NULL;
    if (c == 2) return strcasestr(e->category, "util") != NULL;
    if (c == 3) return strcasestr(e->category, "media") || strcasestr(e->category, "graphic") || strcasestr(e->category, "video");
    if (c == 4) return e->installed;
    if (c == 5) return e->installed && e->update_avail;
    return true;
}

static void on_install(GtkButton *b, gpointer d) {
    StoreApp *a = (StoreApp *)d; int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "app-idx"));
    if (i >= 0 && i < a->app_cnt) start_job(a, JOB_INSTALL, &a->apps[i]);
}
static void on_remove(GtkButton *b, gpointer d) {
    StoreApp *a = (StoreApp *)d; int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "app-idx"));
    if (i >= 0 && i < a->app_cnt) start_job(a, JOB_REMOVE, &a->apps[i]);
}
static void on_launch(GtkButton *b, gpointer d) {
    (void)d; const char *bin = (const char *)g_object_get_data(G_OBJECT(b), "app-bin");
    if (bin && bin[0]) { gchar *av[] = { (gchar *)bin, NULL }; g_spawn_async(NULL, av, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL); }
}

static void update_sidebar_counts(StoreApp *a) {
    int upd = 0, inst = 0;
    for (int i = 0; i < a->app_cnt; i++) {
        if (a->apps[i].installed) inst++;
        if (a->apps[i].installed && a->apps[i].update_avail) upd++;
    }
    if (a->btn_update_all) {
        if (upd > 0) {
            char ub[48]; snprintf(ub, sizeof(ub), "Update All (%d)", upd);
            gtk_button_set_label(GTK_BUTTON(a->btn_update_all), ub);
            gtk_widget_show(a->btn_update_all);
        } else gtk_widget_hide(a->btn_update_all);
    }
    static const char *t[6] = { "All Hikmah Apps", "System Components", "Utilities & Tools",
                                "Media & Graphics", "Installed Apps", "Available Updates" };
    gtk_label_set_text(GTK_LABEL(a->lbl_header_title), t[a->active_cat]);
    char sub[128]; snprintf(sub, sizeof(sub), "%d apps in catalog  •  %d installed  •  %d update(s)", a->app_cnt, inst, upd);
    gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);
}

static void add_pill(GtkWidget *box, const char *txt, const char *cls) {
    GtkWidget *l = gtk_label_new(txt);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), cls);
    gtk_box_pack_start(GTK_BOX(box), l, FALSE, FALSE, 0);
}

static void rebuild_grid(StoreApp *a) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(a->apps_flow));
    for (GList *l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    const char *q = a->search_entry ? gtk_entry_get_text(GTK_ENTRY(a->search_entry)) : "";
    int shown = 0;
    for (int i = 0; i < a->app_cnt; i++) {
        const StoreAppEntry *e = &a->apps[i];
        if (!matches_cat(e, a->active_cat)) continue;
        if (q && q[0] && !strcasestr(e->name, q) && !strcasestr(e->id, q) &&
            !strcasestr(e->desc, q) && !strcasestr(e->category, q)) continue;

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
        gtk_widget_set_size_request(card, 290, 152);
        gtk_widget_set_valign(card, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "hst-card");

        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        GtkWidget *well = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_set_valign(well, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(well), "hst-icon-well");
        GtkWidget *ic = hstore_make_app_badge_icon(a, e->id, e->category);
        gtk_widget_set_halign(ic, GTK_ALIGN_CENTER); gtk_widget_set_valign(ic, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(well), ic, TRUE, TRUE, 0);

        GtkWidget *meta = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        GtkWidget *nm = gtk_label_new(e->name);
        gtk_label_set_xalign(GTK_LABEL(nm), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(nm), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(nm), "hst-app-name");

        GtkWidget *pills = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
        char vb[40]; snprintf(vb, sizeof(vb), "v%s", e->version);
        add_pill(pills, vb, "hst-pill");
        add_pill(pills, e->category, "hst-pill");
        if (e->size_str[0]) add_pill(pills, e->size_str, "hst-pill");

        gtk_box_pack_start(GTK_BOX(meta), nm, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(meta), pills, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(top), well, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(top), meta, TRUE, TRUE, 0);

        GtkWidget *desc = gtk_label_new(e->desc);
        gtk_label_set_xalign(GTK_LABEL(desc), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(desc), TRUE);
        gtk_label_set_lines(GTK_LABEL(desc), 2);
        gtk_label_set_ellipsize(GTK_LABEL(desc), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(desc), "hst-app-desc");

        GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        if (e->is_protected) add_pill(act, "Core System", "hst-pill-core");
        else if (e->installed && e->update_avail) {
            char ub[80]; snprintf(ub, sizeof(ub), "v%s -> v%s", e->installed_ver, e->version);
            add_pill(act, ub, "hst-pill-upd");
        } else if (e->installed) add_pill(act, "Installed", "hst-pill-ok");

        if (!e->installed) {
            GtkWidget *bi = hstore_make_icon_btn(ST_IC_DOWNLOAD, "Install", 14);
            gtk_style_context_add_class(gtk_widget_get_style_context(bi), "hst-btn-pri");
            g_object_set_data(G_OBJECT(bi), "app-idx", GINT_TO_POINTER(i));
            g_signal_connect(bi, "clicked", G_CALLBACK(on_install), a);
            gtk_box_pack_end(GTK_BOX(act), bi, FALSE, FALSE, 0);
        } else {
            if (!e->is_protected) {
                GtkWidget *bd = hstore_make_icon_btn(ST_IC_TRASH, NULL, 14);
                gtk_widget_set_tooltip_text(bd, "Uninstall");
                gtk_style_context_add_class(gtk_widget_get_style_context(bd), "hst-btn-del");
                g_object_set_data(G_OBJECT(bd), "app-idx", GINT_TO_POINTER(i));
                g_signal_connect(bd, "clicked", G_CALLBACK(on_remove), a);
                gtk_box_pack_end(GTK_BOX(act), bd, FALSE, FALSE, 0);
            }
            if (e->update_avail) {
                GtkWidget *bu = hstore_make_icon_btn(ST_IC_DOWNLOAD, "Update", 14);
                gtk_style_context_add_class(gtk_widget_get_style_context(bu), "hst-btn-pri");
                g_object_set_data(G_OBJECT(bu), "app-idx", GINT_TO_POINTER(i));
                g_signal_connect(bu, "clicked", G_CALLBACK(on_install), a);
                gtk_box_pack_end(GTK_BOX(act), bu, FALSE, FALSE, 0);
            } else {
                char bp[128]; snprintf(bp, sizeof(bp), "/usr/bin/%s", e->id);
                if (access(bp, X_OK) == 0 && strcmp(e->id, "hikmah-taskbar") &&
                    strcmp(e->id, "hikmah-startmenu") && strcmp(e->id, "hikmah-controlcenter") &&
                    strcmp(e->id, "hikmah-store")) {
                    GtkWidget *bo = gtk_button_new_with_label("Open");
                    gtk_widget_set_can_focus(bo, FALSE);
                    gtk_style_context_add_class(gtk_widget_get_style_context(bo), "hst-btn-sec");
                    g_object_set_data(G_OBJECT(bo), "app-bin", (gpointer)e->id);
                    g_signal_connect(bo, "clicked", G_CALLBACK(on_launch), a);
                    gtk_box_pack_end(GTK_BOX(act), bo, FALSE, FALSE, 0);
                }
            }
        }
        gtk_box_pack_start(GTK_BOX(card), top, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(card), desc, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(card), act, FALSE, FALSE, 0);
        gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), card, -1);
        GtkWidget *fbc = gtk_widget_get_parent(card);
        if (fbc) { gtk_widget_set_valign(fbc, GTK_ALIGN_START); gtk_widget_set_vexpand(fbc, FALSE); }
        shown++;
    }
    if (shown == 0) {
        GtkWidget *el = gtk_label_new(a->active_cat == 5
            ? "All installed Hikmah OS apps are up to date!" : "No apps match this filter.");
        gtk_style_context_add_class(gtk_widget_get_style_context(el), "hst-empty");
        gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), el, -1);
    }
    gtk_widget_show_all(a->apps_flow);
}

static void select_cat(StoreApp *a, int c) {
    a->active_cat = c;
    for (int i = 0; i < 6; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(a->sidebar_btns[i]);
        if (i == c) gtk_style_context_add_class(sc, "hst-nav-on");
        else        gtk_style_context_remove_class(sc, "hst-nav-on");
        gtk_widget_queue_draw(a->sidebar_btns[i]);
    }
    update_sidebar_counts(a);
    rebuild_grid(a);
}

static void on_nav(GtkButton *b, gpointer d) {
    select_cat((StoreApp *)d, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "nav-idx")));
}
static gboolean on_sclick(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)ev; (void)d; gtk_widget_set_can_focus(w, TRUE); gtk_widget_grab_focus(w); return FALSE;
}
static void on_ref(GtkButton *b, gpointer d)    { (void)b; start_job((StoreApp *)d, JOB_FETCH, NULL); }
static void on_updall(GtkButton *b, gpointer d) { (void)b; start_job((StoreApp *)d, JOB_UPDATE_ALL, NULL); }
static void on_schg(GtkSearchEntry *s, gpointer d) { (void)s; rebuild_grid((StoreApp *)d); }

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    static StoreApp app;
    memset(&app, 0, sizeof(app));
    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,    sizeof(app.home_dir),    "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.sys_conf,    sizeof(app.sys_conf),    "%s/.config/hikmah/taskbar.conf", app.home_dir);
    snprintf(app.local_store, sizeof(app.local_store), "%s/hikmahstore", app.home_dir);
    char c1[600]; snprintf(c1, sizeof(c1), "%s/.cache", app.home_dir); mkdir(c1, 0755);
    snprintf(app.cache_dir,   sizeof(app.cache_dir),   "%s/hikmah-store", c1); mkdir(app.cache_dir, 0755);

    hstore_load_theme(&app); hstore_load_protected_list(&app); apply_css(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.win), "hst-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Hikmah Store");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 1040, 660);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-store");
    g_signal_connect(app.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *body  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *side  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(side, 210, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(side), "hst-side");

    GtkWidget *bh = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
    gtk_widget_set_margin_bottom(bh, 14);
    gtk_box_pack_start(GTK_BOX(bh), hstore_make_icon(ST_IC_STORE, 22), FALSE, FALSE, 4);
    GtkWidget *bv = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *bl = gtk_label_new("Hikmah Store"); gtk_label_set_xalign(GTK_LABEL(bl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(bl), "hst-brand");
    GtkWidget *bs = gtk_label_new("Hikmah OS 2.0 Repo"); gtk_label_set_xalign(GTK_LABEL(bs), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(bs), "hst-brand-sub");
    gtk_box_pack_start(GTK_BOX(bv), bl, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(bv), bs, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bh), bv, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(side), bh, FALSE, FALSE, 0);

    const StoreIconKind nics[6] = { ST_IC_ALL, ST_IC_SYSTEM, ST_IC_UTILS, ST_IC_MEDIA, ST_IC_INSTALLED, ST_IC_UPDATES };
    const char *nlbls[6] = { "All Apps", "System", "Utilities", "Media & Graphics", "Installed", "Updates" };
    for (int i = 0; i < 6; i++) {
        app.sidebar_btns[i] = hstore_make_icon_btn(nics[i], nlbls[i], 16);
        gtk_style_context_add_class(gtk_widget_get_style_context(app.sidebar_btns[i]), "hst-nav");
        g_object_set_data(G_OBJECT(app.sidebar_btns[i]), "nav-idx", GINT_TO_POINTER(i));
        g_signal_connect(app.sidebar_btns[i], "clicked", G_CALLBACK(on_nav), &app);
        gtk_box_pack_start(GTK_BOX(side), app.sidebar_btns[i], FALSE, FALSE, 0);
    }

    GtkWidget *mvb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(top), "hst-top");

    GtkWidget *th = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    app.lbl_header_title = gtk_label_new("All Hikmah Apps"); gtk_label_set_xalign(GTK_LABEL(app.lbl_header_title), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_header_title), "hst-title");
    app.lbl_header_sub = gtk_label_new("Loading catalog..."); gtk_label_set_xalign(GTK_LABEL(app.lbl_header_sub), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_header_sub), "hst-sub");
    gtk_box_pack_start(GTK_BOX(th), app.lbl_header_title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(th), app.lbl_header_sub, FALSE, FALSE, 0);

    app.search_entry = gtk_search_entry_new();
    gtk_widget_set_can_focus(app.search_entry, FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search Hikmah apps...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.search_entry), "hst-search");
    g_signal_connect(app.search_entry, "button-press-event", G_CALLBACK(on_sclick), &app);
    g_signal_connect(app.search_entry, "search-changed",     G_CALLBACK(on_schg),   &app);

    app.btn_update_all = gtk_button_new_with_label("Update All");
    gtk_widget_set_can_focus(app.btn_update_all, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_update_all), "hst-btn-pri");
    g_signal_connect(app.btn_update_all, "clicked", G_CALLBACK(on_updall), &app);

    app.btn_refresh = hstore_make_icon_btn(ST_IC_REFRESH, "Refresh", 14);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_refresh), "hst-btn-sec");
    g_signal_connect(app.btn_refresh, "clicked", G_CALLBACK(on_ref), &app);

    gtk_box_pack_start(GTK_BOX(top), th, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(top), app.btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top), app.btn_update_all, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top), app.search_entry, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app.apps_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app.apps_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app.apps_flow), TRUE);
    gtk_widget_set_valign(app.apps_flow, GTK_ALIGN_START);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app.apps_flow), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app.apps_flow), 3);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app.apps_flow), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app.apps_flow), 12);
    gtk_container_set_border_width(GTK_CONTAINER(app.apps_flow), 16);
    gtk_container_add(GTK_CONTAINER(sc), app.apps_flow);

    gtk_box_pack_start(GTK_BOX(mvb), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(mvb), sc,  TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(body), side, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), mvb,  TRUE,  TRUE,  0);

    app.status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.status_bar), "hst-foot");
    app.lbl_status = gtk_label_new("Ready"); gtk_label_set_xalign(GTK_LABEL(app.lbl_status), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_status), "hst-foot-lbl");
    app.prog_bar = gtk_progress_bar_new();
    gtk_widget_set_size_request(app.prog_bar, 160, -1);
    gtk_widget_set_valign(app.prog_bar, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.prog_bar), "hst-prog");
    gtk_box_pack_start(GTK_BOX(app.status_bar), app.lbl_status, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.status_bar), app.prog_bar, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(outer), body, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(outer), app.status_bar, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(app.win), outer);

    gtk_widget_show_all(app.win);
    gtk_widget_hide(app.prog_bar);
    gtk_widget_hide(app.btn_update_all);
    gtk_window_set_focus(GTK_WINDOW(app.win), NULL);

    select_cat(&app, 0);
    start_job(&app, JOB_FETCH, NULL);
    gtk_main();
    return 0;
}
