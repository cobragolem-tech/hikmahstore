#include "hikmah-store.h"

typedef enum {
    JOB_REFRESH = 0, JOB_INSTALL, JOB_UPDATE, JOB_REMOVE,
    JOB_UPDATE_ALL, JOB_FP_CAT, JOB_FP_SEARCH, JOB_FP_DETAIL
} StoreJobKind;

typedef struct {
    StoreApp *app; StoreJobKind kind; StoreAppEntry entry;
    char query[128]; int limit; bool ok; char msg[256]; StoreDetailData detail;
} StoreJob;

typedef struct { StoreApp *app; StoreAppEntry entry; } EntryActionCtx;

static const char *g_fp_cats[]  = { "Recommended", "Internet", "Media & Graphics", "Productivity", "Developer", "Utilities", "Games" };
static const int   g_fp_ncats   = 7;
static const char *g_hik_cats[] = { "All", "System", "Utilities", "Media & Graphics" };
static const int   g_hik_ncats  = 4;
static bool g_ignore_combo = false;
static guint g_prog_timer = 0;
static int g_hero_idx = 0;

/* Live thread-safe progress state (shared between worker thread & 95ms GTK UI tick) */
static pthread_mutex_t g_prog_mtx = PTHREAD_MUTEX_INITIALIZER;
static int  g_prog_pct = -1;
static char g_prog_stage[192] = "";
static char g_prog_verb[32] = "Installing";
static char g_prog_name[96] = "";
static GtkWidget *g_card_prog_btn = NULL, *g_card_prog_bar = NULL;
static GtkWidget *g_det_prog_btn  = NULL, *g_det_prog_bar  = NULL;

static GtkWidget *g_home_hero_wrap = NULL, *g_hero_card_box = NULL, *g_hero_dots_box = NULL;
static GtkWidget *g_tiles_flow = NULL, *g_sec_lbl = NULL, *g_inst_list_box = NULL;

static void rebuild_grid(StoreApp *a);
static void rebuild_category_bar(StoreApp *a);
static void update_sidebar_counts(StoreApp *a);
static void set_drawer_open(StoreApp *a, bool open);
static void start_job(StoreApp *a, StoreJobKind kind, const StoreAppEntry *e, const char *q, int lim);
static void rebuild_hero_banner(StoreApp *a);

static void set_live_progress(int pct, const char *stage) {
    pthread_mutex_lock(&g_prog_mtx);
    if (pct >= 0 && pct <= 100) g_prog_pct = pct;
    if (stage && stage[0]) snprintf(g_prog_stage, sizeof(g_prog_stage), "%.191s", stage);
    pthread_mutex_unlock(&g_prog_mtx);
}

static void on_fp_prog_cb(int pct, const char *stage, void *ud) {
    (void)ud;
    set_live_progress(pct, stage);
}

static void on_widget_nulled(GtkWidget *w, gpointer d) {
    GtkWidget **slot = (GtkWidget **)d;
    if (slot && *slot == w) *slot = NULL;
}

void hstore_ui_bind_detail_prog(GtkWidget *btn, GtkWidget *pbar) {
    g_det_prog_btn = btn;
    g_det_prog_bar = pbar;
    if (btn)  g_signal_connect(btn,  "destroy", G_CALLBACK(on_widget_nulled), &g_det_prog_btn);
    if (pbar) g_signal_connect(pbar, "destroy", G_CALLBACK(on_widget_nulled), &g_det_prog_bar);
}

