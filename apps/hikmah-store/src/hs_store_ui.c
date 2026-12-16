#include "hikmah-store.h"

typedef enum { JOB_REFRESH, JOB_INSTALL, JOB_UPDATE, JOB_REMOVE, JOB_UPDATE_ALL, JOB_FP_SEARCH, JOB_FP_INFO } StoreJobKind;
typedef struct {
    StoreApp *app; StoreJobKind kind; StoreAppEntry entry; char query[128];
    bool ok; char msg[256]; char info_ver[64], info_dl[64], info_lic[64], info_rt[96];
} StoreJob;
typedef struct { StoreApp *app; StoreAppEntry entry; } EntryActionCtx;

static const char *g_fp_cats[]  = { "All", "Internet", "Media & Graphics", "Productivity", "Developer", "Utilities", "Games" };
static const int   g_fp_ncats   = 7;
static const char *g_hik_cats[] = { "All", "System", "Utilities", "Media & Graphics" };
static const int   g_hik_ncats  = 4;
static bool g_ignore_combo = false;
static guint g_pulse_timer = 0;

static void rebuild_grid(StoreApp *a);
static void rebuild_category_bar(StoreApp *a);
static void update_sidebar_counts(StoreApp *a);
static void open_app_detail(StoreApp *a, const StoreAppEntry *e);
static void close_app_detail(StoreApp *a);
static void set_drawer_open(StoreApp *a, bool open);
static void start_job(StoreApp *a, StoreJobKind kind, const StoreAppEntry *e, const char *q);

static void add_cls(GtkWidget *w, const char *c) { gtk_style_context_add_class(gtk_widget_get_style_context(w), c); }
static GtkWidget *make_pill(const char *txt, const char *cls) { GtkWidget *l = gtk_label_new(txt); add_cls(l, cls); return l; }

static void apply_css(StoreApp *a) {
    const char *bg = a->sys_dark ? "#0d1117" : "#f3f6fb", *sbg = a->sys_dark ? "#121824" : "#e8eef7";
    const char *cbg = a->sys_dark ? "#161d2b" : "#ffffff", *cbd = a->sys_dark ? "rgba(255,255,255,0.09)" : "rgba(15,23,42,0.10)";
    const char *fg = a->sys_dark ? "#f1f5f9" : "#0f172a", *sfg = a->sys_dark ? "#94a3b8" : "#475569";
    const char *hov = a->sys_dark ? "rgba(255,255,255,0.08)" : "rgba(15,23,42,0.06)";
    const char *acc = a->accent_hex[0] ? a->accent_hex : HSTORE_DEFAULT_ACCENT;
    const char *afg = a->accent_is_light ? "#0f172a" : "#ffffff";
    char css[3800];
    snprintf(css, sizeof(css),
        "window.hst-win { background-color: %s; color: %s; }\n"
        ".hst-side { background-color: %s; border-right: 1px solid %s; padding: 14px 10px; }\n"
        ".hst-scrim { background-color: rgba(0,0,0,0.52); }\n"
        ".hst-brand { font-size: 16px; font-weight: 800; color: %s; }\n"
        ".hst-sub { font-size: 11.5px; color: %s; }\n"
        ".hst-htitle { font-size: 20px; font-weight: 800; color: %s; }\n"
        "button.hst-nav { background: transparent; background-image: none; color: %s; border: none; border-radius: 10px; padding: 9px 12px; font-weight: 600; font-size: 13px; }\n"
        "button.hst-nav:hover { background-color: %s; }\n"
        "button.hst-nav-on, button.hst-nav-on:hover { background-color: %s; color: %s; }\n"
        ".hst-badge-cnt { background-color: rgba(148,163,184,0.22); color: %s; border-radius: 999px; padding: 1px 7px; font-size: 11px; font-weight: 700; }\n"
        "button.hst-cat-pill { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 999px; padding: 5px 13px; font-size: 12px; font-weight: 600; }\n"
        "button.hst-cat-pill:hover { background-color: %s; }\n"
        "button.hst-cat-on, button.hst-cat-on:hover { background-color: %s; color: %s; border-color: %s; }\n"
        "entry.hst-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 6px 14px; font-size: 13px; min-height: 34px; }\n"
        "entry.hst-search:focus { border-color: %s; }\n"
        ".hst-card { background-color: %s; border: 1px solid %s; border-radius: 14px; padding: 14px; }\n"
        ".hst-card:hover { border-color: %s; }\n"
        ".hst-cname { font-size: 14.5px; font-weight: 700; color: %s; }\n"
        ".hst-cdesc { font-size: 12px; color: %s; }\n"
        ".hst-pill { background-color: rgba(148,163,184,0.16); color: %s; border-radius: 6px; padding: 2px 7px; font-size: 11px; font-weight: 600; }\n"
        ".hst-pill-fp { background-color: rgba(56,189,248,0.18); color: #38bdf8; border-radius: 6px; padding: 2px 7px; font-size: 11px; font-weight: 700; }\n"
        ".hst-pill-ok { background-color: rgba(34,197,94,0.18); color: #4ade80; border-radius: 6px; padding: 3px 9px; font-size: 11.5px; font-weight: 700; }\n"
        ".hst-pill-core { background-color: rgba(59,130,246,0.20); color: #60a5fa; border-radius: 6px; padding: 3px 9px; font-size: 11.5px; font-weight: 700; }\n"
        "button.hst-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 9px; padding: 6px 13px; font-size: 12.5px; font-weight: 700; }\n"
        "button.hst-btn:hover { background-color: %s; }\n"
        "button.hst-btn-pri { background-color: %s; background-image: none; color: %s; border: none; border-radius: 9px; padding: 6px 14px; font-size: 12.5px; font-weight: 700; }\n"
        "button.hst-btn-del { background-color: rgba(239,68,68,0.14); background-image: none; color: #f87171; border: 1px solid rgba(239,68,68,0.28); border-radius: 9px; padding: 6px 10px; font-weight: 700; }\n"
        "button.hst-btn-del:hover { background-color: rgba(239,68,68,0.28); color: #fff; }\n"
        ".hst-status { background-color: %s; border-top: 1px solid %s; padding: 7px 14px; }\n"
        "scrollbar.vertical trough { background: transparent; min-width: 7px; }\n"
        "scrollbar.horizontal trough { background: transparent; min-height: 7px; }\n"
        "scrollbar.vertical slider { background-color: rgba(148,163,184,0.38); border-radius: 4px; min-width: 5px; min-height: 28px; }\n"
        "scrollbar.horizontal slider { background-color: rgba(148,163,184,0.38); border-radius: 4px; min-width: 28px; min-height: 5px; }\n"
        "button:focus { outline: none; }\n",
        bg, fg, sbg, cbd, fg, sfg, fg, fg, hov, acc, afg, fg,
        cbg, fg, cbd, hov, acc, afg, acc, cbg, fg, cbd, acc,
        cbg, cbd, acc, fg, sfg, sfg, cbg, fg, cbd, hov, acc, afg, sbg, cbd);
    if (!a->css_prov) {
        a->css_prov = gtk_css_provider_new();
        GdkScreen *s = gdk_screen_get_default();
        if (s) gtk_style_context_add_provider_for_screen(s, GTK_STYLE_PROVIDER(a->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 20);
    }
    gtk_css_provider_load_from_data(a->css_prov, css, -1, NULL);
}

static void launch_app(const StoreAppEntry *e) {
    if (!e || !e->id[0]) return;
    if (e->is_flatpak) { hstore_fp_launch(e); return; }
    gchar *q = g_shell_quote(e->id);
    gchar *cmd = g_strdup_printf("(%s >/dev/null 2>&1 &) || (gtk-launch %s >/dev/null 2>&1 &)", q, q);
    gchar *av[] = { "/bin/sh", "-c", cmd, NULL };
    g_spawn_async(NULL, av, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    g_free(cmd); g_free(q);
}

static gboolean on_pulse_tick(gpointer d) {
    StoreApp *a = d;
    if (!a->busy) { g_pulse_timer = 0; return G_SOURCE_REMOVE; }
    gtk_progress_bar_pulse(GTK_PROGRESS_BAR(a->prog_bar));
    return G_SOURCE_CONTINUE;
}

static void set_busy(StoreApp *a, bool b, const char *msg) {
    a->busy = b;
    if (msg && a->lbl_status) gtk_label_set_text(GTK_LABEL(a->lbl_status), msg);
    if (a->btn_refresh)    gtk_widget_set_sensitive(a->btn_refresh, !b);
    if (a->btn_update_all) gtk_widget_set_sensitive(a->btn_update_all, !b);
    if (b) { gtk_widget_show(a->prog_bar); if (!g_pulse_timer) g_pulse_timer = g_timeout_add(75, on_pulse_tick, a); }
    else gtk_widget_hide(a->prog_bar);
}

static gboolean on_job_done_idle(gpointer d) {
    StoreJob *j = d; StoreApp *a = j->app;
    if (j->kind == JOB_FP_INFO) {
        if (j->ok && a->in_detail && a->detail_entry.is_flatpak && !strcmp(a->detail_entry.flatpak_id, j->entry.flatpak_id)) {
            if (j->info_ver[0]) snprintf(a->detail_entry.version,  sizeof(a->detail_entry.version),  "%.31s", j->info_ver);
            if (j->info_dl[0])  snprintf(a->detail_entry.size_str, sizeof(a->detail_entry.size_str), "%.31s", j->info_dl);
            if (j->info_lic[0]) snprintf(a->detail_entry.license,  sizeof(a->detail_entry.license),  "%.63s", j->info_lic);
            if (j->info_rt[0])  snprintf(a->detail_entry.runtime,  sizeof(a->detail_entry.runtime),  "%.95s", j->info_rt);
            open_app_detail(a, &a->detail_entry);
        }
        g_free(j); return G_SOURCE_REMOVE;
    }
    a->busy_pkg[0] = '\0';
    set_busy(a, false, j->msg[0] ? j->msg : (j->ok ? "Ready" : "Action failed"));
    update_sidebar_counts(a);
    rebuild_grid(a);
    if (a->in_detail) {
        if (a->detail_entry.is_flatpak) {
            for (int i = 0; i < a->fp_cnt; i++)
                if (!strcmp(a->fp_apps[i].flatpak_id, a->detail_entry.flatpak_id)) { a->detail_entry = a->fp_apps[i]; break; }
        } else {
            for (int i = 0; i < a->app_cnt; i++)
                if (!strcmp(a->apps[i].id, a->detail_entry.id)) { a->detail_entry = a->apps[i]; break; }
        }
        open_app_detail(a, &a->detail_entry);
    }
    g_free(j); return G_SOURCE_REMOVE;
}

static void *worker_thread(void *arg) {
    StoreJob *j = arg; StoreApp *a = j->app; char err[256] = "";
    if (j->kind == JOB_REFRESH) {
        bool ok = hstore_fetch_catalog(a, err, sizeof(err));
        hstore_refresh_installed_state(a); hstore_fp_load_featured(a); hstore_fp_refresh_installed(a);
        j->ok = ok;
        snprintf(j->msg, sizeof(j->msg), "%s", ok ? "Catalogs synced (Hikmah OS + Flathub)" : (err[0] ? err : "Loaded cached catalogs"));
    } else if (j->kind == JOB_FP_SEARCH) {
        hstore_fp_search(a, j->query); j->ok = true;
        snprintf(j->msg, sizeof(j->msg), "Flathub search complete for \"%s\"", j->query);
    } else if (j->kind == JOB_FP_INFO) {
        j->ok = hstore_fp_fetch_info(j->entry.flatpak_id, j->info_ver, sizeof(j->info_ver),
            j->info_dl, sizeof(j->info_dl), j->info_lic, sizeof(j->info_lic), j->info_rt, sizeof(j->info_rt));
    } else if (j->kind == JOB_INSTALL || j->kind == JOB_UPDATE) {
        bool up = (j->kind == JOB_UPDATE);
        j->ok = j->entry.is_flatpak ? hstore_fp_install_or_update(&j->entry, up, err, sizeof(err))
                                    : hstore_install_or_update(a, &j->entry, err, sizeof(err));
        hstore_refresh_installed_state(a); hstore_fp_refresh_installed(a);
        snprintf(j->msg, sizeof(j->msg), "%s", j->ok ? (up ? "Updated successfully!" : "Installed successfully!") : (err[0] ? err : "Failed"));
    } else if (j->kind == JOB_REMOVE) {
        j->ok = j->entry.is_flatpak ? hstore_fp_remove(&j->entry, err, sizeof(err))
                                    : hstore_remove_pkg(a, &j->entry, err, sizeof(err));
        hstore_refresh_installed_state(a); hstore_fp_refresh_installed(a);
        snprintf(j->msg, sizeof(j->msg), "%s", j->ok ? "Uninstalled successfully!" : (err[0] ? err : "Uninstall failed"));
    } else if (j->kind == JOB_UPDATE_ALL) {
        int done = 0, fail = 0;
        for (int i = 0; i < a->app_cnt; i++) if (a->apps[i].update_avail) { if (hstore_install_or_update(a, &a->apps[i], err, sizeof(err))) done++; else fail++; }
        for (int i = 0; i < a->fp_cnt; i++)  if (a->fp_apps[i].update_avail) { if (hstore_fp_install_or_update(&a->fp_apps[i], true, err, sizeof(err))) done++; else fail++; }
        hstore_refresh_installed_state(a); hstore_fp_refresh_installed(a);
        j->ok = (fail == 0);
        snprintf(j->msg, sizeof(j->msg), "Updated %d app(s)%s", done, fail ? " (some failed)" : "!");
    }
    g_idle_add(on_job_done_idle, j);
    return NULL;
}

static void start_job(StoreApp *a, StoreJobKind kind, const StoreAppEntry *e, const char *q) {
    if (kind != JOB_FP_INFO && a->busy) return;
    StoreJob *j = g_new0(StoreJob, 1); j->app = a; j->kind = kind;
    if (e) j->entry = *e;
    if (q) snprintf(j->query, sizeof(j->query), "%.127s", q);
    if (kind != JOB_FP_INFO) {
        char m[192];
        if (kind == JOB_REFRESH)        snprintf(m, sizeof(m), "Refreshing Hikmah OS & Flathub catalogs...");
        else if (kind == JOB_FP_SEARCH) snprintf(m, sizeof(m), "Searching Flathub for \"%s\"...", j->query);
        else if (kind == JOB_INSTALL)   snprintf(m, sizeof(m), "Installing %s...", j->entry.name);
        else if (kind == JOB_UPDATE)    snprintf(m, sizeof(m), "Updating %s...", j->entry.name);
        else if (kind == JOB_REMOVE)    snprintf(m, sizeof(m), "Uninstalling %s...", j->entry.name);
        else                            snprintf(m, sizeof(m), "Updating all available apps...");
        snprintf(a->busy_pkg, sizeof(a->busy_pkg), "%.127s", e ? (e->is_flatpak ? e->flatpak_id : e->id) : "");
        set_busy(a, true, m);
    }
    pthread_t th;
    if (pthread_create(&th, NULL, worker_thread, j) == 0) pthread_detach(th);
    else { g_free(j); if (kind != JOB_FP_INFO) set_busy(a, false, "Thread error"); }
}

static void update_responsive_layout(StoreApp *a) {
    if (!a->sidebar_box || !a->btn_drawer_toggle) return;
    bool show_cats = (a->active_nav == NAV_DISCOVER || a->active_nav == NAV_HIKMAH);
    if (a->narrow_mode) {
        gtk_widget_show(a->btn_drawer_toggle);
        if (a->drawer_open) { gtk_widget_show(a->drawer_scrim); gtk_widget_show(a->sidebar_box); }
        else                { gtk_widget_hide(a->drawer_scrim); gtk_widget_hide(a->sidebar_box); }
        gtk_widget_hide(a->cat_strip_scroll);
        if (show_cats) gtk_widget_show(a->cat_combo); else gtk_widget_hide(a->cat_combo);
    } else {
        a->drawer_open = false;
        gtk_widget_hide(a->btn_drawer_toggle); gtk_widget_hide(a->drawer_scrim); gtk_widget_show(a->sidebar_box);
        gtk_widget_hide(a->cat_combo);
        if (show_cats) gtk_widget_show(a->cat_strip_scroll); else gtk_widget_hide(a->cat_strip_scroll);
    }
}
static void set_drawer_open(StoreApp *a, bool open) { a->drawer_open = open; update_responsive_layout(a); }
static void on_drawer_toggle(GtkButton *b, gpointer d) { (void)b; StoreApp *a = d; set_drawer_open(a, !a->drawer_open); }
static gboolean on_scrim_press(GtkWidget *w, GdkEventButton *ev, gpointer d) { (void)w; (void)ev; set_drawer_open(d, false); return TRUE; }
static void on_win_alloc(GtkWidget *w, GdkRectangle *alloc, gpointer d) {
    (void)w; StoreApp *a = d; bool n = (alloc->width <= 720);
    if (n != a->narrow_mode) { a->narrow_mode = n; if (!n) a->drawer_open = false; update_responsive_layout(a); }
}

static void on_card_install(GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; start_job(c->app, JOB_INSTALL, &c->entry, NULL); }
static void on_card_update (GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; start_job(c->app, JOB_UPDATE,  &c->entry, NULL); }
static void on_card_remove (GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; start_job(c->app, JOB_REMOVE,  &c->entry, NULL); }
static void on_card_open   (GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; launch_app(&c->entry); }
static gboolean on_card_body_click(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w; if (ev->button != 1) return FALSE;
    EntryActionCtx *c = d; open_app_detail(c->app, &c->entry);
    if (c->entry.is_flatpak && !c->entry.size_str[0]) start_job(c->app, JOB_FP_INFO, &c->entry, NULL);
    return TRUE;
}
static void on_detail_back(GtkButton *b, gpointer d) { (void)b; close_app_detail(d); }
static void close_app_detail(StoreApp *a) { a->in_detail = false; gtk_stack_set_visible_child_name(GTK_STACK(a->main_stack), "grid"); }

static void open_app_detail(StoreApp *a, const StoreAppEntry *e) {
    a->in_detail = true; a->detail_entry = *e;
    GList *kids = gtk_container_get_children(GTK_CONTAINER(a->detail_box));
    for (GList *l = kids; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(kids);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *bk = gtk_button_new_with_label("← Back to Store"); add_cls(bk, "hst-btn");
    g_signal_connect(bk, "clicked", G_CALLBACK(on_detail_back), a);
    gtk_box_pack_start(GTK_BOX(top), bk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(a->detail_box), top, FALSE, FALSE, 0);

    GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14); add_cls(hero, "hst-card");
    GtkWidget *hrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    GtkWidget *ic = e->is_flatpak ? hstore_make_fp_icon(a, e, 64) : hstore_make_app_badge_icon(a, e->id, e->category);
    gtk_widget_set_valign(ic, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(hrow), ic, FALSE, FALSE, 0);

    GtkWidget *meta = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *nm = gtk_label_new(e->name); gtk_label_set_xalign(GTK_LABEL(nm), 0.0f); add_cls(nm, "hst-htitle");
    gtk_box_pack_start(GTK_BOX(meta), nm, FALSE, FALSE, 0);
    GtkWidget *pills = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(pills), make_pill(e->is_flatpak ? "Flathub" : "Hikmah Official", e->is_flatpak ? "hst-pill-fp" : "hst-pill-core"), FALSE, FALSE, 0);
    if (e->version[0])  gtk_box_pack_start(GTK_BOX(pills), make_pill(e->version,  "hst-pill"), FALSE, FALSE, 0);
    if (e->category[0]) gtk_box_pack_start(GTK_BOX(pills), make_pill(e->category, "hst-pill"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(meta), pills, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hrow), meta, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hero), hrow, FALSE, FALSE, 0);

    EntryActionCtx *ctx = g_new0(EntryActionCtx, 1); ctx->app = a; ctx->entry = *e;
    g_object_set_data_full(G_OBJECT(hero), "act-ctx", ctx, g_free);
    GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    if (!e->installed) {
        GtkWidget *bi = gtk_button_new_with_label("Install"); add_cls(bi, "hst-btn-pri");
        g_signal_connect(bi, "clicked", G_CALLBACK(on_card_install), ctx);
        gtk_box_pack_start(GTK_BOX(act), bi, FALSE, FALSE, 0);
    } else {
        if (e->update_avail) {
            GtkWidget *bu = gtk_button_new_with_label("Update"); add_cls(bu, "hst-btn-pri");
            g_signal_connect(bu, "clicked", G_CALLBACK(on_card_update), ctx);
            gtk_box_pack_start(GTK_BOX(act), bu, FALSE, FALSE, 0);
        }
        GtkWidget *bo = gtk_button_new_with_label("Open"); add_cls(bo, "hst-btn");
        g_signal_connect(bo, "clicked", G_CALLBACK(on_card_open), ctx);
        gtk_box_pack_start(GTK_BOX(act), bo, FALSE, FALSE, 0);
        if (e->is_protected) gtk_box_pack_start(GTK_BOX(act), make_pill("Core System", "hst-pill-core"), FALSE, FALSE, 0);
        else {
            GtkWidget *bd = gtk_button_new_with_label("Uninstall"); add_cls(bd, "hst-btn-del");
            g_signal_connect(bd, "clicked", G_CALLBACK(on_card_remove), ctx);
            gtk_box_pack_start(GTK_BOX(act), bd, FALSE, FALSE, 0);
        }
    }
    gtk_box_pack_start(GTK_BOX(hero), act, FALSE, FALSE, 0);

    GtkWidget *dl = gtk_label_new(e->desc[0] ? e->desc : "No description available.");
    gtk_label_set_line_wrap(GTK_LABEL(dl), TRUE); gtk_label_set_xalign(GTK_LABEL(dl), 0.0f); add_cls(dl, "hst-cdesc");
    gtk_box_pack_start(GTK_BOX(hero), dl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(a->detail_box), hero, FALSE, FALSE, 0);

    GtkWidget *mc = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6); add_cls(mc, "hst-card");
    char buf[256];
    snprintf(buf, sizeof(buf), "Package ID:  %s", e->is_flatpak ? e->flatpak_id : e->id);
    GtkWidget *l1 = gtk_label_new(buf); gtk_label_set_xalign(GTK_LABEL(l1), 0.0f); add_cls(l1, "hst-cdesc"); gtk_box_pack_start(GTK_BOX(mc), l1, FALSE, FALSE, 0);
    snprintf(buf, sizeof(buf), "Download Size:  %s", e->size_str[0] ? e->size_str : (e->is_flatpak ? "Fetching from Flathub..." : "Compact Native C"));
    GtkWidget *l2 = gtk_label_new(buf); gtk_label_set_xalign(GTK_LABEL(l2), 0.0f); add_cls(l2, "hst-cdesc"); gtk_box_pack_start(GTK_BOX(mc), l2, FALSE, FALSE, 0);
    if (e->license[0]) { snprintf(buf, sizeof(buf), "License:  %s", e->license); GtkWidget *l3 = gtk_label_new(buf); gtk_label_set_xalign(GTK_LABEL(l3), 0.0f); add_cls(l3, "hst-cdesc"); gtk_box_pack_start(GTK_BOX(mc), l3, FALSE, FALSE, 0); }
    if (e->runtime[0] || e->deps[0]) { snprintf(buf, sizeof(buf), "%s:  %s", e->is_flatpak ? "Runtime" : "Dependencies", e->is_flatpak ? e->runtime : e->deps); GtkWidget *l4 = gtk_label_new(buf); gtk_label_set_xalign(GTK_LABEL(l4), 0.0f); gtk_label_set_line_wrap(GTK_LABEL(l4), TRUE); add_cls(l4, "hst-cdesc"); gtk_box_pack_start(GTK_BOX(mc), l4, FALSE, FALSE, 0); }
    gtk_box_pack_start(GTK_BOX(a->detail_box), mc, FALSE, FALSE, 0);
    gtk_widget_show_all(a->detail_box);
    gtk_stack_set_visible_child_name(GTK_STACK(a->main_stack), "detail");
}