static void apply_css(StoreApp *a) {
    const char *bg = a->sys_dark ? "#0d1117" : "#f3f6fb", *sbg = a->sys_dark ? "#121824" : "#e8eef7";
    const char *cbg = a->sys_dark ? "#161d2b" : "#ffffff", *cbd = a->sys_dark ? "rgba(255,255,255,0.09)" : "rgba(15,23,42,0.10)";
    const char *fg = a->sys_dark ? "#f1f5f9" : "#0f172a", *sfg = a->sys_dark ? "#94a3b8" : "#475569";
    const char *hov = a->sys_dark ? "rgba(255,255,255,0.08)" : "rgba(15,23,42,0.06)";
    const char *acc = a->accent_hex[0] ? a->accent_hex : HSTORE_DEFAULT_ACCENT;
    const char *afg = a->accent_is_light ? "#0f172a" : "#ffffff";

    char css[8192];
    snprintf(css, sizeof(css),
        "window.hst-win { background-color: %s; color: %s; }\n"
        ".hst-side { background-color: %s; border-right: 1px solid %s; padding: 14px 10px; }\n"
        ".hst-scrim { background-color: rgba(0,0,0,0.52); }\n"
        ".hst-brand { font-size: 16px; font-weight: 800; color: %s; }\n"
        ".hst-sub { font-size: 11.5px; color: %s; }\n"
        ".hst-htitle { font-size: 20px; font-weight: 800; color: %s; }\n"
        ".hst-sec-title { font-size: 15px; font-weight: 800; color: %s; margin-top: 6px; margin-bottom: 2px; }\n"
        "button.hst-nav { background: transparent; background-image: none; color: %s; border: none; border-radius: 10px; padding: 9px 12px; font-weight: 600; font-size: 13px; }\n"
        "button.hst-nav:hover { background-color: %s; }\n"
        "button.hst-nav-on, button.hst-nav-on:hover { background-color: %s; color: %s; }\n"
        ".hst-badge-cnt { background-color: rgba(148,163,184,0.22); color: %s; border-radius: 999px; padding: 1px 7px; font-size: 11px; font-weight: 700; }\n"
        "button.hst-cat-pill { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 999px; padding: 5px 13px; font-size: 12px; font-weight: 600; }\n"
        "button.hst-cat-pill:hover { background-color: %s; }\n"
        "button.hst-cat-on, button.hst-cat-on:hover { background-color: %s; color: %s; border-color: %s; }\n"
        "entry.hst-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 6px 14px; font-size: 13px; min-height: 34px; }\n"
        "entry.hst-search:focus { border-color: %s; }\n"
        ".hst-card { background-color: %s; border: 1px solid %s; border-radius: 14px; padding: 12px 14px; }\n"
        ".hst-card:hover { border-color: %s; }\n"
        ".hst-list-row { background-color: %s; border: 1px solid %s; border-radius: 12px; padding: 10px 14px; }\n"
        ".hst-list-row:hover { border-color: %s; }\n"
        ".hst-cname { font-size: 14px; font-weight: 700; color: %s; }\n"
        ".hst-cdesc { font-size: 12px; color: %s; }\n"
        ".hst-stars { color: #fbbf24; font-size: 14px; font-weight: 800; }\n"
        ".hst-pill { background-color: rgba(148,163,184,0.16); color: %s; border-radius: 6px; padding: 2px 7px; font-size: 11px; font-weight: 600; }\n"
        ".hst-pill-fp { background-color: rgba(56,189,248,0.18); color: #38bdf8; border-radius: 6px; padding: 2px 7px; font-size: 11px; font-weight: 700; }\n"
        ".hst-pill-ok { background-color: rgba(34,197,94,0.18); color: #4ade80; border-radius: 6px; padding: 3px 9px; font-size: 11.5px; font-weight: 700; }\n"
        ".hst-pill-core { background-color: rgba(59,130,246,0.20); color: #60a5fa; border-radius: 6px; padding: 3px 9px; font-size: 11.5px; font-weight: 700; }\n"
        ".hst-info-tile { background-color: %s; border: 1px solid %s; border-radius: 12px; padding: 10px 12px; }\n"
        ".hst-info-val { font-size: 14px; font-weight: 800; color: %s; }\n"
        ".hst-info-lbl { font-size: 11px; color: %s; }\n"
        ".hst-shot-frame { background-color: #090d14; border: 1px solid %s; border-radius: 12px; padding: 4px; }\n"
        ".hst-hero-0 { background-image: linear-gradient(135deg, #163b6b, #0f2444); border-radius: 16px; padding: 18px 20px; border: 1px solid rgba(255,255,255,0.12); }\n"
        ".hst-hero-1 { background-image: linear-gradient(135deg, #0d6e4f, #084231); border-radius: 16px; padding: 18px 20px; border: 1px solid rgba(255,255,255,0.12); }\n"
        ".hst-hero-2 { background-image: linear-gradient(135deg, #7c2d2d, #481717); border-radius: 16px; padding: 18px 20px; border: 1px solid rgba(255,255,255,0.12); }\n"
        ".hst-hero-3 { background-image: linear-gradient(135deg, #1d4ed8, #1e3a8a); border-radius: 16px; padding: 18px 20px; border: 1px solid rgba(255,255,255,0.12); }\n"
        ".hst-hero-4 { background-image: linear-gradient(135deg, #7c5228, #4b3116); border-radius: 16px; padding: 18px 20px; border: 1px solid rgba(255,255,255,0.12); }\n"
        ".hst-hero-title { font-size: 22px; font-weight: 800; color: #ffffff; }\n"
        ".hst-hero-sub { font-size: 12.5px; color: rgba(241,245,249,0.88); }\n"
        "button.hst-hero-nav { background-color: rgba(0,0,0,0.28); background-image: none; color: #fff; border: none; border-radius: 999px; min-width: 34px; min-height: 34px; font-size: 16px; font-weight: 800; padding: 0; }\n"
        "button.hst-hero-nav:hover { background-color: rgba(0,0,0,0.52); }\n"
        "button.hst-tile { border: none; border-radius: 12px; padding: 12px 16px; font-size: 13.5px; font-weight: 800; color: #fff; min-height: 48px; }\n"
        "button.hst-tile:hover { opacity: 0.92; }\n"
        "button.hst-tile-0 { background-image: linear-gradient(135deg, #e11d74, #e56b6f); }\n"
        "button.hst-tile-1 { background-image: linear-gradient(135deg, #7c3aed, #2563eb); }\n"
        "button.hst-tile-2 { background-image: linear-gradient(135deg, #eab308, #f59e0b); color: #0f172a; }\n"
        "button.hst-tile-3 { background-image: linear-gradient(135deg, #475569, #334155); }\n"
        "button.hst-tile-4 { background-image: linear-gradient(135deg, #10b981, #059669); }\n"
        "button.hst-tile-5 { background-image: linear-gradient(135deg, #f59e0b, #7c3aed); }\n"
        "button.hst-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 9px; padding: 6px 13px; font-size: 12.5px; font-weight: 700; }\n"
        "button.hst-btn:hover { background-color: %s; }\n"
        "button.hst-btn-pri { background-color: %s; background-image: none; color: %s; border: none; border-radius: 9px; padding: 6px 14px; font-size: 12.5px; font-weight: 700; }\n"
        "button.hst-btn-busy { background-color: rgba(56,189,248,0.18); background-image: none; color: #38bdf8; border: 1px solid rgba(56,189,248,0.40); border-radius: 9px; padding: 6px 13px; font-size: 12px; font-weight: 700; }\n"
        "button.hst-btn-del { background-color: rgba(239,68,68,0.14); background-image: none; color: #f87171; border: 1px solid rgba(239,68,68,0.28); border-radius: 9px; padding: 6px 10px; font-weight: 700; }\n"
        "button.hst-btn-del:hover { background-color: rgba(239,68,68,0.28); color: #fff; }\n"
        ".hst-status { background-color: %s; border-top: 1px solid %s; padding: 7px 14px; }\n"
        "progressbar.hst-inline trough { min-height: 7px; border-radius: 4px; background-color: rgba(148,163,184,0.18); border: none; }\n"
        "progressbar.hst-inline progress { min-height: 7px; border-radius: 4px; background-color: %s; border: none; }\n"
        "progressbar.hst-stat-prog trough { min-height: 16px; border-radius: 8px; background-color: rgba(148,163,184,0.18); border: none; }\n"
        "progressbar.hst-stat-prog progress { min-height: 16px; border-radius: 8px; background-color: %s; border: none; }\n"
        "progressbar.hst-stat-prog text { font-size: 11px; font-weight: 800; color: #ffffff; }\n"
        "scrollbar.vertical trough { background: transparent; min-width: 7px; }\n"
        "scrollbar.horizontal trough { background: transparent; min-height: 7px; }\n"
        "scrollbar.vertical slider { background-color: rgba(148,163,184,0.38); border-radius: 4px; min-width: 5px; min-height: 28px; }\n"
        "scrollbar.horizontal slider { background-color: rgba(148,163,184,0.38); border-radius: 4px; min-width: 28px; min-height: 5px; }\n"
        "button:focus { outline: none; }\n",
        bg, fg, sbg, cbd, fg, sfg, fg, fg, fg, hov, acc, afg, fg,
        cbg, fg, cbd, hov, acc, afg, acc, cbg, fg, cbd, acc,
        cbg, cbd, acc, cbg, cbd, acc, fg, sfg, sfg,
        cbg, cbd, fg, sfg, cbd, cbg, fg, cbd, hov, acc, afg, sbg, cbd, acc, acc);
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

void hstore_ui_close_detail(StoreApp *a) {
    a->in_detail = false;
    if (a->hdr_wrap) gtk_widget_show(a->hdr_wrap);
    gtk_stack_set_visible_child_name(GTK_STACK(a->main_stack), "grid");
}

void hstore_ui_action(StoreApp *a, int action, const StoreAppEntry *e) {
    if (action == 1) start_job(a, JOB_INSTALL, e, NULL, 0);
    else if (action == 2) start_job(a, JOB_UPDATE, e, NULL, 0);
    else if (action == 3) start_job(a, JOB_REMOVE, e, NULL, 0);
    else if (action == 4) launch_app(e);
}

static gboolean on_prog_tick(gpointer d) {
    StoreApp *a = d;
    if (!a->busy) { g_prog_timer = 0; return G_SOURCE_REMOVE; }

    int pct = -1;
    char stg[192], verb[32], nm[96];
    pthread_mutex_lock(&g_prog_mtx);
    pct = g_prog_pct;
    snprintf(stg,  sizeof(stg),  "%s", g_prog_stage);
    snprintf(verb, sizeof(verb), "%s", g_prog_verb);
    snprintf(nm,   sizeof(nm),   "%s", g_prog_name);
    pthread_mutex_unlock(&g_prog_mtx);

    char btxt[64], stxt[256];
    if (pct >= 0) {
        double frac = (double)pct / 100.0;
        snprintf(btxt, sizeof(btxt), "%s %d%%", verb, pct);
        if (stg[0]) snprintf(stxt, sizeof(stxt), "%s %s — %d%% (%s)", verb, nm[0] ? nm : "", pct, stg);
        else        snprintf(stxt, sizeof(stxt), "%s %s — %d%%", verb, nm[0] ? nm : "", pct);
        char ptxt[16]; snprintf(ptxt, sizeof(ptxt), "%d%%", pct);

        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->prog_bar), frac);
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(a->prog_bar), ptxt);
        if (a->lbl_status) gtk_label_set_text(GTK_LABEL(a->lbl_status), stxt);

        if (g_card_prog_bar && GTK_IS_PROGRESS_BAR(g_card_prog_bar)) gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_card_prog_bar), frac);
        if (g_card_prog_btn && GTK_IS_BUTTON(g_card_prog_btn))       gtk_button_set_label(GTK_BUTTON(g_card_prog_btn), btxt);
        if (g_det_prog_bar  && GTK_IS_PROGRESS_BAR(g_det_prog_bar))  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_det_prog_bar), frac);
        if (g_det_prog_btn  && GTK_IS_BUTTON(g_det_prog_btn))        gtk_button_set_label(GTK_BUTTON(g_det_prog_btn), btxt);
    } else {
        snprintf(btxt, sizeof(btxt), "%s...", verb);
        gtk_progress_bar_pulse(GTK_PROGRESS_BAR(a->prog_bar));
        gtk_progress_bar_set_text(GTK_PROGRESS_BAR(a->prog_bar), "...");
        if (stg[0] && a->lbl_status) gtk_label_set_text(GTK_LABEL(a->lbl_status), stg);
        if (g_card_prog_bar && GTK_IS_PROGRESS_BAR(g_card_prog_bar)) gtk_progress_bar_pulse(GTK_PROGRESS_BAR(g_card_prog_bar));
        if (g_card_prog_btn && GTK_IS_BUTTON(g_card_prog_btn))       gtk_button_set_label(GTK_BUTTON(g_card_prog_btn), btxt);
        if (g_det_prog_bar  && GTK_IS_PROGRESS_BAR(g_det_prog_bar))  gtk_progress_bar_pulse(GTK_PROGRESS_BAR(g_det_prog_bar));
        if (g_det_prog_btn  && GTK_IS_BUTTON(g_det_prog_btn))        gtk_button_set_label(GTK_BUTTON(g_det_prog_btn), btxt);
    }
    return G_SOURCE_CONTINUE;
}