static GtkWidget *build_app_card(StoreApp *a, const StoreAppEntry *e) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10); add_cls(card, "hst-card");
    gtk_widget_set_size_request(card, 260, 148);
    EntryActionCtx *ctx = g_new0(EntryActionCtx, 1); ctx->app = a; ctx->entry = *e;
    g_object_set_data_full(G_OBJECT(card), "act-ctx", ctx, g_free);

    GtkWidget *eb = gtk_event_box_new(); gtk_event_box_set_visible_window(GTK_EVENT_BOX(eb), FALSE);
    gtk_widget_add_events(eb, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(eb, "button-press-event", G_CALLBACK(on_card_body_click), ctx);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *ic = e->is_flatpak ? hstore_make_fp_icon(a, e, 44) : hstore_make_app_badge_icon(a, e->id, e->category);
    gtk_widget_set_valign(ic, GTK_ALIGN_START); gtk_box_pack_start(GTK_BOX(hdr), ic, FALSE, FALSE, 0);

    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *nm = gtk_label_new(e->name); gtk_label_set_xalign(GTK_LABEL(nm), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(nm), PANGO_ELLIPSIZE_END); add_cls(nm, "hst-cname");
    gtk_box_pack_start(GTK_BOX(tb), nm, FALSE, FALSE, 0);
    GtkWidget *pills = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    if (e->is_flatpak) gtk_box_pack_start(GTK_BOX(pills), make_pill("Flathub", "hst-pill-fp"), FALSE, FALSE, 0);
    else if (e->version[0]) gtk_box_pack_start(GTK_BOX(pills), make_pill(e->version, "hst-pill"), FALSE, FALSE, 0);
    if (e->category[0]) gtk_box_pack_start(GTK_BOX(pills), make_pill(e->category, "hst-pill"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), pills, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), tb, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), hdr, FALSE, FALSE, 0);

    GtkWidget *ds = gtk_label_new(e->desc); gtk_label_set_xalign(GTK_LABEL(ds), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(ds), TRUE); gtk_label_set_lines(GTK_LABEL(ds), 2); gtk_label_set_ellipsize(GTK_LABEL(ds), PANGO_ELLIPSIZE_END); add_cls(ds, "hst-cdesc");
    gtk_box_pack_start(GTK_BOX(body), ds, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(eb), body);
    gtk_box_pack_start(GTK_BOX(card), eb, TRUE, TRUE, 0);

    GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    if (e->is_protected) gtk_box_pack_start(GTK_BOX(act), make_pill("Core System", "hst-pill-core"), FALSE, FALSE, 0);
    else if (e->installed && !e->update_avail) gtk_box_pack_start(GTK_BOX(act), make_pill("Installed", "hst-pill-ok"), FALSE, FALSE, 0);

    if (!e->installed) {
        GtkWidget *bi = gtk_button_new_with_label("Install"); add_cls(bi, "hst-btn-pri");
        g_signal_connect(bi, "clicked", G_CALLBACK(on_card_install), ctx);
        gtk_box_pack_end(GTK_BOX(act), bi, FALSE, FALSE, 0);
    } else {
        if (!e->is_protected) {
            GtkWidget *bd = hstore_make_icon_btn(ST_IC_TRASH, NULL, 14); gtk_widget_set_tooltip_text(bd, "Uninstall"); add_cls(bd, "hst-btn-del");
            g_signal_connect(bd, "clicked", G_CALLBACK(on_card_remove), ctx);
            gtk_box_pack_end(GTK_BOX(act), bd, FALSE, FALSE, 0);
        }
        if (e->update_avail) {
            GtkWidget *bu = gtk_button_new_with_label("Update"); add_cls(bu, "hst-btn-pri");
            g_signal_connect(bu, "clicked", G_CALLBACK(on_card_update), ctx);
            gtk_box_pack_end(GTK_BOX(act), bu, FALSE, FALSE, 0);
        } else {
            GtkWidget *bo = gtk_button_new_with_label("Open"); add_cls(bo, "hst-btn");
            g_signal_connect(bo, "clicked", G_CALLBACK(on_card_open), ctx);
            gtk_box_pack_end(GTK_BOX(act), bo, FALSE, FALSE, 0);
        }
    }
    gtk_box_pack_start(GTK_BOX(card), act, FALSE, FALSE, 0);
    return card;
}

static bool matches_search(const StoreAppEntry *e, const char *q) {
    if (!q || !q[0]) return true;
    return strcasestr(e->name, q) || strcasestr(e->id, q) || strcasestr(e->desc, q) || strcasestr(e->category, q) || (e->is_flatpak && strcasestr(e->flatpak_id, q));
}
static bool matches_subcat(const StoreAppEntry *e, int nav, int sub) {
    if (sub <= 0) return true;
    const char *w = (nav == NAV_DISCOVER) ? g_fp_cats[sub] : g_hik_cats[sub];
    if (strcasestr(e->category, w)) return true;
    if (!strcmp(w, "Media & Graphics") && (strcasestr(e->category, "media") || strcasestr(e->category, "graphic") || strcasestr(e->category, "video"))) return true;
    if (!strcmp(w, "Utilities") && strcasestr(e->category, "util")) return true;
    return false;
}

static void update_sidebar_counts(StoreApp *a) {
    int inst = 0, upd = 0;
    for (int i = 0; i < a->app_cnt; i++) { if (a->apps[i].installed) inst++; if (a->apps[i].update_avail) upd++; }
    for (int i = 0; i < a->fp_cnt; i++)  { if (a->fp_apps[i].installed) inst++; if (a->fp_apps[i].update_avail) upd++; }
    char b[16];
    if (a->nav_count_lbls[NAV_HIKMAH])    { snprintf(b, sizeof(b), "%d", a->app_cnt); gtk_label_set_text(GTK_LABEL(a->nav_count_lbls[NAV_HIKMAH]), b); }
    if (a->nav_count_lbls[NAV_INSTALLED]) { snprintf(b, sizeof(b), "%d", inst);       gtk_label_set_text(GTK_LABEL(a->nav_count_lbls[NAV_INSTALLED]), b); }
    if (a->nav_count_lbls[NAV_UPDATES])   { snprintf(b, sizeof(b), "%d", upd);        gtk_label_set_text(GTK_LABEL(a->nav_count_lbls[NAV_UPDATES]), b); if (upd > 0) gtk_widget_show(a->nav_count_lbls[NAV_UPDATES]); else gtk_widget_hide(a->nav_count_lbls[NAV_UPDATES]); }
    if (a->btn_update_all) { if (a->active_nav == NAV_UPDATES && upd > 0) gtk_widget_show(a->btn_update_all); else gtk_widget_hide(a->btn_update_all); }
}