static void set_busy(StoreApp *a, bool b, const char *msg) {
    a->busy = b;
    if (msg && a->lbl_status) gtk_label_set_text(GTK_LABEL(a->lbl_status), msg);
    if (a->btn_refresh)    gtk_widget_set_sensitive(a->btn_refresh, !b);
    if (a->btn_update_all) gtk_widget_set_sensitive(a->btn_update_all, !b);
    if (b) {
        gtk_widget_show(a->prog_bar);
        if (!g_prog_timer) g_prog_timer = g_timeout_add(95, on_prog_tick, a);
    } else {
        gtk_widget_hide(a->prog_bar);
        g_card_prog_btn = NULL; g_card_prog_bar = NULL;
        g_det_prog_btn  = NULL; g_det_prog_bar  = NULL;
    }
}

static gboolean on_job_done_idle(gpointer d) {
    StoreJob *j = d; StoreApp *a = j->app;
    if (j->kind == JOB_FP_DETAIL) {
        if (a->in_detail && a->detail_entry.is_flatpak && !strcmp(a->detail_entry.flatpak_id, j->detail.app_id)) {
            a->detail_data = j->detail;
            hstore_render_detail_page(a, &a->detail_entry);
        }
        g_free(j); return G_SOURCE_REMOVE;
    }
    a->busy_pkg[0] = '\0';
    set_busy(a, false, j->msg[0] ? j->msg : (j->ok ? "Ready" : "Action failed"));
    update_sidebar_counts(a);
    rebuild_grid(a);
    if (a->in_detail) {
        if (a->detail_entry.is_flatpak) hstore_fp_sync_flags_on_list(a, &a->detail_entry, 1);
        else for (int i = 0; i < a->app_cnt; i++) if (!strcmp(a->apps[i].id, a->detail_entry.id)) { a->detail_entry = a->apps[i]; break; }
        hstore_render_detail_page(a, &a->detail_entry);
    }
    g_free(j); return G_SOURCE_REMOVE;
}

static void *worker_thread(void *arg) {
    StoreJob *j = arg; StoreApp *a = j->app; char err[256] = "";
    if (j->kind == JOB_REFRESH) {
        bool ok = hstore_fetch_catalog(a, err, sizeof(err));
        hstore_refresh_installed_state(a); hstore_fp_build_index(a);
        hstore_fp_load_featured(a); hstore_fp_refresh_installed(a);
        j->ok = ok;
        snprintf(j->msg, sizeof(j->msg), "Synced (%d Hikmah + %d Flathub apps indexed)", a->app_cnt, a->fp_index_total);
    } else if (j->kind == JOB_FP_CAT) {
        hstore_fp_load_category(a, j->query, j->limit); j->ok = true;
        snprintf(j->msg, sizeof(j->msg), "Loaded %d of %d %s apps", a->fp_view_cnt, a->fp_view_total, j->query);
    } else if (j->kind == JOB_FP_SEARCH) {
        hstore_fp_search(a, j->query); j->ok = true;
        snprintf(j->msg, sizeof(j->msg), "Found %d Flathub results for \"%s\"", a->fp_view_total, j->query);
    } else if (j->kind == JOB_FP_DETAIL) {
        hstore_fp_fetch_full_detail(j->entry.flatpak_id, &j->detail); j->ok = true;
    } else if (j->kind == JOB_INSTALL || j->kind == JOB_UPDATE) {
        bool up = (j->kind == JOB_UPDATE);
        if (j->entry.is_flatpak) {
            set_live_progress(2, "Preparing Flathub download...");
            j->ok = hstore_fp_install_or_update_prog(&j->entry, up, on_fp_prog_cb, a, err, sizeof(err));
        } else {
            set_live_progress(20, "Downloading Hikmah package...");
            j->ok = hstore_install_or_update(a, &j->entry, err, sizeof(err));
            set_live_progress(100, "Finishing...");
        }
        hstore_refresh_installed_state(a); hstore_fp_refresh_installed(a);
        snprintf(j->msg, sizeof(j->msg), "%s", j->ok ? (up ? "Updated successfully!" : "Installed successfully!") : (err[0] ? err : "Failed"));
    } else if (j->kind == JOB_REMOVE) {
        set_live_progress(35, "Removing package...");
        j->ok = j->entry.is_flatpak ? hstore_fp_remove(&j->entry, err, sizeof(err))
                                    : hstore_remove_pkg(a, &j->entry, err, sizeof(err));
        set_live_progress(100, "Cleaned up");
        hstore_refresh_installed_state(a); hstore_fp_refresh_installed(a);
        snprintf(j->msg, sizeof(j->msg), "%s", j->ok ? "Uninstalled successfully!" : (err[0] ? err : "Uninstall failed"));
    } else if (j->kind == JOB_UPDATE_ALL) {
        int tot = 0, done = 0, fail = 0;
        for (int i = 0; i < a->app_cnt; i++)     if (a->apps[i].update_avail) tot++;
        for (int i = 0; i < a->fp_inst_cnt; i++) if (a->fp_installed[i].update_avail) tot++;
        if (tot < 1) tot = 1;
        int cur = 0;
        for (int i = 0; i < a->app_cnt; i++) if (a->apps[i].update_avail) {
            cur++; set_live_progress((cur * 100) / tot, a->apps[i].name);
            if (hstore_install_or_update(a, &a->apps[i], err, sizeof(err))) done++; else fail++;
        }
        for (int i = 0; i < a->fp_inst_cnt; i++) if (a->fp_installed[i].update_avail) {
            cur++; set_live_progress((cur * 100) / tot, a->fp_installed[i].name);
            if (hstore_fp_install_or_update_prog(&a->fp_installed[i], true, on_fp_prog_cb, a, err, sizeof(err))) done++; else fail++;
        }
        hstore_refresh_installed_state(a); hstore_fp_refresh_installed(a);
        j->ok = (fail == 0);
        snprintf(j->msg, sizeof(j->msg), "Updated %d app(s)%s", done, fail ? " (some failed)" : "!");
    }
    g_idle_add(on_job_done_idle, j);
    return NULL;
}

static void start_job(StoreApp *a, StoreJobKind kind, const StoreAppEntry *e, const char *q, int lim) {
    if (kind != JOB_FP_DETAIL && a->busy) return;
    StoreJob *j = g_new0(StoreJob, 1); j->app = a; j->kind = kind; j->limit = lim;
    if (e) j->entry = *e;
    if (q) snprintf(j->query, sizeof(j->query), "%.127s", q);

    if (kind != JOB_FP_DETAIL) {
        char m[192];
        pthread_mutex_lock(&g_prog_mtx);
        g_prog_pct = -1; g_prog_stage[0] = '\0';
        snprintf(g_prog_name, sizeof(g_prog_name), "%.95s", e ? e->name : "");
        if (kind == JOB_INSTALL)         { snprintf(g_prog_verb, sizeof(g_prog_verb), "Installing"); g_prog_pct = 0; }
        else if (kind == JOB_UPDATE)     { snprintf(g_prog_verb, sizeof(g_prog_verb), "Updating");   g_prog_pct = 0; }
        else if (kind == JOB_REMOVE)     { snprintf(g_prog_verb, sizeof(g_prog_verb), "Removing");   g_prog_pct = 0; }
        else if (kind == JOB_UPDATE_ALL) { snprintf(g_prog_verb, sizeof(g_prog_verb), "Updating");   g_prog_pct = 0; }
        else                             { snprintf(g_prog_verb, sizeof(g_prog_verb), "Working"); }
        pthread_mutex_unlock(&g_prog_mtx);

        if (kind == JOB_REFRESH)        snprintf(m, sizeof(m), "Syncing Hikmah OS & full Flathub catalog...");
        else if (kind == JOB_FP_CAT)    snprintf(m, sizeof(m), "Loading %s apps from Flathub...", j->query);
        else if (kind == JOB_FP_SEARCH) snprintf(m, sizeof(m), "Searching all Flathub & Hikmah apps for \"%s\"...", j->query);
        else if (kind == JOB_INSTALL)   snprintf(m, sizeof(m), "Installing %s — 0%%", j->entry.name);
        else if (kind == JOB_UPDATE)    snprintf(m, sizeof(m), "Updating %s — 0%%", j->entry.name);
        else if (kind == JOB_REMOVE)    snprintf(m, sizeof(m), "Removing %s — 0%%", j->entry.name);
        else                            snprintf(m, sizeof(m), "Updating all available apps...");

        snprintf(a->busy_pkg, sizeof(a->busy_pkg), "%.127s", e ? (e->is_flatpak ? e->flatpak_id : e->id) : "");
        set_busy(a, true, m);

        if (kind == JOB_INSTALL || kind == JOB_UPDATE || kind == JOB_REMOVE) {
            if (a->in_detail) hstore_render_detail_page(a, &a->detail_entry);
            else rebuild_grid(a);
        }
    }
    pthread_t th;
    if (pthread_create(&th, NULL, worker_thread, j) == 0) pthread_detach(th);
    else { g_free(j); if (kind != JOB_FP_DETAIL) set_busy(a, false, "Thread error"); }
}

static void update_responsive_layout(StoreApp *a) {
    if (!a->sidebar_box || !a->btn_drawer_toggle) return;
    bool show_cats = (!a->search_mode && (a->active_nav == NAV_DISCOVER || a->active_nav == NAV_HIKMAH));
    if (a->search_back_row) { if (a->search_mode) gtk_widget_show(a->search_back_row); else gtk_widget_hide(a->search_back_row); }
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

static void on_card_install(GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; start_job(c->app, JOB_INSTALL, &c->entry, NULL, 0); }
static void on_card_update (GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; start_job(c->app, JOB_UPDATE,  &c->entry, NULL, 0); }
static void on_card_remove (GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; start_job(c->app, JOB_REMOVE,  &c->entry, NULL, 0); }
static void on_card_open   (GtkButton *b, gpointer d) { (void)b; EntryActionCtx *c = d; launch_app(&c->entry); }

static gboolean on_card_body_click(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w; if (ev->button != 1) return FALSE;
    EntryActionCtx *c = d;
    memset(&c->app->detail_data, 0, sizeof(c->app->detail_data));
    snprintf(c->app->detail_data.app_id, sizeof(c->app->detail_data.app_id), "%.127s", c->entry.is_flatpak ? c->entry.flatpak_id : c->entry.id);
    hstore_render_detail_page(c->app, &c->entry);
    if (c->entry.is_flatpak) start_job(c->app, JOB_FP_DETAIL, &c->entry, NULL, 0);
    return TRUE;
}

static GtkWidget *build_app_card(StoreApp *a, const StoreAppEntry *e) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); hstore_add_cls(card, "hst-card");
    gtk_widget_set_size_request(card, 240, 126); gtk_widget_set_valign(card, GTK_ALIGN_START); gtk_widget_set_vexpand(card, FALSE);
    EntryActionCtx *ctx = g_new0(EntryActionCtx, 1); ctx->app = a; ctx->entry = *e;
    g_object_set_data_full(G_OBJECT(card), "act-ctx", ctx, g_free);

    GtkWidget *eb = gtk_event_box_new(); gtk_event_box_set_visible_window(GTK_EVENT_BOX(eb), FALSE);
    gtk_widget_add_events(eb, GDK_BUTTON_PRESS_MASK); g_signal_connect(eb, "button-press-event", G_CALLBACK(on_card_body_click), ctx);
    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *ic = e->is_flatpak ? hstore_make_fp_icon(a, e, 48) : hstore_make_app_badge_icon(a, e->id, e->category);
    gtk_widget_set_valign(ic, GTK_ALIGN_START); gtk_box_pack_start(GTK_BOX(hdr), ic, FALSE, FALSE, 0);

    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    GtkWidget *nm = gtk_label_new(e->name); gtk_label_set_xalign(GTK_LABEL(nm), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(nm), PANGO_ELLIPSIZE_END); hstore_add_cls(nm, "hst-cname");
    GtkWidget *ds = gtk_label_new(e->desc); gtk_label_set_xalign(GTK_LABEL(ds), 0.0f); gtk_label_set_line_wrap(GTK_LABEL(ds), TRUE); gtk_label_set_lines(GTK_LABEL(ds), 2); gtk_label_set_ellipsize(GTK_LABEL(ds), PANGO_ELLIPSIZE_END); hstore_add_cls(ds, "hst-cdesc");
    gtk_box_pack_start(GTK_BOX(tb), nm, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(tb), ds, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), tb, TRUE, TRUE, 0); gtk_container_add(GTK_CONTAINER(eb), hdr);
    gtk_box_pack_start(GTK_BOX(card), eb, TRUE, TRUE, 0);

    const char *pkg_key = e->is_flatpak ? e->flatpak_id : e->id;
    bool is_me_busy = (a->busy && a->busy_pkg[0] && strcmp(a->busy_pkg, pkg_key) == 0);

    GtkWidget *act = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    if (e->is_protected) gtk_box_pack_start(GTK_BOX(act), hstore_make_pill("Core System", "hst-pill-core"), FALSE, FALSE, 0);
    else if (e->installed && !e->update_avail) gtk_box_pack_start(GTK_BOX(act), hstore_make_pill("Installed", "hst-pill-ok"), FALSE, FALSE, 0);
    else if (e->is_flatpak && e->category[0] && strcasecmp(e->category, "Flathub") != 0 && strcasecmp(e->category, "App") != 0)
        gtk_box_pack_start(GTK_BOX(act), hstore_make_pill(e->category, "hst-pill"), FALSE, FALSE, 0);
    else if (!e->is_flatpak && e->version[0]) gtk_box_pack_start(GTK_BOX(act), hstore_make_pill(e->version, "hst-pill"), FALSE, FALSE, 0);

    if (is_me_busy) {
        char bt[48];
        pthread_mutex_lock(&g_prog_mtx);
        if (g_prog_pct >= 0) snprintf(bt, sizeof(bt), "%s %d%%", g_prog_verb, g_prog_pct);
        else                 snprintf(bt, sizeof(bt), "%s...", g_prog_verb);
        double fr = (g_prog_pct >= 0) ? ((double)g_prog_pct / 100.0) : 0.0;
        pthread_mutex_unlock(&g_prog_mtx);

        GtkWidget *bb = gtk_button_new_with_label(bt); hstore_add_cls(bb, "hst-btn-busy");
        gtk_widget_set_sensitive(bb, FALSE);
        gtk_box_pack_end(GTK_BOX(act), bb, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(card), act, FALSE, FALSE, 0);

        GtkWidget *pb = gtk_progress_bar_new(); hstore_add_cls(pb, "hst-inline");
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(pb), fr);
        gtk_box_pack_start(GTK_BOX(card), pb, FALSE, FALSE, 0);

        g_card_prog_btn = bb; g_card_prog_bar = pb;
        g_signal_connect(bb, "destroy", G_CALLBACK(on_widget_nulled), &g_card_prog_btn);
        g_signal_connect(pb, "destroy", G_CALLBACK(on_widget_nulled), &g_card_prog_bar);
        return card;
    }

    if (!e->installed) {
        GtkWidget *bi = gtk_button_new_with_label("Install"); hstore_add_cls(bi, "hst-btn-pri");
        gtk_widget_set_sensitive(bi, !a->busy);
        g_signal_connect(bi, "clicked", G_CALLBACK(on_card_install), ctx); gtk_box_pack_end(GTK_BOX(act), bi, FALSE, FALSE, 0);
    } else {
        if (!e->is_protected) {
            GtkWidget *bd = hstore_make_icon_btn(ST_IC_TRASH, NULL, 14); hstore_add_cls(bd, "hst-btn-del");
            gtk_widget_set_sensitive(bd, !a->busy);
            g_signal_connect(bd, "clicked", G_CALLBACK(on_card_remove), ctx); gtk_box_pack_end(GTK_BOX(act), bd, FALSE, FALSE, 0);
        }
        GtkWidget *ba = gtk_button_new_with_label(e->update_avail ? "Update" : "Open");
        hstore_add_cls(ba, e->update_avail ? "hst-btn-pri" : "hst-btn");
        if (e->update_avail) gtk_widget_set_sensitive(ba, !a->busy);
        g_signal_connect(ba, "clicked", G_CALLBACK(e->update_avail ? on_card_update : on_card_open), ctx);
        gtk_box_pack_end(GTK_BOX(act), ba, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(card), act, FALSE, FALSE, 0);
    return card;
}