static void rebuild_grid(StoreApp *a) {
    GList *kids = gtk_container_get_children(GTK_CONTAINER(a->apps_flow));
    for (GList *l = kids; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(kids);
    const char *q = a->search_entry ? gtk_entry_get_text(GTK_ENTRY(a->search_entry)) : "";
    int shown = 0;

    if (a->active_nav == NAV_DISCOVER) {
        gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Discover Apps (Flathub)");
        for (int i = 0; i < a->fp_cnt; i++) {
            if (!matches_subcat(&a->fp_apps[i], NAV_DISCOVER, a->sub_cat) || !matches_search(&a->fp_apps[i], q)) continue;
            gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_apps[i]), -1); shown++;
        }
    } else if (a->active_nav == NAV_HIKMAH) {
        gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Hikmah OS Apps");
        for (int i = 0; i < a->app_cnt; i++) {
            if (!matches_subcat(&a->apps[i], NAV_HIKMAH, a->sub_cat) || !matches_search(&a->apps[i], q)) continue;
            gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->apps[i]), -1); shown++;
        }
    } else if (a->active_nav == NAV_INSTALLED) {
        gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Installed Apps");
        for (int i = 0; i < a->app_cnt; i++) if (a->apps[i].installed && matches_search(&a->apps[i], q)) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->apps[i]), -1); shown++; }
        for (int i = 0; i < a->fp_cnt; i++)  if (a->fp_apps[i].installed && matches_search(&a->fp_apps[i], q)) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_apps[i]), -1); shown++; }
    } else {
        gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Available Updates");
        for (int i = 0; i < a->app_cnt; i++) if (a->apps[i].update_avail && matches_search(&a->apps[i], q)) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->apps[i]), -1); shown++; }
        for (int i = 0; i < a->fp_cnt; i++)  if (a->fp_apps[i].update_avail && matches_search(&a->fp_apps[i], q)) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_apps[i]), -1); shown++; }
    }

    char sub[160];
    if (a->active_nav == NAV_DISCOVER)       snprintf(sub, sizeof(sub), "%d Flathub apps shown  •  Press Enter in Search to query all of Flathub", shown);
    else if (a->active_nav == NAV_HIKMAH)    snprintf(sub, sizeof(sub), "%d official Hikmah OS 2.0 native apps", shown);
    else if (a->active_nav == NAV_INSTALLED) snprintf(sub, sizeof(sub), "%d installed apps (Hikmah OS + Flathub)", shown);
    else                                     snprintf(sub, sizeof(sub), "%d update(s) ready across Hikmah OS & Flathub", shown);
    gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);

    if (shown == 0) {
        GtkWidget *emp = gtk_label_new(a->active_nav == NAV_UPDATES ? "All Hikmah OS & Flathub apps are up to date!"
            : (q && q[0] ? "No local match — press Enter in Search to query all of Flathub." : "No apps in this section."));
        add_cls(emp, "hst-sub"); gtk_widget_set_margin_top(emp, 32);
        gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), emp, -1);
    }
    gtk_widget_show_all(a->apps_flow);
}