static GtkWidget *build_installed_row(StoreApp *a, const StoreAppEntry *e) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12); hstore_add_cls(row, "hst-list-row");
    EntryActionCtx *ctx = g_new0(EntryActionCtx, 1); ctx->app = a; ctx->entry = *e;
    g_object_set_data_full(G_OBJECT(row), "act-ctx", ctx, g_free);

    GtkWidget *eb = gtk_event_box_new(); gtk_event_box_set_visible_window(GTK_EVENT_BOX(eb), FALSE);
    gtk_widget_add_events(eb, GDK_BUTTON_PRESS_MASK); g_signal_connect(eb, "button-press-event", G_CALLBACK(on_card_body_click), ctx);
    GtkWidget *lhs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_pack_start(GTK_BOX(lhs), e->is_flatpak ? hstore_make_fp_icon(a, e, 36) : hstore_make_app_badge_icon(a, e->id, e->category), FALSE, FALSE, 0);
    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2); gtk_widget_set_valign(tb, GTK_ALIGN_CENTER);
    GtkWidget *nm = gtk_label_new(e->name); gtk_label_set_xalign(GTK_LABEL(nm), 0.0f); hstore_add_cls(nm, "hst-cname");
    char sub[128]; snprintf(sub, sizeof(sub), "%s  •  %s", e->is_flatpak ? "Flathub" : "Hikmah OS", e->installed_ver[0] ? e->installed_ver : e->version);
    GtkWidget *sb = gtk_label_new(sub); gtk_label_set_xalign(GTK_LABEL(sb), 0.0f); hstore_add_cls(sb, "hst-sub");
    gtk_box_pack_start(GTK_BOX(tb), nm, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(tb), sb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(lhs), tb, TRUE, TRUE, 0); gtk_container_add(GTK_CONTAINER(eb), lhs);
    gtk_box_pack_start(GTK_BOX(row), eb, TRUE, TRUE, 0);

    GtkWidget *bo = gtk_button_new_with_label("Open"); hstore_add_cls(bo, "hst-btn"); g_signal_connect(bo, "clicked", G_CALLBACK(on_card_open), ctx);
    if (e->is_protected) gtk_box_pack_end(GTK_BOX(row), hstore_make_pill("Core System", "hst-pill-core"), FALSE, FALSE, 0);
    else { GtkWidget *bd = gtk_button_new_with_label("Uninstall"); hstore_add_cls(bd, "hst-btn-del"); gtk_widget_set_sensitive(bd, !a->busy); g_signal_connect(bd, "clicked", G_CALLBACK(on_card_remove), ctx); gtk_box_pack_end(GTK_BOX(row), bd, FALSE, FALSE, 0); }
    gtk_box_pack_end(GTK_BOX(row), bo, FALSE, FALSE, 0);
    return row;
}

static void clear_container(GtkWidget *c) {
    GList *k = gtk_container_get_children(GTK_CONTAINER(c));
    for (GList *l = k; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(k);
}

static void on_hero_prev(GtkButton *b, gpointer d) { (void)b; g_hero_idx = (g_hero_idx + 4) % 5; rebuild_hero_banner(d); }
static void on_hero_next(GtkButton *b, gpointer d) { (void)b; g_hero_idx = (g_hero_idx + 1) % 5; rebuild_hero_banner(d); }
static gboolean on_hero_auto_tick(gpointer d) {
    StoreApp *a = d;
    if (!a->in_detail && !a->search_mode && a->active_nav == NAV_DISCOVER && a->sub_cat == 0 && a->fp_feat_cnt >= 5) {
        g_hero_idx = (g_hero_idx + 1) % 5; rebuild_hero_banner(a);
    }
    return G_SOURCE_CONTINUE;
}

static void rebuild_hero_banner(StoreApp *a) {
    if (!g_hero_card_box || a->fp_feat_cnt == 0) return;
    int idx = g_hero_idx % (a->fp_feat_cnt < 5 ? a->fp_feat_cnt : 5);
    const StoreAppEntry *e = &a->fp_featured[idx];
    clear_container(g_hero_card_box);

    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    char hc[24]; snprintf(hc, sizeof(hc), "hst-hero-%d", idx % 5); hstore_add_cls(card, hc);
    gtk_widget_set_size_request(card, -1, 168);

    GtkWidget *bp = gtk_button_new_with_label("‹"); hstore_add_cls(bp, "hst-hero-nav"); gtk_widget_set_valign(bp, GTK_ALIGN_CENTER);
    g_signal_connect(bp, "clicked", G_CALLBACK(on_hero_prev), a); gtk_box_pack_start(GTK_BOX(card), bp, FALSE, FALSE, 0);

    EntryActionCtx *ctx = g_new0(EntryActionCtx, 1); ctx->app = a; ctx->entry = *e;
    g_object_set_data_full(G_OBJECT(card), "h-ctx", ctx, g_free);
    GtkWidget *eb = gtk_event_box_new(); gtk_event_box_set_visible_window(GTK_EVENT_BOX(eb), FALSE);
    gtk_widget_add_events(eb, GDK_BUTTON_PRESS_MASK); g_signal_connect(eb, "button-press-event", G_CALLBACK(on_card_body_click), ctx);

    GtkWidget *mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_valign(mid, GTK_ALIGN_CENTER); gtk_widget_set_halign(mid, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(mid), hstore_make_fp_icon(a, e, 64), FALSE, FALSE, 0);
    GtkWidget *t = gtk_label_new(e->name); hstore_add_cls(t, "hst-hero-title");
    GtkWidget *s = gtk_label_new(e->desc); hstore_add_cls(s, "hst-hero-sub"); gtk_label_set_ellipsize(GTK_LABEL(s), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(mid), t, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(mid), s, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(eb), mid); gtk_box_pack_start(GTK_BOX(card), eb, TRUE, TRUE, 0);

    GtkWidget *bn = gtk_button_new_with_label("›"); hstore_add_cls(bn, "hst-hero-nav"); gtk_widget_set_valign(bn, GTK_ALIGN_CENTER);
    g_signal_connect(bn, "clicked", G_CALLBACK(on_hero_next), a); gtk_box_pack_end(GTK_BOX(card), bn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_hero_card_box), card, TRUE, TRUE, 0); gtk_widget_show_all(g_hero_card_box);

    if (g_hero_dots_box) {
        clear_container(g_hero_dots_box);
        char ds[64] = ""; for (int i = 0; i < 5; i++) strncat(ds, (i == idx) ? "●  " : "○  ", sizeof(ds) - strlen(ds) - 1);
        GtkWidget *dl = gtk_label_new(ds); hstore_add_cls(dl, "hst-sub");
        gtk_box_pack_start(GTK_BOX(g_hero_dots_box), dl, FALSE, FALSE, 0); gtk_widget_show_all(g_hero_dots_box);
    }
}

static void select_subcat(StoreApp *a, int sub) {
    a->sub_cat = sub; a->fp_cat_limit = 36; rebuild_category_bar(a);
    if (a->active_nav == NAV_DISCOVER && sub > 0) start_job(a, JOB_FP_CAT, NULL, g_fp_cats[sub], a->fp_cat_limit);
    else rebuild_grid(a);
}
static void on_tile_click(GtkButton *b, gpointer d)  { select_subcat(d, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "tile-cat"))); }
static void on_subcat_pill(GtkButton *b, gpointer d) { select_subcat(d, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "sc-idx"))); }
static void on_subcat_combo(GtkComboBox *cb, gpointer d) { if (!g_ignore_combo) { int i = gtk_combo_box_get_active(cb); if (i >= 0) select_subcat(d, i); } }
static void on_load_more(GtkButton *b, gpointer d) {
    (void)b; StoreApp *a = d;
    if (a->active_nav == NAV_DISCOVER && a->sub_cat > 0 && !a->search_mode) {
        a->fp_cat_limit += 36; if (a->fp_cat_limit > HSTORE_MAX_FP_APPS) a->fp_cat_limit = HSTORE_MAX_FP_APPS;
        start_job(a, JOB_FP_CAT, NULL, g_fp_cats[a->sub_cat], a->fp_cat_limit);
    }
}