static void on_subcat_pill(GtkButton *b, gpointer d) { StoreApp *a = d; a->sub_cat = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "sc-idx")); rebuild_category_bar(a); rebuild_grid(a); }
static void on_subcat_combo(GtkComboBox *cb, gpointer d) {
    if (g_ignore_combo) return;
    StoreApp *a = d; int idx = gtk_combo_box_get_active(cb);
    if (idx >= 0) { a->sub_cat = idx; rebuild_category_bar(a); rebuild_grid(a); }
}

static void rebuild_category_bar(StoreApp *a) {
    GList *kids = gtk_container_get_children(GTK_CONTAINER(a->cat_strip_box));
    for (GList *l = kids; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(kids);
    g_ignore_combo = true; gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(a->cat_combo));
    const char **cats = (a->active_nav == NAV_DISCOVER) ? g_fp_cats : g_hik_cats;
    int n = (a->active_nav == NAV_DISCOVER) ? g_fp_ncats : g_hik_ncats;
    if (a->sub_cat >= n) a->sub_cat = 0;
    for (int i = 0; i < n; i++) {
        GtkWidget *pb = gtk_button_new_with_label(cats[i]); add_cls(pb, "hst-cat-pill");
        if (i == a->sub_cat) add_cls(pb, "hst-cat-on");
        g_object_set_data(G_OBJECT(pb), "sc-idx", GINT_TO_POINTER(i));
        g_signal_connect(pb, "clicked", G_CALLBACK(on_subcat_pill), a);
        gtk_box_pack_start(GTK_BOX(a->cat_strip_box), pb, FALSE, FALSE, 0);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(a->cat_combo), cats[i]);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->cat_combo), a->sub_cat);
    g_ignore_combo = false; gtk_widget_show_all(a->cat_strip_box);
    update_responsive_layout(a);
}