static bool matches_search(const StoreAppEntry *e, const char *q) {
    return (!q || !q[0]) || strcasestr(e->name, q) || strcasestr(e->id, q) || strcasestr(e->desc, q) || strcasestr(e->category, q);
}
static bool matches_hik_subcat(const StoreAppEntry *e, int sub) {
    if (sub <= 0) return true;
    const char *w = g_hik_cats[sub];
    return strcasestr(e->category, w) || (!strcmp(w, "Media & Graphics") && (strcasestr(e->category, "media") || strcasestr(e->category, "graphic"))) || (!strcmp(w, "Utilities") && strcasestr(e->category, "util"));
}

static void update_sidebar_counts(StoreApp *a) {
    int inst = a->fp_inst_cnt, upd = 0;
    for (int i = 0; i < a->app_cnt; i++)     { if (a->apps[i].installed) inst++; if (a->apps[i].update_avail) upd++; }
    for (int i = 0; i < a->fp_inst_cnt; i++) { if (a->fp_installed[i].update_avail) upd++; }
    char b[16];
    if (a->nav_count_lbls[NAV_HIKMAH])    { snprintf(b, sizeof(b), "%d", a->app_cnt); gtk_label_set_text(GTK_LABEL(a->nav_count_lbls[NAV_HIKMAH]), b); }
    if (a->nav_count_lbls[NAV_INSTALLED]) { snprintf(b, sizeof(b), "%d", inst);       gtk_label_set_text(GTK_LABEL(a->nav_count_lbls[NAV_INSTALLED]), b); }
    if (a->nav_count_lbls[NAV_UPDATES])   { snprintf(b, sizeof(b), "%d", upd);        gtk_label_set_text(GTK_LABEL(a->nav_count_lbls[NAV_UPDATES]), b); if (upd > 0) gtk_widget_show(a->nav_count_lbls[NAV_UPDATES]); else gtk_widget_hide(a->nav_count_lbls[NAV_UPDATES]); }
    if (a->btn_update_all) { if (a->active_nav == NAV_UPDATES && upd > 0) gtk_widget_show(a->btn_update_all); else gtk_widget_hide(a->btn_update_all); }
}

static void rebuild_grid(StoreApp *a) {
    g_card_prog_btn = NULL; g_card_prog_bar = NULL;
    clear_container(a->apps_flow); clear_container(g_inst_list_box); gtk_widget_hide(a->btn_load_more);
    bool is_home = (!a->search_mode && a->active_nav == NAV_DISCOVER && a->sub_cat == 0);
    if (is_home) { rebuild_hero_banner(a); gtk_widget_show(g_home_hero_wrap); gtk_widget_show(g_tiles_flow); gtk_widget_show(g_sec_lbl); }
    else         { gtk_widget_hide(g_home_hero_wrap); gtk_widget_hide(g_tiles_flow); gtk_widget_hide(g_sec_lbl); }

    int shown = 0;
    if (a->search_mode) {
        gtk_widget_hide(g_inst_list_box); gtk_widget_show(a->apps_flow);
        gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Search Results");
        for (int i = 0; i < a->app_cnt; i++) if (matches_search(&a->apps[i], a->search_query)) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->apps[i]), -1); shown++; }
        for (int i = 0; i < a->fp_view_cnt; i++) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_view[i]), -1); shown++; }
        char si[192]; snprintf(si, sizeof(si), "Showing %d results for \"%s\" (Hikmah OS + Flathub)", shown, a->search_query);
        gtk_label_set_text(GTK_LABEL(a->lbl_search_info), si); gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), si);
    } else if (a->active_nav == NAV_INSTALLED) {
        gtk_widget_hide(a->apps_flow); gtk_widget_show(g_inst_list_box);
        gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Installed Apps");
        for (int i = 0; i < a->app_cnt; i++)     if (a->apps[i].installed) { gtk_box_pack_start(GTK_BOX(g_inst_list_box), build_installed_row(a, &a->apps[i]), FALSE, FALSE, 0); shown++; }
        for (int i = 0; i < a->fp_inst_cnt; i++) { gtk_box_pack_start(GTK_BOX(g_inst_list_box), build_installed_row(a, &a->fp_installed[i]), FALSE, FALSE, 0); shown++; }
        char sub[128]; snprintf(sub, sizeof(sub), "%d installed apps (Hikmah OS + Flathub)", shown); gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);
    } else {
        gtk_widget_hide(g_inst_list_box); gtk_widget_show(a->apps_flow);
        if (is_home) {
            gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Explore Flathub");
            for (int i = 0; i < a->fp_feat_cnt; i++) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_featured[i]), -1); shown++; }
            char sub[160];
            if (a->fp_index_total > 0) snprintf(sub, sizeof(sub), "%d+ Flathub apps available  •  Search or pick any category", a->fp_index_total);
            else snprintf(sub, sizeof(sub), "Daily essentials & recommended apps  •  Press Enter in Search for full Flathub");
            gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);
        } else if (a->active_nav == NAV_DISCOVER && a->sub_cat > 0) {
            char ht[96]; snprintf(ht, sizeof(ht), "%s Apps (Flathub)", g_fp_cats[a->sub_cat]); gtk_label_set_text(GTK_LABEL(a->lbl_header_title), ht);
            for (int i = 0; i < a->fp_view_cnt; i++) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_view[i]), -1); shown++; }
            char sub[160]; snprintf(sub, sizeof(sub), "Showing %d of %d %s apps on Flathub", shown, a->fp_view_total, g_fp_cats[a->sub_cat]); gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);
            if (a->fp_view_cnt < a->fp_view_total && a->fp_view_cnt < HSTORE_MAX_FP_APPS) {
                char lm[64]; snprintf(lm, sizeof(lm), "Load More (%d remaining)", a->fp_view_total - a->fp_view_cnt);
                gtk_button_set_label(GTK_BUTTON(a->btn_load_more), lm); gtk_widget_show(a->btn_load_more);
            }
        } else if (a->active_nav == NAV_HIKMAH) {
            gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Hikmah OS Apps");
            for (int i = 0; i < a->app_cnt; i++) if (matches_hik_subcat(&a->apps[i], a->sub_cat)) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->apps[i]), -1); shown++; }
            char sub[128]; snprintf(sub, sizeof(sub), "%d official Hikmah OS 2.0 native apps", shown); gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);
        } else {
            gtk_label_set_text(GTK_LABEL(a->lbl_header_title), "Available Updates");
            for (int i = 0; i < a->app_cnt; i++)     if (a->apps[i].update_avail)         { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->apps[i]), -1); shown++; }
            for (int i = 0; i < a->fp_inst_cnt; i++) if (a->fp_installed[i].update_avail) { gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), build_app_card(a, &a->fp_installed[i]), -1); shown++; }
            char sub[128]; snprintf(sub, sizeof(sub), "%d update(s) ready across Hikmah OS & Flathub", shown); gtk_label_set_text(GTK_LABEL(a->lbl_header_sub), sub);
        }
    }
    if (shown == 0) {
        GtkWidget *emp = gtk_label_new(a->active_nav == NAV_UPDATES ? "All Hikmah OS & Flathub apps are up to date!" : "No apps matched. Try another search or Refresh.");
        hstore_add_cls(emp, "hst-sub"); gtk_widget_set_margin_top(emp, 24);
        if (a->active_nav == NAV_INSTALLED) gtk_box_pack_start(GTK_BOX(g_inst_list_box), emp, FALSE, FALSE, 0);
        else gtk_flow_box_insert(GTK_FLOW_BOX(a->apps_flow), emp, -1);
    }
    gtk_widget_show_all(a->apps_flow); gtk_widget_show_all(g_inst_list_box);
}

static void rebuild_category_bar(StoreApp *a) {
    clear_container(a->cat_strip_box);
    g_ignore_combo = true; gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(a->cat_combo));
    const char **cats = (a->active_nav == NAV_DISCOVER) ? g_fp_cats : g_hik_cats;
    int n = (a->active_nav == NAV_DISCOVER) ? g_fp_ncats : g_hik_ncats;
    if (a->sub_cat >= n) a->sub_cat = 0;
    for (int i = 0; i < n; i++) {
        GtkWidget *pb = gtk_button_new_with_label(cats[i]); hstore_add_cls(pb, "hst-cat-pill");
        if (i == a->sub_cat) hstore_add_cls(pb, "hst-cat-on");
        g_object_set_data(G_OBJECT(pb), "sc-idx", GINT_TO_POINTER(i));
        g_signal_connect(pb, "clicked", G_CALLBACK(on_subcat_pill), a);
        gtk_box_pack_start(GTK_BOX(a->cat_strip_box), pb, FALSE, FALSE, 0);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(a->cat_combo), cats[i]);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->cat_combo), a->sub_cat);
    g_ignore_combo = false; gtk_widget_show_all(a->cat_strip_box); update_responsive_layout(a);
}

static void exit_search_mode(StoreApp *a) {
    a->search_mode = false; a->search_query[0] = '\0';
    gtk_entry_set_text(GTK_ENTRY(a->search_entry), "");
    hstore_ui_close_detail(a); update_responsive_layout(a); rebuild_grid(a);
}
static void on_search_back(GtkButton *b, gpointer d) { (void)b; exit_search_mode(d); }

static void select_nav(StoreApp *a, int nav) {
    a->active_nav = nav; a->sub_cat = 0; a->search_mode = false; a->search_query[0] = '\0';
    if (a->search_entry) gtk_entry_set_text(GTK_ENTRY(a->search_entry), "");
    hstore_ui_close_detail(a); if (a->narrow_mode) set_drawer_open(a, false);
    for (int i = 0; i < NAV_COUNT; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(a->sidebar_btns[i]);
        if (i == nav) gtk_style_context_add_class(sc, "hst-nav-on"); else gtk_style_context_remove_class(sc, "hst-nav-on");
    }
    rebuild_category_bar(a); update_sidebar_counts(a); rebuild_grid(a);
}