static void select_nav(StoreApp *a, int nav) {
    a->active_nav = nav; a->sub_cat = 0; close_app_detail(a);
    if (a->narrow_mode) set_drawer_open(a, false);
    for (int i = 0; i < NAV_COUNT; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(a->sidebar_btns[i]);
        if (i == nav) gtk_style_context_add_class(sc, "hst-nav-on"); else gtk_style_context_remove_class(sc, "hst-nav-on");
    }
    rebuild_category_bar(a); update_sidebar_counts(a); rebuild_grid(a);
}

static void on_nav_click(GtkButton *b, gpointer d) { select_nav(d, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "nav-idx"))); }
static void on_search_changed(GtkEditable *e, gpointer d) { (void)e; rebuild_grid(d); }
static void on_search_activate(GtkEntry *e, gpointer d) {
    StoreApp *a = d; const char *q = gtk_entry_get_text(e);
    if (q && strlen(q) >= 2) { if (a->active_nav != NAV_DISCOVER && a->active_nav != NAV_HIKMAH) select_nav(a, NAV_DISCOVER); start_job(a, JOB_FP_SEARCH, NULL, q); }
}
static void on_refresh_click(GtkButton *b, gpointer d)    { (void)b; start_job(d, JOB_REFRESH, NULL, NULL); }
static void on_update_all_click(GtkButton *b, gpointer d) { (void)b; start_job(d, JOB_UPDATE_ALL, NULL, NULL); }

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    static StoreApp app; memset(&app, 0, sizeof(app));
    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,    sizeof(app.home_dir),    "%s", hd ? hd : "/home/raza");
    snprintf(app.sys_conf,    sizeof(app.sys_conf),    "%s/.config/hikmah/theme.conf", app.home_dir);
    snprintf(app.cache_dir,   sizeof(app.cache_dir),   "%s/.cache/hikmah-store", app.home_dir);
    snprintf(app.local_store, sizeof(app.local_store), "%s/hikmahstore", app.home_dir);
    mkdir(app.cache_dir, 0755);

    hstore_load_theme(&app); hstore_load_protected_list(&app); apply_css(&app);
    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL); add_cls(app.win, "hst-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Hikmah Store");
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-store");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 1040, 660);
    gtk_window_set_resizable(GTK_WINDOW(app.win), TRUE);
    { GdkGeometry g = {0}; g.min_width = 485; g.min_height = 420; gtk_window_set_geometry_hints(GTK_WINDOW(app.win), NULL, &g, GDK_HINT_MIN_SIZE); }
    g_signal_connect(app.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(app.win, "size-allocate", G_CALLBACK(on_win_alloc), &app);

    app.root_overlay = gtk_overlay_new(); gtk_container_add(GTK_CONTAINER(app.win), app.root_overlay);
    GtkWidget *main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_container_add(GTK_CONTAINER(app.root_overlay), main_hbox);

    app.sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6); add_cls(app.sidebar_box, "hst-side");
    gtk_widget_set_size_request(app.sidebar_box, 214, -1);
    GtkWidget *br = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8); gtk_widget_set_margin_bottom(br, 10);
    gtk_box_pack_start(GTK_BOX(br), hstore_make_icon(ST_IC_STORE, 22), FALSE, FALSE, 0);
    GtkWidget *bl = gtk_label_new("Hikmah Store"); add_cls(bl, "hst-brand");
    gtk_box_pack_start(GTK_BOX(br), bl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), br, FALSE, FALSE, 0);

    const char *nlbls[NAV_COUNT] = { "Discover", "Hikmah OS Apps", "Installed", "Updates" };
    const StoreIconKind nics[NAV_COUNT] = { ST_IC_ALL, ST_IC_STORE, ST_IC_INSTALLED, ST_IC_UPDATES };
    for (int i = 0; i < NAV_COUNT; i++) {
        GtkWidget *btn = gtk_button_new(); gtk_widget_set_can_focus(btn, FALSE); add_cls(btn, "hst-nav");
        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
        gtk_box_pack_start(GTK_BOX(hb), hstore_make_icon(nics[i], 16), FALSE, FALSE, 0);
        GtkWidget *lb = gtk_label_new(nlbls[i]); gtk_label_set_xalign(GTK_LABEL(lb), 0.0f);
        gtk_box_pack_start(GTK_BOX(hb), lb, TRUE, TRUE, 0);
        if (i != NAV_DISCOVER) { app.nav_count_lbls[i] = gtk_label_new("0"); add_cls(app.nav_count_lbls[i], "hst-badge-cnt"); gtk_box_pack_end(GTK_BOX(hb), app.nav_count_lbls[i], FALSE, FALSE, 0); }
        gtk_container_add(GTK_CONTAINER(btn), hb);
        g_object_set_data(G_OBJECT(btn), "nav-idx", GINT_TO_POINTER(i));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_nav_click), &app);
        app.sidebar_btns[i] = btn;
        gtk_box_pack_start(GTK_BOX(app.sidebar_box), btn, FALSE, FALSE, 0);
    }
    GtkWidget *vl = gtk_label_new("Hikmah Store v" HSTORE_VER " • Flathub"); add_cls(vl, "hst-sub"); gtk_label_set_xalign(GTK_LABEL(vl), 0.0f);
    gtk_box_pack_end(GTK_BOX(app.sidebar_box), vl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(main_hbox), app.sidebar_box, FALSE, FALSE, 0);

    GtkWidget *rcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_box_pack_start(GTK_BOX(main_hbox), rcol, TRUE, TRUE, 0);
    GtkWidget *hw = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_container_set_border_width(GTK_CONTAINER(hw), 14);
    GtkWidget *tr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.btn_drawer_toggle = gtk_button_new_with_label("☰"); gtk_widget_set_can_focus(app.btn_drawer_toggle, FALSE); add_cls(app.btn_drawer_toggle, "hst-btn");
    g_signal_connect(app.btn_drawer_toggle, "clicked", G_CALLBACK(on_drawer_toggle), &app);
    gtk_box_pack_start(GTK_BOX(tr), app.btn_drawer_toggle, FALSE, FALSE, 0);

    GtkWidget *tc = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    app.lbl_header_title = gtk_label_new("Discover Apps (Flathub)"); gtk_label_set_xalign(GTK_LABEL(app.lbl_header_title), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header_title), PANGO_ELLIPSIZE_END); add_cls(app.lbl_header_title, "hst-htitle");
    app.lbl_header_sub = gtk_label_new("Loading catalogs..."); gtk_label_set_xalign(GTK_LABEL(app.lbl_header_sub), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header_sub), PANGO_ELLIPSIZE_END); add_cls(app.lbl_header_sub, "hst-sub");
    gtk_box_pack_start(GTK_BOX(tc), app.lbl_header_title, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(tc), app.lbl_header_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tr), tc, TRUE, TRUE, 0);

    app.btn_update_all = gtk_button_new_with_label("Update All"); add_cls(app.btn_update_all, "hst-btn-pri");
    g_signal_connect(app.btn_update_all, "clicked", G_CALLBACK(on_update_all_click), &app);
    gtk_box_pack_end(GTK_BOX(tr), app.btn_update_all, FALSE, FALSE, 0);
    app.btn_refresh = hstore_make_icon_btn(ST_IC_REFRESH, "Refresh", 14); add_cls(app.btn_refresh, "hst-btn");
    g_signal_connect(app.btn_refresh, "clicked", G_CALLBACK(on_refresh_click), &app);
    gtk_box_pack_end(GTK_BOX(tr), app.btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hw), tr, FALSE, FALSE, 0);

    GtkWidget *sr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.search_entry = gtk_entry_new(); add_cls(app.search_entry, "hst-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search Hikmah & Flathub apps (Enter for full Flathub search)...");
    g_signal_connect(app.search_entry, "changed", G_CALLBACK(on_search_changed), &app);
    g_signal_connect(app.search_entry, "activate", G_CALLBACK(on_search_activate), &app);
    gtk_box_pack_start(GTK_BOX(sr), app.search_entry, TRUE, TRUE, 0);
    app.cat_combo = gtk_combo_box_text_new(); g_signal_connect(app.cat_combo, "changed", G_CALLBACK(on_subcat_combo), &app);
    gtk_box_pack_end(GTK_BOX(sr), app.cat_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hw), sr, FALSE, FALSE, 0);

    app.cat_strip_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app.cat_strip_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(app.cat_strip_scroll), FALSE);
    app.cat_strip_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_add(GTK_CONTAINER(app.cat_strip_scroll), app.cat_strip_box);
    gtk_box_pack_start(GTK_BOX(hw), app.cat_strip_scroll, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rcol), hw, FALSE, FALSE, 0);

    app.main_stack = gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(app.main_stack), FALSE); gtk_stack_set_vhomogeneous(GTK_STACK(app.main_stack), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(app.main_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(app.main_stack), 110);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sc), FALSE);
    app.apps_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app.apps_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app.apps_flow), 12); gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app.apps_flow), 12);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app.apps_flow), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app.apps_flow), 1); gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app.apps_flow), 4);
    gtk_container_set_border_width(GTK_CONTAINER(app.apps_flow), 14);
    gtk_container_add(GTK_CONTAINER(sc), app.apps_flow);
    gtk_stack_add_named(GTK_STACK(app.main_stack), sc, "grid");

    GtkWidget *dsc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(dsc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(dsc), FALSE);
    app.detail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12); gtk_container_set_border_width(GTK_CONTAINER(app.detail_box), 16);
    gtk_container_add(GTK_CONTAINER(dsc), app.detail_box);
    gtk_stack_add_named(GTK_STACK(app.main_stack), dsc, "detail");
    gtk_box_pack_start(GTK_BOX(rcol), app.main_stack, TRUE, TRUE, 0);

    app.status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10); add_cls(app.status_bar, "hst-status");
    app.lbl_status = gtk_label_new("Ready"); gtk_label_set_xalign(GTK_LABEL(app.lbl_status), 0.0f); add_cls(app.lbl_status, "hst-sub");
    app.prog_bar = gtk_progress_bar_new(); gtk_widget_set_size_request(app.prog_bar, 150, -1);
    gtk_box_pack_start(GTK_BOX(app.status_bar), app.lbl_status, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.status_bar), app.prog_bar, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(rcol), app.status_bar, FALSE, FALSE, 0);

    app.drawer_scrim = gtk_event_box_new(); add_cls(app.drawer_scrim, "hst-scrim");
    gtk_widget_set_margin_start(app.drawer_scrim, 214); gtk_widget_add_events(app.drawer_scrim, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(app.drawer_scrim, "button-press-event", G_CALLBACK(on_scrim_press), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.root_overlay), app.drawer_scrim);

    gtk_widget_show_all(app.win);
    gtk_widget_hide(app.prog_bar); gtk_widget_hide(app.btn_update_all);
    gtk_widget_hide(app.drawer_scrim); gtk_widget_hide(app.btn_drawer_toggle); gtk_widget_hide(app.cat_combo);

    hstore_fp_load_featured(&app);
    select_nav(&app, NAV_DISCOVER);
    start_job(&app, JOB_REFRESH, NULL, NULL);
    gtk_main();
    return 0;
}