static void on_nav_click(GtkButton *b, gpointer d) { select_nav(d, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "nav-idx"))); }
static void on_search_activate(GtkEntry *e, gpointer d) {
    StoreApp *a = d; const char *q = gtk_entry_get_text(e);
    if (!q || !q[0]) { exit_search_mode(a); return; }
    a->search_mode = true; snprintf(a->search_query, sizeof(a->search_query), "%.127s", q);
    hstore_ui_close_detail(a); update_responsive_layout(a); start_job(a, JOB_FP_SEARCH, NULL, q, 60);
}
static void on_search_changed(GtkEditable *e, gpointer d) { StoreApp *a = d; const char *q = gtk_entry_get_text(GTK_ENTRY(e)); if (a->search_mode && (!q || !q[0])) exit_search_mode(a); }
static void on_refresh_click(GtkButton *b, gpointer d)    { (void)b; start_job(d, JOB_REFRESH, NULL, NULL, 0); }
static void on_update_all_click(GtkButton *b, gpointer d) { (void)b; start_job(d, JOB_UPDATE_ALL, NULL, NULL, 0); }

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
    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL); hstore_add_cls(app.win, "hst-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Hikmah Store"); gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-store");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 1080, 680); gtk_window_set_resizable(GTK_WINDOW(app.win), TRUE);
    { GdkGeometry g = {0}; g.min_width = 485; g.min_height = 420; gtk_window_set_geometry_hints(GTK_WINDOW(app.win), NULL, &g, GDK_HINT_MIN_SIZE); }
    g_signal_connect(app.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(app.win, "size-allocate", G_CALLBACK(on_win_alloc), &app);

    app.root_overlay = gtk_overlay_new(); gtk_container_add(GTK_CONTAINER(app.win), app.root_overlay);
    GtkWidget *main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_container_add(GTK_CONTAINER(app.root_overlay), main_hbox);

    app.sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6); hstore_add_cls(app.sidebar_box, "hst-side");
    gtk_widget_set_size_request(app.sidebar_box, 214, -1);
    GtkWidget *br = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8); gtk_widget_set_margin_bottom(br, 10);
    gtk_box_pack_start(GTK_BOX(br), hstore_make_icon(ST_IC_STORE, 22), FALSE, FALSE, 0);
    GtkWidget *bl = gtk_label_new("Hikmah Store"); hstore_add_cls(bl, "hst-brand");
    gtk_box_pack_start(GTK_BOX(br), bl, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(app.sidebar_box), br, FALSE, FALSE, 0);

    const char *nlbls[NAV_COUNT] = { "Explore", "Hikmah OS Apps", "Installed", "Updates" };
    const StoreIconKind nics[NAV_COUNT] = { ST_IC_ALL, ST_IC_STORE, ST_IC_INSTALLED, ST_IC_UPDATES };
    for (int i = 0; i < NAV_COUNT; i++) {
        GtkWidget *btn = gtk_button_new(); gtk_widget_set_can_focus(btn, FALSE); hstore_add_cls(btn, "hst-nav");
        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
        gtk_box_pack_start(GTK_BOX(hb), hstore_make_icon(nics[i], 16), FALSE, FALSE, 0);
        GtkWidget *lb = gtk_label_new(nlbls[i]); gtk_label_set_xalign(GTK_LABEL(lb), 0.0f); gtk_box_pack_start(GTK_BOX(hb), lb, TRUE, TRUE, 0);
        if (i != NAV_DISCOVER) { app.nav_count_lbls[i] = gtk_label_new("0"); hstore_add_cls(app.nav_count_lbls[i], "hst-badge-cnt"); gtk_box_pack_end(GTK_BOX(hb), app.nav_count_lbls[i], FALSE, FALSE, 0); }
        gtk_container_add(GTK_CONTAINER(btn), hb); g_object_set_data(G_OBJECT(btn), "nav-idx", GINT_TO_POINTER(i));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_nav_click), &app); app.sidebar_btns[i] = btn;
        gtk_box_pack_start(GTK_BOX(app.sidebar_box), btn, FALSE, FALSE, 0);
    }
    GtkWidget *vl = gtk_label_new("Hikmah Store v" HSTORE_VER " • Flathub"); hstore_add_cls(vl, "hst-sub"); gtk_label_set_xalign(GTK_LABEL(vl), 0.0f);
    gtk_box_pack_end(GTK_BOX(app.sidebar_box), vl, FALSE, FALSE, 4); gtk_box_pack_start(GTK_BOX(main_hbox), app.sidebar_box, FALSE, FALSE, 0);

    GtkWidget *rcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_box_pack_start(GTK_BOX(main_hbox), rcol, TRUE, TRUE, 0);
    app.hdr_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_container_set_border_width(GTK_CONTAINER(app.hdr_wrap), 14);
    GtkWidget *tr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.btn_drawer_toggle = gtk_button_new_with_label("☰"); gtk_widget_set_can_focus(app.btn_drawer_toggle, FALSE); hstore_add_cls(app.btn_drawer_toggle, "hst-btn");
    g_signal_connect(app.btn_drawer_toggle, "clicked", G_CALLBACK(on_drawer_toggle), &app); gtk_box_pack_start(GTK_BOX(tr), app.btn_drawer_toggle, FALSE, FALSE, 0);

    GtkWidget *tc = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    app.lbl_header_title = gtk_label_new("Explore Flathub"); gtk_label_set_xalign(GTK_LABEL(app.lbl_header_title), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header_title), PANGO_ELLIPSIZE_END); hstore_add_cls(app.lbl_header_title, "hst-htitle");
    app.lbl_header_sub = gtk_label_new("Indexing catalogs..."); gtk_label_set_xalign(GTK_LABEL(app.lbl_header_sub), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header_sub), PANGO_ELLIPSIZE_END); hstore_add_cls(app.lbl_header_sub, "hst-sub");
    gtk_box_pack_start(GTK_BOX(tc), app.lbl_header_title, FALSE, FALSE, 0); gtk_box_pack_start(GTK_BOX(tc), app.lbl_header_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tr), tc, TRUE, TRUE, 0);

    app.btn_update_all = gtk_button_new_with_label("Update All"); hstore_add_cls(app.btn_update_all, "hst-btn-pri");
    g_signal_connect(app.btn_update_all, "clicked", G_CALLBACK(on_update_all_click), &app); gtk_box_pack_end(GTK_BOX(tr), app.btn_update_all, FALSE, FALSE, 0);
    app.btn_refresh = hstore_make_icon_btn(ST_IC_REFRESH, "Refresh", 14); hstore_add_cls(app.btn_refresh, "hst-btn");
    g_signal_connect(app.btn_refresh, "clicked", G_CALLBACK(on_refresh_click), &app); gtk_box_pack_end(GTK_BOX(tr), app.btn_refresh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_wrap), tr, FALSE, FALSE, 0);

    app.search_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.search_entry = gtk_entry_new(); hstore_add_cls(app.search_entry, "hst-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search 2,800+ Flathub & Hikmah OS apps (press Enter)...");
    g_signal_connect(app.search_entry, "changed", G_CALLBACK(on_search_changed), &app);
    g_signal_connect(app.search_entry, "activate", G_CALLBACK(on_search_activate), &app);
    gtk_box_pack_start(GTK_BOX(app.search_row), app.search_entry, TRUE, TRUE, 0);
    app.cat_combo = gtk_combo_box_text_new(); g_signal_connect(app.cat_combo, "changed", G_CALLBACK(on_subcat_combo), &app);
    gtk_box_pack_end(GTK_BOX(app.search_row), app.cat_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_wrap), app.search_row, FALSE, FALSE, 0);

    app.search_back_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *sbk = gtk_button_new_with_label("← Back to Home"); hstore_add_cls(sbk, "hst-btn");
    g_signal_connect(sbk, "clicked", G_CALLBACK(on_search_back), &app);
    app.lbl_search_info = gtk_label_new(""); hstore_add_cls(app.lbl_search_info, "hst-sub");
    gtk_box_pack_start(GTK_BOX(app.search_back_row), sbk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.search_back_row), app.lbl_search_info, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_wrap), app.search_back_row, FALSE, FALSE, 0);

    app.cat_strip_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app.cat_strip_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(app.cat_strip_scroll), FALSE);
    app.cat_strip_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_add(GTK_CONTAINER(app.cat_strip_scroll), app.cat_strip_box);
    gtk_box_pack_start(GTK_BOX(app.hdr_wrap), app.cat_strip_scroll, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rcol), app.hdr_wrap, FALSE, FALSE, 0);

    app.main_stack = gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(app.main_stack), FALSE); gtk_stack_set_vhomogeneous(GTK_STACK(app.main_stack), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(app.main_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE); gtk_stack_set_transition_duration(GTK_STACK(app.main_stack), 110);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sc), FALSE);
    GtkWidget *scroll_vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(scroll_vb), 14); gtk_widget_set_valign(scroll_vb, GTK_ALIGN_START);

    g_home_hero_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    g_hero_card_box  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_hero_dots_box  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0); gtk_widget_set_halign(g_hero_dots_box, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(g_home_hero_wrap), g_hero_card_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_home_hero_wrap), g_hero_dots_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(scroll_vb), g_home_hero_wrap, FALSE, FALSE, 0);

    g_tiles_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(g_tiles_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(g_tiles_flow), TRUE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(g_tiles_flow), 10); gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(g_tiles_flow), 10);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(g_tiles_flow), 2); gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(g_tiles_flow), 3);
    gtk_widget_set_valign(g_tiles_flow, GTK_ALIGN_START);
    const char *tlbls[6] = { "Socialize & Internet", "Create & Media", "Work & Office", "Develop", "Utilities & Tools", "Play & Games" };
    for (int i = 0; i < 6; i++) {
        GtkWidget *tb = gtk_button_new_with_label(tlbls[i]); char tc_cls[24]; snprintf(tc_cls, sizeof(tc_cls), "hst-tile-%d", i);
        hstore_add_cls(tb, "hst-tile"); hstore_add_cls(tb, tc_cls);
        g_object_set_data(G_OBJECT(tb), "tile-cat", GINT_TO_POINTER(i + 1));
        g_signal_connect(tb, "clicked", G_CALLBACK(on_tile_click), &app); gtk_flow_box_insert(GTK_FLOW_BOX(g_tiles_flow), tb, -1);
    }
    gtk_box_pack_start(GTK_BOX(scroll_vb), g_tiles_flow, FALSE, FALSE, 0);

    g_sec_lbl = gtk_label_new("Recommended & Daily Essentials"); gtk_label_set_xalign(GTK_LABEL(g_sec_lbl), 0.0f); hstore_add_cls(g_sec_lbl, "hst-sec-title");
    gtk_box_pack_start(GTK_BOX(scroll_vb), g_sec_lbl, FALSE, FALSE, 0);

    app.apps_flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app.apps_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app.apps_flow), 10); gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app.apps_flow), 10);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app.apps_flow), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app.apps_flow), 1); gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app.apps_flow), 3);
    gtk_widget_set_valign(app.apps_flow, GTK_ALIGN_START); gtk_widget_set_vexpand(app.apps_flow, FALSE);
    gtk_box_pack_start(GTK_BOX(scroll_vb), app.apps_flow, FALSE, FALSE, 0);

    g_inst_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8); gtk_widget_set_valign(g_inst_list_box, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(scroll_vb), g_inst_list_box, FALSE, FALSE, 0);

    app.btn_load_more = gtk_button_new_with_label("Load More Apps"); hstore_add_cls(app.btn_load_more, "hst-btn");
    gtk_widget_set_halign(app.btn_load_more, GTK_ALIGN_CENTER); gtk_widget_set_margin_top(app.btn_load_more, 8);
    g_signal_connect(app.btn_load_more, "clicked", G_CALLBACK(on_load_more), &app);
    gtk_box_pack_start(GTK_BOX(scroll_vb), app.btn_load_more, FALSE, FALSE, 4);

    gtk_container_add(GTK_CONTAINER(sc), scroll_vb); gtk_stack_add_named(GTK_STACK(app.main_stack), sc, "grid");

    GtkWidget *dsc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(dsc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(dsc), FALSE);
    app.detail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12); gtk_container_set_border_width(GTK_CONTAINER(app.detail_box), 16);
    gtk_container_add(GTK_CONTAINER(dsc), app.detail_box); gtk_stack_add_named(GTK_STACK(app.main_stack), dsc, "detail");
    gtk_box_pack_start(GTK_BOX(rcol), app.main_stack, TRUE, TRUE, 0);

    app.status_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10); hstore_add_cls(app.status_bar, "hst-status");
    app.lbl_status = gtk_label_new("Ready"); gtk_label_set_xalign(GTK_LABEL(app.lbl_status), 0.0f); hstore_add_cls(app.lbl_status, "hst-sub");
    app.prog_bar = gtk_progress_bar_new(); hstore_add_cls(app.prog_bar, "hst-stat-prog");
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(app.prog_bar), TRUE);
    gtk_widget_set_size_request(app.prog_bar, 175, -1);
    gtk_box_pack_start(GTK_BOX(app.status_bar), app.lbl_status, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.status_bar), app.prog_bar, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(rcol), app.status_bar, FALSE, FALSE, 0);

    app.drawer_scrim = gtk_event_box_new(); hstore_add_cls(app.drawer_scrim, "hst-scrim");
    gtk_widget_set_margin_start(app.drawer_scrim, 214); gtk_widget_add_events(app.drawer_scrim, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(app.drawer_scrim, "button-press-event", G_CALLBACK(on_scrim_press), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.root_overlay), app.drawer_scrim);

    gtk_widget_show_all(app.win);
    gtk_widget_hide(app.prog_bar); gtk_widget_hide(app.btn_update_all);
    gtk_widget_hide(app.drawer_scrim); gtk_widget_hide(app.btn_drawer_toggle);
    gtk_widget_hide(app.cat_combo); gtk_widget_hide(app.search_back_row);
    gtk_widget_hide(app.btn_load_more); gtk_widget_hide(g_inst_list_box);

    hstore_fp_load_featured(&app);
    select_nav(&app, NAV_DISCOVER);
    start_job(&app, JOB_REFRESH, NULL, NULL, 0);
    g_timeout_add(7000, on_hero_auto_tick, &app);
    gtk_main();
    return 0;
}
