#include "hikmah-monitor.h"

#define SIDEBAR_W 208

/* Process TreeView columns */
enum {
    PCOL_PID = 0,
    PCOL_NAME,
    PCOL_STATUS,
    PCOL_CPU_STR,
    PCOL_MEM_STR,
    PCOL_DISK_STR,
    PCOL_USER,
    PCOL_CPU_BG,
    PCOL_MEM_BG,
    PCOL_CPU_VAL,
    PCOL_MEM_VAL,
    PCOL_DISK_VAL,
    PCOL_N
};

/* Startup TreeView columns */
enum {
    SCOL_IDX = 0,
    SCOL_NAME,
    SCOL_STATUS,
    SCOL_SCOPE,
    SCOL_CMD,
    SCOL_STAT_COLOR,
    SCOL_N
};

/* Details TreeView columns */
enum {
    DCOL_PID = 0,
    DCOL_NAME,
    DCOL_STATUS,
    DCOL_USER,
    DCOL_CPU_STR,
    DCOL_MEM_STR,
    DCOL_THREADS,
    DCOL_NICE,
    DCOL_CMD,
    DCOL_N
};

/* Services TreeView columns */
enum {
    VCOL_NAME = 0,
    VCOL_STATE,
    VCOL_SUB,
    VCOL_DESC,
    VCOL_COLOR,
    VCOL_N
};

static void ui_apply_css(MonApp *app);
static void ui_set_drawer_open(MonApp *app, bool open);
static void ui_switch_tab(MonApp *app, MonTab tab);
static void ui_refresh_processes(MonApp *app);
static void ui_refresh_details(MonApp *app);
static void ui_refresh_startup(MonApp *app);
static void ui_refresh_services(MonApp *app);
static void ui_update_footer(MonApp *app);
static void ui_restart_timer(MonApp *app);

static void on_sigusr1(int sig) { (void)sig; g_hm_reload_sys = 1; }

/* ==================== CSS (WINDOWS 11 DARK/LIGHT SYNC) ==================== */
static void ui_apply_css(MonApp *app) {
    bool dk = app->sys_dark;
    const char *bg       = dk ? "#121316" : "#f3f5f9";
    const char *panel    = dk ? "#1a1c22" : "#ffffff";
    const char *card     = dk ? "#20232b" : "#ffffff";
    const char *card_hv  = dk ? "#2a2e39" : "#eaeef5";
    const char *fg       = dk ? "#f3f4f6" : "#15171c";
    const char *sub      = dk ? "#989eab" : "#626875";
    const char *bdr      = dk ? "#2e3340" : "#d6dbe5";
    const char *row_alt  = dk ? "#171920" : "#f8f9fc";
    const char *menu_bg  = dk ? "#23262f" : "#ffffff";
    const char *accent   = app->accent_hex[0] ? app->accent_hex : HM_DEFAULT_ACCENT;

    gchar *css = g_strdup_printf(
        "#hm-win { background-color: %s; color: %s; }\n"
        ".hm-sidebar { background-color: %s; border-right: 1px solid %s; padding: 14px 10px; }\n"
        ".hm-scrim { background-color: rgba(0,0,0,0.48); }\n"
        ".hm-hdr-bar { min-height: 58px; padding: 0 14px; border-bottom: 1px solid %s; }\n"
        ".hm-title { font-size: 17.5px; font-weight: 700; color: %s; }\n"
        ".hm-big-title { font-size: 22px; font-weight: 700; color: %s; }\n"
        ".hm-card-title { font-size: 13.5px; font-weight: 700; color: %s; }\n"
        ".hm-sub { font-size: 11.5px; color: %s; }\n"
        ".hm-stat-val { font-size: 14.5px; font-weight: 700; color: %s; }\n"
        ".hm-stat-box { background-color: %s; border: 1px solid %s; border-radius: 10px; padding: 8px 10px; }\n"
        "button.hm-nav-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 10px; padding: 9px 12px; font-size: 13px; font-weight: 600; }\n"
        "button.hm-nav-btn:hover { background-color: %s; }\n"
        "button.hm-nav-active { background-color: %s; color: #ffffff; }\n"
        "button.hm-nav-active:hover { background-color: %s; color: #ffffff; }\n"
        "button.hm-icon-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 999px; min-width: 34px; min-height: 34px; padding: 0; font-size: 18px; font-weight: 800; }\n"
        "button.hm-icon-btn:hover { background-color: rgba(128,128,128,0.22); }\n"
        "button.hm-pill-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 999px; min-height: 30px; padding: 0 13px; font-size: 12px; font-weight: 600; }\n"
        "button.hm-pill-btn:hover { background-color: %s; color: #ffffff; border-color: %s; }\n"
        "button.hm-pill-btn:disabled { opacity: 0.40; }\n"
        "button.hm-pill-active { background-color: %s; background-image: none; color: #ffffff; border: 1px solid %s; }\n"
        "button.hm-danger-btn { background-color: rgba(229,57,53,0.16); background-image: none; color: #ff5c63; border: 1px solid rgba(229,57,53,0.45); border-radius: 999px; min-height: 30px; padding: 0 13px; font-size: 12px; font-weight: 700; }\n"
        "button.hm-danger-btn:hover { background-color: #e53935; color: #ffffff; }\n"
        "button.hm-danger-btn:disabled { opacity: 0.35; }\n"
        "button.hm-perf-card { background-color: %s; background-image: none; border: 1.5px solid %s; border-radius: 10px; padding: 8px; }\n"
        "button.hm-perf-card:hover { background-color: %s; }\n"
        "button.hm-perf-active { border: 2px solid %s; background-color: %s; }\n"
        ".hm-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; min-height: 30px; padding: 0 12px; }\n"
        ".hm-subbar { background-color: %s; border-bottom: 1px solid %s; padding: 7px 12px; }\n"
        ".hm-footer { background-color: %s; border-top: 1px solid %s; padding: 5px 14px; }\n"
        "treeview.view { background-color: %s; color: %s; font-size: 12.5px; }\n"
        "treeview.view:selected { background-color: %s; color: #ffffff; }\n"
        "treeview.view header button { background-color: %s; background-image: none; color: %s; border: none; border-bottom: 1px solid %s; border-right: 1px solid rgba(128,128,128,0.12); padding: 6px 8px; font-size: 12px; font-weight: 700; }\n"
        "treeview.view header button:hover { background-color: %s; }\n"
        "scrollbar { background-color: transparent; border: none; }\n"
        "scrollbar trough { background-color: transparent; border: none; }\n"
        "scrollbar.vertical trough { min-width: 10px; }\n"
        "scrollbar.horizontal trough { min-height: 10px; }\n"
        "scrollbar.vertical slider { background-color: rgba(140,148,165,0.32); border-radius: 999px; min-width: 6px; min-height: 36px; margin: 2px; border: none; }\n"
        "scrollbar.horizontal slider { background-color: rgba(140,148,165,0.32); border-radius: 999px; min-width: 36px; min-height: 6px; margin: 2px; border: none; }\n"
        "scrollbar slider:hover { background-color: rgba(140,148,165,0.58); }\n"
        "scrollbar slider:active { background-color: rgba(140,148,165,0.78); }\n"
        "scrolledwindow junction { background-color: transparent; border: none; }\n"
        "menu { background-color: %s; color: %s; border: 1px solid %s; border-radius: 8px; padding: 6px 0; min-width: 195px; }\n"
        "menu > menuitem { padding: 7px 16px; color: %s; font-size: 12.5px; }\n"
        "menu > menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "menu > separator { background-color: %s; min-height: 1px; margin: 4px 0; }\n"
        "#hm-win button:focus, #hm-win entry:focus { outline: none; }\n",
        bg, fg,
        panel, bdr,
        bdr,
        fg, fg, fg, sub, fg,
        card, bdr,
        fg, card_hv, accent, accent,
        fg,
        card, fg, bdr, accent, accent,
        accent, accent,
        card, bdr, card_hv, accent, card_hv,
        card, fg, bdr,
        panel, bdr,
        panel, bdr,
        row_alt, fg, accent,
        panel, sub, bdr, card_hv,
        menu_bg, fg, bdr, fg, accent, bdr
    );

    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 10);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
}

/* ==================== PROCESS HELPERS & SORTING ==================== */
static const ProcEntry *find_proc_by_pid(const MonApp *app, int pid) {
    for (int i = 0; i < app->proc_count; i++) {
        if (app->procs[i].pid == pid) return &app->procs[i];
    }
    return NULL;
}

static int get_selected_pid(MonApp *app) {
    GtkWidget *tv = (app->active_nav == NAV_DETAILS) ? app->detail_tree : app->proc_tree;
    if (!tv) return -1;
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(tv));
    GtkTreeModel *model = NULL;
    GtkTreeIter iter;
    if (sel && gtk_tree_selection_get_selected(sel, &model, &iter)) {
        gint pid = -1;
        gtk_tree_model_get(model, &iter, 0, &pid, -1);
        return (int)pid;
    }
    return -1;
}

static void ui_sync_end_task_btn(MonApp *app) {
    bool on_proc_tab = (app->active_nav == NAV_PROCESSES || app->active_nav == NAV_DETAILS);
    if (!on_proc_tab) {
        gtk_widget_hide(app->btn_end_task);
        return;
    }
    gtk_widget_show(app->btn_end_task);
    int pid = get_selected_pid(app);
    app->selected_pid = pid;
    gtk_widget_set_sensitive(app->btn_end_task, pid > 1);
}

static const char *heatmap_bg_cpu(double pct, bool dark) {
    if (pct >= 45.0) return dark ? "#5c251c" : "#ffc9bd";
    if (pct >= 18.0) return dark ? "#4a3316" : "#ffe0b2";
    if (pct >= 5.0)  return dark ? "#332917" : "#fff2cc";
    return NULL;
}

static const char *heatmap_bg_mem(double mb, double tot_gb, bool dark) {
    double pct = (tot_gb > 0.1) ? (mb / (tot_gb * 1024.0) * 100.0) : 0.0;
    if (pct >= 15.0 || mb >= 800.0) return dark ? "#5c251c" : "#ffc9bd";
    if (pct >= 6.0  || mb >= 300.0) return dark ? "#4a3316" : "#ffe0b2";
    if (pct >= 2.0  || mb >= 120.0) return dark ? "#332917" : "#fff2cc";
    return NULL;
}

typedef struct {
    const ProcEntry *p;
    int col;
    bool desc;
} SortItem;

static int cmp_proc_items(const void *a, const void *b) {
    const SortItem *sa = (const SortItem *)a;
    const SortItem *sb = (const SortItem *)b;
    const ProcEntry *pa = sa->p, *pb = sb->p;
    int r = 0;
    switch (sa->col) {
        case 0: r = strcasecmp(pa->name, pb->name); break;
        case 1: r = (pa->pid > pb->pid) - (pa->pid < pb->pid); break;
        case 2: r = strcasecmp(pa->state_str, pb->state_str); break;
        case 3: r = (pa->cpu_pct > pb->cpu_pct) - (pa->cpu_pct < pb->cpu_pct); break;
        case 4: r = (pa->mem_mb > pb->mem_mb) - (pa->mem_mb < pb->mem_mb); break;
        case 5: r = (pa->disk_kbps > pb->disk_kbps) - (pa->disk_kbps < pb->disk_kbps); break;
        case 6: r = strcasecmp(pa->user, pb->user); break;
        case 7: r = (pa->threads > pb->threads) - (pa->threads < pb->threads); break;
        case 8: r = (pa->nice_val > pb->nice_val) - (pa->nice_val < pb->nice_val); break;
        default: r = (pa->cpu_pct > pb->cpu_pct) - (pa->cpu_pct < pb->cpu_pct); break;
    }
    if (r == 0) r = (pa->mem_mb > pb->mem_mb) - (pa->mem_mb < pb->mem_mb);
    if (r == 0) r = (pa->pid > pb->pid) - (pa->pid < pb->pid);
    return sa->desc ? -r : r;
}

/* ==================== RUN NEW TASK & PROCESS ACTIONS ==================== */
static void on_run_new_task(GtkButton *b, gpointer data) {
    (void)b;
    MonApp *app = (MonApp *)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Create New Task", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL, "Run", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 400, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *lbl = gtk_label_new("Type the name of a program or command, and Hikmah OS will open it:");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);

    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(en), "e.g., thunar, markaz, gallery, notes, xterm");
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);

    gtk_box_pack_start(GTK_BOX(vb), lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb,  TRUE,  TRUE,  0);
    gtk_widget_show_all(ca);
    gtk_widget_grab_focus(en);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *cmd = gtk_entry_get_text(GTK_ENTRY(en));
        if (cmd && cmd[0]) {
            gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
            g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
        }
    }
    gtk_widget_destroy(dlg);
}

static void do_end_process(MonApp *app, int pid, int sig) {
    if (pid <= 1) return;
    if (pid == (int)getpid()) { gtk_main_quit(); return; }
    if (!hm_proc_signal(pid, sig)) {
        GtkWidget *er = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
            GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
            "Could not stop PID %d (%s).\nSystem/root processes require elevated privileges.",
            pid, strerror(errno));
        gtk_dialog_run(GTK_DIALOG(er));
        gtk_widget_destroy(er);
    } else {
        hm_sample_procs(app);
        ui_refresh_processes(app);
        ui_refresh_details(app);
    }
}

static void on_end_task_btn(GtkButton *b, gpointer data) {
    (void)b;
    MonApp *app = (MonApp *)data;
    int pid = get_selected_pid(app);
    if (pid > 1) do_end_process(app, pid, SIGTERM);
}

static void show_proc_properties(MonApp *app, int pid) {
    const ProcEntry *pe = find_proc_by_pid(app, pid);
    if (!pe) return;
    char body[1600];
    snprintf(body, sizeof(body),
        "Process Name:  %s\n"
        "PID:  %d   |   Parent PID:  %d\n"
        "User:  %s   |   Status:  %s\n"
        "CPU Usage:  %.1f%%   |   Memory (RSS):  %.2f MB\n"
        "Threads:  %d   |   Priority (Nice):  %d\n"
        "Executable:  %s\n"
        "Command Line:\n%s",
        pe->name, pe->pid, pe->ppid,
        pe->user, pe->state_str,
        pe->cpu_pct, pe->mem_mb,
        pe->threads, pe->nice_val,
        pe->exe_path[0] ? pe->exe_path : "(kernel / unavailable)",
        pe->cmdline);

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Process Properties", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Close", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 480, -1);
    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *lbl = gtk_label_new(body);
    gtk_label_set_selectable(GTK_LABEL(lbl), TRUE);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    gtk_container_set_border_width(GTK_CONTAINER(ca), 16);
    gtk_box_pack_start(GTK_BOX(ca), lbl, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

/* Process Right-Click Callbacks */
static void on_pctx_term(GtkMenuItem *m, gpointer d) { int p = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid")); do_end_process((MonApp *)d, p, SIGTERM); }
static void on_pctx_kill(GtkMenuItem *m, gpointer d) { int p = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid")); do_end_process((MonApp *)d, p, SIGKILL); }
static void on_pctx_susp(GtkMenuItem *m, gpointer d) { int p = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid")); do_end_process((MonApp *)d, p, SIGSTOP); }
static void on_pctx_cont(GtkMenuItem *m, gpointer d) { int p = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid")); do_end_process((MonApp *)d, p, SIGCONT); }
static void on_pctx_nice(GtkMenuItem *m, gpointer d) {
    MonApp *app = (MonApp *)d;
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid"));
    int nv  = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "nice"));
    if (!hm_proc_set_nice(pid, nv)) {
        GtkWidget *er = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
            GTK_MESSAGE_WARNING, GTK_BUTTONS_OK,
            "Priority change failed for PID %d (%s).\nRaising priority below 0 requires root.", pid, strerror(errno));
        gtk_dialog_run(GTK_DIALOG(er));
        gtk_widget_destroy(er);
    } else {
        hm_sample_procs(app);
        ui_refresh_details(app);
    }
}
static void on_pctx_loc(GtkMenuItem *m, gpointer d) {
    MonApp *app = (MonApp *)d;
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid"));
    const ProcEntry *pe = find_proc_by_pid(app, pid);
    if (pe && pe->exe_path[0]) hm_open_file_location(pe->exe_path);
}
static void on_pctx_cppid(GtkMenuItem *m, gpointer d) {
    (void)d;
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid"));
    char b[32]; snprintf(b, sizeof(b), "%d", pid);
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), b, -1);
}
static void on_pctx_cpcmd(GtkMenuItem *m, gpointer d) {
    MonApp *app = (MonApp *)d;
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid"));
    const ProcEntry *pe = find_proc_by_pid(app, pid);
    if (pe) gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), pe->cmdline, -1);
}
static void on_pctx_prop(GtkMenuItem *m, gpointer d) {
    int pid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(m), "pid"));
    show_proc_properties((MonApp *)d, pid);
}

static GtkWidget *add_pmi(GtkWidget *menu, const char *lbl, int pid, GCallback cb, MonApp *app) {
    GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
    g_object_set_data(G_OBJECT(mi), "pid", GINT_TO_POINTER(pid));
    g_signal_connect(mi, "activate", cb, app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static gboolean on_proc_tree_button(GtkWidget *tv, GdkEventButton *ev, gpointer data) {
    MonApp *app = (MonApp *)data;
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
    if (ev->button != 3 || ev->type != GDK_BUTTON_PRESS) return FALSE;

    GtkTreePath *path = NULL;
    if (!gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(tv), (gint)ev->x, (gint)ev->y, &path, NULL, NULL, NULL))
        return FALSE;

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(tv));
    gtk_tree_selection_select_path(sel, path);
    GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(tv));
    GtkTreeIter iter;
    gint pid = -1;
    if (gtk_tree_model_get_iter(model, &iter, path)) gtk_tree_model_get(model, &iter, 0, &pid, -1);
    gtk_tree_path_free(path);
    if (pid <= 1) return FALSE;

    const ProcEntry *pe = find_proc_by_pid(app, pid);
    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);

    add_pmi(m, "End task (Clean)", pid, G_CALLBACK(on_pctx_term), app);
    add_pmi(m, "Force kill (SIGKILL)", pid, G_CALLBACK(on_pctx_kill), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
    if (pe && (pe->state_ch == 'T' || pe->state_ch == 't'))
        add_pmi(m, "Resume process", pid, G_CALLBACK(on_pctx_cont), app);
    else
        add_pmi(m, "Suspend process", pid, G_CALLBACK(on_pctx_susp), app);

    GtkWidget *m_prio = gtk_menu_item_new_with_label("Set Priority");
    GtkWidget *sub = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(sub), FALSE);
    const char *plbls[5] = { "High (-10)", "Above Normal (-5)", "Normal (0)", "Below Normal (+5)", "Low (+10)" };
    const int pvals[5]   = { -10, -5, 0, 5, 10 };
    for (int i = 0; i < 5; i++) {
        GtkWidget *pi = gtk_menu_item_new_with_label(plbls[i]);
        g_object_set_data(G_OBJECT(pi), "pid",  GINT_TO_POINTER(pid));
        g_object_set_data(G_OBJECT(pi), "nice", GINT_TO_POINTER(pvals[i]));
        g_signal_connect(pi, "activate", G_CALLBACK(on_pctx_nice), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(sub), pi);
    }
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(m_prio), sub);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), m_prio);

    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
    if (pe && pe->exe_path[0]) add_pmi(m, "Open file location", pid, G_CALLBACK(on_pctx_loc), app);
    add_pmi(m, "Copy PID",          pid, G_CALLBACK(on_pctx_cppid), app);
    add_pmi(m, "Copy Command Line", pid, G_CALLBACK(on_pctx_cpcmd), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
    add_pmi(m, "Properties...",     pid, G_CALLBACK(on_pctx_prop), app);

    gtk_widget_show_all(m);
    gtk_menu_popup_at_pointer(GTK_MENU(m), (GdkEvent *)ev);
    return TRUE;
}

static void on_tree_sel_changed(GtkTreeSelection *sel, gpointer data) {
    (void)sel;
    ui_sync_end_task_btn((MonApp *)data);
}

/* ==================== TAB 0: PROCESSES REFRESH & BUILD ==================== */
static void ui_refresh_processes(MonApp *app) {
    if (!app->proc_store) return;
    int keep_pid = get_selected_pid(app);
    if (keep_pid <= 0) keep_pid = app->selected_pid;

    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";

    int cnt_all = 0, cnt_apps = 0, cnt_bg = 0, cnt_sys = 0;
    SortItem arr[HM_MAX_PROCS];
    int shown = 0;

    for (int i = 0; i < app->proc_count; i++) {
        const ProcEntry *p = &app->procs[i];
        cnt_all++;
        if (p->is_gui_app) cnt_apps++;
        else if (p->is_system) cnt_sys++;
        else cnt_bg++;

        if (app->proc_filter_cat == 1 && !p->is_gui_app) continue;
        if (app->proc_filter_cat == 2 && (p->is_gui_app || p->is_system)) continue;
        if (app->proc_filter_cat == 3 && !p->is_system) continue;

        if (q && q[0]) {
            char pbuf[24]; snprintf(pbuf, sizeof(pbuf), "%d", p->pid);
            if (!strcasestr(p->name, q) && !strcasestr(p->cmdline, q) &&
                !strcasestr(p->user, q) && !strstr(pbuf, q))
                continue;
        }
        arr[shown].p    = p;
        arr[shown].col  = app->proc_sort_col;
        arr[shown].desc = app->proc_sort_desc;
        shown++;
    }

    char lb[48];
    snprintf(lb, sizeof(lb), "All (%d)", cnt_all);        gtk_button_set_label(GTK_BUTTON(app->proc_cat_btns[0]), lb);
    snprintf(lb, sizeof(lb), "Apps (%d)", cnt_apps);      gtk_button_set_label(GTK_BUTTON(app->proc_cat_btns[1]), lb);
    snprintf(lb, sizeof(lb), "Background (%d)", cnt_bg);  gtk_button_set_label(GTK_BUTTON(app->proc_cat_btns[2]), lb);
    snprintf(lb, sizeof(lb), "System (%d)", cnt_sys);     gtk_button_set_label(GTK_BUTTON(app->proc_cat_btns[3]), lb);

    if (shown > 1) qsort(arr, (size_t)shown, sizeof(SortItem), cmp_proc_items);

    GtkWidget *sc_p = gtk_widget_get_parent(app->proc_tree);
    GtkAdjustment *vadj = GTK_IS_SCROLLED_WINDOW(sc_p) ? gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sc_p)) : NULL;
    double saved_y = vadj ? gtk_adjustment_get_value(vadj) : 0.0;
    gtk_tree_view_set_model(GTK_TREE_VIEW(app->proc_tree), NULL);
    gtk_list_store_clear(app->proc_store);

    GtkTreeIter sel_iter;
    bool found_sel = false;

    for (int i = 0; i < shown; i++) {
        const ProcEntry *p = arr[i].p;
        char cs[24], ms[32], ds[32];
        snprintf(cs, sizeof(cs), "%.1f%%", p->cpu_pct);
        if (p->mem_mb >= 1024.0) snprintf(ms, sizeof(ms), "%.2f GB", p->mem_mb / 1024.0);
        else                     snprintf(ms, sizeof(ms), "%.1f MB", p->mem_mb);
        hm_fmt_speed_kbps(p->disk_kbps, ds, sizeof(ds));

        const char *cbg = heatmap_bg_cpu(p->cpu_pct, app->sys_dark);
        const char *mbg = heatmap_bg_mem(p->mem_mb, app->perf.mem_total_gb, app->sys_dark);

        GtkTreeIter it;
        gtk_list_store_append(app->proc_store, &it);
        gtk_list_store_set(app->proc_store, &it,
            PCOL_PID,      p->pid,
            PCOL_NAME,     p->name,
            PCOL_STATUS,   p->state_str,
            PCOL_CPU_STR,  cs,
            PCOL_MEM_STR,  ms,
            PCOL_DISK_STR, ds,
            PCOL_USER,     p->user,
            PCOL_CPU_BG,   cbg,
            PCOL_MEM_BG,   mbg,
            PCOL_CPU_VAL,  p->cpu_pct,
            PCOL_MEM_VAL,  p->mem_mb,
            PCOL_DISK_VAL, p->disk_kbps,
            -1);
        if (p->pid == keep_pid) { sel_iter = it; found_sel = true; }
    }

    gtk_tree_view_set_model(GTK_TREE_VIEW(app->proc_tree), GTK_TREE_MODEL(app->proc_store));
    if (found_sel) gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(app->proc_tree)), &sel_iter);
    if (vadj) gtk_adjustment_set_value(vadj, saved_y);
    ui_sync_end_task_btn(app);
}

static void on_proc_cat_btn(GtkButton *b, gpointer data) {
    MonApp *app = (MonApp *)data;
    int cat = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "cat-id"));
    app->proc_filter_cat = cat;
    for (int i = 0; i < 4; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(app->proc_cat_btns[i]);
        if (i == cat) gtk_style_context_add_class(sc, "hm-pill-active");
        else          gtk_style_context_remove_class(sc, "hm-pill-active");
    }
    ui_refresh_processes(app);
}

static void on_proc_col_clicked(GtkTreeViewColumn *col, gpointer data) {
    MonApp *app = (MonApp *)data;
    int cid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(col), "sort-id"));
    if (app->proc_sort_col == cid) app->proc_sort_desc = !app->proc_sort_desc;
    else { app->proc_sort_col = cid; app->proc_sort_desc = (cid >= 3 && cid <= 5); }
    ui_refresh_processes(app);
}

static GtkWidget *build_processes_page(MonApp *app) {
    app->proc_sort_col  = 3;
    app->proc_sort_desc = true;

    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *subbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(subbar), "hm-subbar");
    const char *clbls[4] = { "All", "Apps", "Background", "System" };
    for (int i = 0; i < 4; i++) {
        app->proc_cat_btns[i] = gtk_button_new_with_label(clbls[i]);
        gtk_widget_set_can_focus(app->proc_cat_btns[i], FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(app->proc_cat_btns[i]), "hm-pill-btn");
        if (i == 0) gtk_style_context_add_class(gtk_widget_get_style_context(app->proc_cat_btns[i]), "hm-pill-active");
        g_object_set_data(G_OBJECT(app->proc_cat_btns[i]), "cat-id", GINT_TO_POINTER(i));
        g_signal_connect(app->proc_cat_btns[i], "clicked", G_CALLBACK(on_proc_cat_btn), app);
        gtk_box_pack_start(GTK_BOX(subbar), app->proc_cat_btns[i], FALSE, FALSE, 0);
    }

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    app->proc_store = gtk_list_store_new(PCOL_N,
        G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_DOUBLE, G_TYPE_DOUBLE, G_TYPE_DOUBLE);

    app->proc_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(app->proc_store));
    gtk_tree_view_set_headers_clickable(GTK_TREE_VIEW(app->proc_tree), TRUE);
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(app->proc_tree), GTK_TREE_VIEW_GRID_LINES_HORIZONTAL);
    g_signal_connect(app->proc_tree, "button-press-event", G_CALLBACK(on_proc_tree_button), app);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(app->proc_tree)), "changed", G_CALLBACK(on_tree_sel_changed), app);

    struct { const char *title; int col; int bg_col; int sort_id; int min_w; float xalign; bool expand; } cols[7] = {
        { "Name",   PCOL_NAME,     -1,          0, 190, 0.0f, true  },
        { "PID",    PCOL_PID,      -1,          1,  68, 1.0f, false },
        { "Status", PCOL_STATUS,   -1,          2,  90, 0.0f, false },
        { "CPU",    PCOL_CPU_STR,  PCOL_CPU_BG, 3,  84, 1.0f, false },
        { "Memory", PCOL_MEM_STR,  PCOL_MEM_BG, 4,  96, 1.0f, false },
        { "Disk",   PCOL_DISK_STR, -1,          5,  90, 1.0f, false },
        { "User",   PCOL_USER,     -1,          6,  86, 0.0f, false }
    };

    for (int i = 0; i < 7; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "xalign", cols[i].xalign, "xpad", 8, "ypad", 5,
                     "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *c = gtk_tree_view_column_new();
        gtk_tree_view_column_set_title(c, cols[i].title);
        gtk_tree_view_column_pack_start(c, r, TRUE);
        gtk_tree_view_column_add_attribute(c, r, "text", cols[i].col);
        if (cols[i].bg_col >= 0) gtk_tree_view_column_add_attribute(c, r, "cell-background", cols[i].bg_col);
        gtk_tree_view_column_set_min_width(c, cols[i].min_w);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, cols[i].expand);
        gtk_tree_view_column_set_clickable(c, TRUE);
        g_object_set_data(G_OBJECT(c), "sort-id", GINT_TO_POINTER(cols[i].sort_id));
        g_signal_connect(c, "clicked", G_CALLBACK(on_proc_col_clicked), app);
        gtk_tree_view_append_column(GTK_TREE_VIEW(app->proc_tree), c);
    }

    gtk_container_add(GTK_CONTAINER(sc), app->proc_tree);
    gtk_box_pack_start(GTK_BOX(vb), subbar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), sc,     TRUE,  TRUE,  0);
    return vb;
}

/* ==================== TAB 2: STARTUP APPS ==================== */
static void ui_refresh_startup(MonApp *app) {
    if (!app->startup_store) return;
    hm_scan_startup(app);
    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";

    gtk_list_store_clear(app->startup_store);
    for (int i = 0; i < app->startup_count; i++) {
        const StartupItem *it = &app->startups[i];
        if (q && q[0] && !strcasestr(it->name, q) && !strcasestr(it->exec_cmd, q)) continue;
        GtkTreeIter iter;
        gtk_list_store_append(app->startup_store, &iter);
        gtk_list_store_set(app->startup_store, &iter,
            SCOL_IDX,        i,
            SCOL_NAME,       it->name,
            SCOL_STATUS,     it->enabled ? "Enabled" : "Disabled",
            SCOL_SCOPE,      it->is_system ? "System" : "User",
            SCOL_CMD,        it->exec_cmd,
            SCOL_STAT_COLOR, it->enabled ? "#22c55e" : "#94a3b8",
            -1);
    }
}

static int get_selected_startup_idx(MonApp *app) {
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(app->startup_tree));
    GtkTreeModel *m = NULL; GtkTreeIter it;
    if (sel && gtk_tree_selection_get_selected(sel, &m, &it)) {
        gint idx = -1;
        gtk_tree_model_get(m, &it, SCOL_IDX, &idx, -1);
        return (int)idx;
    }
    return -1;
}

static void on_startup_toggle_btn(GtkButton *b, gpointer data) {
    (void)b;
    MonApp *app = (MonApp *)data;
    int idx = get_selected_startup_idx(app);
    if (idx >= 0 && hm_toggle_startup(app, idx)) ui_refresh_startup(app);
}

static void on_startup_row_act(GtkTreeView *tv, GtkTreePath *p, GtkTreeViewColumn *c, gpointer data) {
    (void)tv; (void)p; (void)c;
    on_startup_toggle_btn(NULL, data);
}

static void on_startup_open_loc(GtkButton *b, gpointer data) {
    (void)b;
    MonApp *app = (MonApp *)data;
    int idx = get_selected_startup_idx(app);
    if (idx >= 0 && idx < app->startup_count) hm_open_file_location(app->startups[idx].desktop_path);
}

static void on_startup_add_btn(GtkButton *b, gpointer data) {
    (void)b;
    MonApp *app = (MonApp *)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Add Startup App", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL, "Add", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 390, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *en_n = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(en_n), "App Name (e.g. Hikmah Notes)");
    GtkWidget *en_c = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(en_c), "Command (e.g. /usr/bin/hikmah-notes)");
    gtk_entry_set_activates_default(GTK_ENTRY(en_c), TRUE);

    gtk_box_pack_start(GTK_BOX(vb), gtk_label_new("Name:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en_n, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), gtk_label_new("Command:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en_c, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        if (hm_add_startup_app(app, gtk_entry_get_text(GTK_ENTRY(en_n)), gtk_entry_get_text(GTK_ENTRY(en_c))))
            ui_refresh_startup(app);
    }
    gtk_widget_destroy(dlg);
}

static void on_startup_refresh_btn(GtkButton *b, gpointer data) { (void)b; ui_refresh_startup((MonApp *)data); }

static GtkWidget *build_startup_page(MonApp *app) {
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "hm-subbar");

    GtkWidget *b_tog = gtk_button_new_with_label("Enable / Disable");
    GtkWidget *b_add = gtk_button_new_with_label("+ Add Startup App");
    GtkWidget *b_loc = gtk_button_new_with_label("Open File Location");
    GtkWidget *b_ref = gtk_button_new_with_label("Refresh");
    GtkWidget *btns[4] = { b_tog, b_add, b_loc, b_ref };
    GCallback cbs[4]   = { G_CALLBACK(on_startup_toggle_btn), G_CALLBACK(on_startup_add_btn),
                           G_CALLBACK(on_startup_open_loc),   G_CALLBACK(on_startup_refresh_btn) };
    for (int i = 0; i < 4; i++) {
        gtk_widget_set_can_focus(btns[i], FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(btns[i]), "hm-pill-btn");
        g_signal_connect(btns[i], "clicked", cbs[i], app);
        gtk_box_pack_start(GTK_BOX(bar), btns[i], FALSE, FALSE, 0);
    }

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    app->startup_store = gtk_list_store_new(SCOL_N, G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    app->startup_tree  = gtk_tree_view_new_with_model(GTK_TREE_MODEL(app->startup_store));
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(app->startup_tree), GTK_TREE_VIEW_GRID_LINES_HORIZONTAL);
    g_signal_connect(app->startup_tree, "row-activated", G_CALLBACK(on_startup_row_act), app);

    struct { const char *t; int col; int fg_col; int w; bool exp; } scols[4] = {
        { "App Name", SCOL_NAME,   -1,              210, false },
        { "Status",   SCOL_STATUS, SCOL_STAT_COLOR,  95, false },
        { "Scope",    SCOL_SCOPE,  -1,               80, false },
        { "Command",  SCOL_CMD,    -1,              240, true  }
    };
    for (int i = 0; i < 4; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "xpad", 8, "ypad", 6, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *c = gtk_tree_view_column_new();
        gtk_tree_view_column_set_title(c, scols[i].t);
        gtk_tree_view_column_pack_start(c, r, TRUE);
        gtk_tree_view_column_add_attribute(c, r, "text", scols[i].col);
        if (scols[i].fg_col >= 0) gtk_tree_view_column_add_attribute(c, r, "foreground", scols[i].fg_col);
        gtk_tree_view_column_set_min_width(c, scols[i].w);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, scols[i].exp);
        gtk_tree_view_append_column(GTK_TREE_VIEW(app->startup_tree), c);
    }

    gtk_container_add(GTK_CONTAINER(sc), app->startup_tree);
    gtk_box_pack_start(GTK_BOX(vb), bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), sc,  TRUE,  TRUE,  0);
    return vb;
}

/* ==================== TAB 3: DETAILS (FLAT POWER-USER TABLE) ==================== */
static void ui_refresh_details(MonApp *app) {
    if (!app->detail_store) return;
    int keep_pid = get_selected_pid(app);
    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";

    SortItem arr[HM_MAX_PROCS];
    int shown = 0;
    for (int i = 0; i < app->proc_count; i++) {
        const ProcEntry *p = &app->procs[i];
        if (q && q[0]) {
            char pbuf[24]; snprintf(pbuf, sizeof(pbuf), "%d", p->pid);
            if (!strcasestr(p->name, q) && !strcasestr(p->cmdline, q) && !strcasestr(p->user, q) && !strstr(pbuf, q))
                continue;
        }
        arr[shown].p    = p;
        arr[shown].col  = app->det_sort_col;
        arr[shown].desc = app->det_sort_desc;
        shown++;
    }
    if (shown > 1) qsort(arr, (size_t)shown, sizeof(SortItem), cmp_proc_items);

    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(app->detail_tree));
    gtk_list_store_clear(app->detail_store);
    GtkTreeIter sel_it; bool found = false;

    for (int i = 0; i < shown; i++) {
        const ProcEntry *p = arr[i].p;
        char cs[24], ms[32];
        snprintf(cs, sizeof(cs), "%.1f%%", p->cpu_pct);
        snprintf(ms, sizeof(ms), "%.1f MB", p->mem_mb);
        GtkTreeIter it;
        gtk_list_store_append(app->detail_store, &it);
        gtk_list_store_set(app->detail_store, &it,
            DCOL_PID,     p->pid,
            DCOL_NAME,    p->name,
            DCOL_STATUS,  p->state_str,
            DCOL_USER,    p->user,
            DCOL_CPU_STR, cs,
            DCOL_MEM_STR, ms,
            DCOL_THREADS, p->threads,
            DCOL_NICE,    p->nice_val,
            DCOL_CMD,     p->cmdline,
            -1);
        if (p->pid == keep_pid) { sel_it = it; found = true; }
    }
    if (found) gtk_tree_selection_select_iter(sel, &sel_it);
    ui_sync_end_task_btn(app);
}

static void on_det_col_clicked(GtkTreeViewColumn *col, gpointer data) {
    MonApp *app = (MonApp *)data;
    int cid = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(col), "sort-id"));
    if (app->det_sort_col == cid) app->det_sort_desc = !app->det_sort_desc;
    else { app->det_sort_col = cid; app->det_sort_desc = (cid == 3 || cid == 4 || cid == 7); }
    ui_refresh_details(app);
}

static GtkWidget *build_details_page(MonApp *app) {
    app->det_sort_col  = 1;
    app->det_sort_desc = false;

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    app->detail_store = gtk_list_store_new(DCOL_N,
        G_TYPE_INT, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
        G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT, G_TYPE_INT, G_TYPE_STRING);

    app->detail_tree = gtk_tree_view_new_with_model(GTK_TREE_MODEL(app->detail_store));
    gtk_tree_view_set_headers_clickable(GTK_TREE_VIEW(app->detail_tree), TRUE);
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(app->detail_tree), GTK_TREE_VIEW_GRID_LINES_HORIZONTAL);
    g_signal_connect(app->detail_tree, "button-press-event", G_CALLBACK(on_proc_tree_button), app);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(app->detail_tree)), "changed", G_CALLBACK(on_tree_sel_changed), app);

    struct { const char *t; int col; int sid; int w; float xa; bool exp; } dcols[9] = {
        { "Name",    DCOL_NAME,    0, 145, 0.0f, false },
        { "PID",     DCOL_PID,     1,  64, 1.0f, false },
        { "Status",  DCOL_STATUS,  2,  82, 0.0f, false },
        { "User",    DCOL_USER,    6,  76, 0.0f, false },
        { "CPU",     DCOL_CPU_STR, 3,  68, 1.0f, false },
        { "Memory",  DCOL_MEM_STR, 4,  84, 1.0f, false },
        { "Threads", DCOL_THREADS, 7,  68, 1.0f, false },
        { "Nice",    DCOL_NICE,    8,  54, 1.0f, false },
        { "Command", DCOL_CMD,     0, 220, 0.0f, true  }
    };
    for (int i = 0; i < 9; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "xalign", dcols[i].xa, "xpad", 7, "ypad", 4, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *c = gtk_tree_view_column_new();
        gtk_tree_view_column_set_title(c, dcols[i].t);
        gtk_tree_view_column_pack_start(c, r, TRUE);
        gtk_tree_view_column_add_attribute(c, r, "text", dcols[i].col);
        gtk_tree_view_column_set_min_width(c, dcols[i].w);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, dcols[i].exp);
        gtk_tree_view_column_set_clickable(c, TRUE);
        g_object_set_data(G_OBJECT(c), "sort-id", GINT_TO_POINTER(dcols[i].sid));
        g_signal_connect(c, "clicked", G_CALLBACK(on_det_col_clicked), app);
        gtk_tree_view_append_column(GTK_TREE_VIEW(app->detail_tree), c);
    }

    gtk_container_add(GTK_CONTAINER(sc), app->detail_tree);
    return sc;
}

/* ==================== TAB 4: SYSTEMD SERVICES ==================== */
static void ui_refresh_services(MonApp *app) {
    if (!app->svc_store) return;
    hm_scan_services(app);
    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";

    gtk_list_store_clear(app->svc_store);
    for (int i = 0; i < app->service_count; i++) {
        const ServiceItem *sv = &app->services[i];
        if (q && q[0] && !strcasestr(sv->name, q) && !strcasestr(sv->desc, q) && !strcasestr(sv->active_state, q))
            continue;
        const char *col = (strcmp(sv->active_state, "active") == 0) ? "#22c55e"
                        : (strcmp(sv->active_state, "failed") == 0 ? "#ef4444" : "#94a3b8");
        GtkTreeIter it;
        gtk_list_store_append(app->svc_store, &it);
        gtk_list_store_set(app->svc_store, &it,
            VCOL_NAME,  sv->name,
            VCOL_STATE, sv->active_state,
            VCOL_SUB,   sv->sub_state,
            VCOL_DESC,  sv->desc,
            VCOL_COLOR, col,
            -1);
    }
}

static bool get_selected_service(MonApp *app, char *out, size_t n) {
    out[0] = '\0';
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(app->svc_tree));
    GtkTreeModel *m = NULL; GtkTreeIter it;
    if (sel && gtk_tree_selection_get_selected(sel, &m, &it)) {
        gchar *s = NULL;
        gtk_tree_model_get(m, &it, VCOL_NAME, &s, -1);
        if (s) { snprintf(out, n, "%s", s); g_free(s); return true; }
    }
    return false;
}

static void on_svc_action_btn(GtkButton *b, gpointer data) {
    MonApp *app = (MonApp *)data;
    const char *act = (const char *)g_object_get_data(G_OBJECT(b), "svc-act");
    char unit[160];
    if (act && get_selected_service(app, unit, sizeof(unit))) {
        hm_control_service(unit, act);
    }
}
static void on_svc_refresh_btn(GtkButton *b, gpointer data) { (void)b; ui_refresh_services((MonApp *)data); }

static GtkWidget *build_services_page(MonApp *app) {
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "hm-subbar");

    const char *lbls[3] = { "Start", "Stop", "Restart" };
    const char *acts[3] = { "start", "stop", "restart" };
    for (int i = 0; i < 3; i++) {
        GtkWidget *bt = gtk_button_new_with_label(lbls[i]);
        gtk_widget_set_can_focus(bt, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(bt), (i == 1) ? "hm-danger-btn" : "hm-pill-btn");
        g_object_set_data(G_OBJECT(bt), "svc-act", (gpointer)acts[i]);
        g_signal_connect(bt, "clicked", G_CALLBACK(on_svc_action_btn), app);
        gtk_box_pack_start(GTK_BOX(bar), bt, FALSE, FALSE, 0);
    }
    GtkWidget *bref = gtk_button_new_with_label("Refresh");
    gtk_widget_set_can_focus(bref, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(bref), "hm-pill-btn");
    g_signal_connect(bref, "clicked", G_CALLBACK(on_svc_refresh_btn), app);
    gtk_box_pack_end(GTK_BOX(bar), bref, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    app->svc_store = gtk_list_store_new(VCOL_N, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING);
    app->svc_tree  = gtk_tree_view_new_with_model(GTK_TREE_MODEL(app->svc_store));
    gtk_tree_view_set_grid_lines(GTK_TREE_VIEW(app->svc_tree), GTK_TREE_VIEW_GRID_LINES_HORIZONTAL);

    struct { const char *t; int col; int fg_col; int w; bool exp; } vcols[4] = {
        { "Service",     VCOL_NAME,  -1,         220, false },
        { "Status",      VCOL_STATE, VCOL_COLOR,  86, false },
        { "Sub-State",   VCOL_SUB,   -1,          86, false },
        { "Description", VCOL_DESC,  -1,         260, true  }
    };
    for (int i = 0; i < 4; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "xpad", 8, "ypad", 5, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
        GtkTreeViewColumn *c = gtk_tree_view_column_new();
        gtk_tree_view_column_set_title(c, vcols[i].t);
        gtk_tree_view_column_pack_start(c, r, TRUE);
        gtk_tree_view_column_add_attribute(c, r, "text", vcols[i].col);
        if (vcols[i].fg_col >= 0) gtk_tree_view_column_add_attribute(c, r, "foreground", vcols[i].fg_col);
        gtk_tree_view_column_set_min_width(c, vcols[i].w);
        gtk_tree_view_column_set_resizable(c, TRUE);
        gtk_tree_view_column_set_expand(c, vcols[i].exp);
        gtk_tree_view_append_column(GTK_TREE_VIEW(app->svc_tree), c);
    }

    gtk_container_add(GTK_CONTAINER(sc), app->svc_tree);
    gtk_box_pack_start(GTK_BOX(vb), bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), sc,  TRUE,  TRUE,  0);
    return vb;
}

/* ==================== LIVE TICK, OPTIONS MENU & FOOTER ==================== */
static void ui_update_footer(MonApp *app) {
    char b[96];
    snprintf(b, sizeof(b), "Processes: %d", app->perf.total_procs);
    gtk_label_set_text(GTK_LABEL(app->lbl_foot_procs), b);

    snprintf(b, sizeof(b), "CPU: %.0f%%", app->perf.cpu_pct);
    gtk_label_set_text(GTK_LABEL(app->lbl_foot_cpu), b);

    snprintf(b, sizeof(b), "Memory: %.0f%% (%.1f / %.1f GB)", app->perf.mem_pct, app->perf.mem_used_gb, app->perf.mem_total_gb);
    gtk_label_set_text(GTK_LABEL(app->lbl_foot_mem), b);

    const char *spd = app->paused ? "Paused" : (app->update_ms <= 500 ? "High (0.5s)" : (app->update_ms >= 2000 ? "Low (2s)" : "Normal (1s)"));
    snprintf(b, sizeof(b), "Speed: %s", spd);
    gtk_label_set_text(GTK_LABEL(app->lbl_foot_speed), b);
}

static gboolean on_live_tick(gpointer data) {
    MonApp *app = (MonApp *)data;

    bool need_th = (g_hm_reload_sys != 0);
    g_hm_reload_sys = 0;
    struct stat st;
    if (!need_th && stat(app->sys_conf, &st) == 0 && st.st_mtime != app->sys_mtime) need_th = true;
    if (need_th) {
        hm_read_sys_theme(app);
        ui_apply_css(app);
    }

    if (app->paused) return G_SOURCE_CONTINUE;

    hm_sample_perf(app);
    app->tick_counter++;
    if (app->active_nav == NAV_PROCESSES || app->active_nav == NAV_DETAILS || (app->tick_counter % 3 == 1)) {
        hm_sample_procs(app);
    }

    if (app->active_nav == NAV_PROCESSES)    ui_refresh_processes(app);
    else if (app->active_nav == NAV_PERF)    hm_perf_refresh_ui(app);
    else if (app->active_nav == NAV_DETAILS) ui_refresh_details(app);

    ui_update_footer(app);
    return G_SOURCE_CONTINUE;
}

static void ui_restart_timer(MonApp *app) {
    if (app->tick_tid > 0) g_source_remove(app->tick_tid);
    app->tick_tid = g_timeout_add((guint)app->update_ms, on_live_tick, app);
    ui_update_footer(app);
}

static void on_opt_speed(GtkMenuItem *mi, gpointer data) {
    MonApp *app = (MonApp *)data;
    int ms = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "ms"));
    if (ms == 0) { app->paused = !app->paused; ui_update_footer(app); }
    else { app->paused = false; app->update_ms = ms; ui_restart_timer(app); }
}

static void on_opt_top(GtkCheckMenuItem *mi, gpointer data) {
    MonApp *app = (MonApp *)data;
    app->always_on_top = gtk_check_menu_item_get_active(mi);
    gtk_window_set_keep_above(GTK_WINDOW(app->win), app->always_on_top);
}

static void on_opt_refresh(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    MonApp *app = (MonApp *)data;
    bool was_p = app->paused;
    app->paused = false;
    on_live_tick(app);
    if (app->active_nav == NAV_STARTUP)  ui_refresh_startup(app);
    if (app->active_nav == NAV_SERVICES) ui_refresh_services(app);
    app->paused = was_p;
    ui_update_footer(app);
}

static void on_opt_about(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    MonApp *app = (MonApp *)data;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Hikmah Task Manager v" HM_VER "\n\nWindows 11 style System & Process Monitor for Hikmah OS 2.0 (Zahida)\nCobra Golem Tech  |  linux@cobragolem.in");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void on_more_btn_clicked(GtkButton *b, gpointer data) {
    MonApp *app = (MonApp *)data;
    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);

    GtkWidget *mtop = gtk_check_menu_item_new_with_label("Always on top");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(mtop), app->always_on_top);
    g_signal_connect(mtop, "toggled", G_CALLBACK(on_opt_top), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), mtop);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());

    const char *sl[4] = { "Speed: High (0.5s)", "Speed: Normal (1s)", "Speed: Low (2s)", "Pause / Resume Updates" };
    const int sms[4]  = { 500, 1000, 2000, 0 };
    for (int i = 0; i < 4; i++) {
        GtkWidget *mi = gtk_menu_item_new_with_label(sl[i]);
        g_object_set_data(G_OBJECT(mi), "ms", GINT_TO_POINTER(sms[i]));
        g_signal_connect(mi, "activate", G_CALLBACK(on_opt_speed), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mi);
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
    GtkWidget *mref = gtk_menu_item_new_with_label("Refresh Now (F5)");
    g_signal_connect(mref, "activate", G_CALLBACK(on_opt_refresh), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), mref);

    GtkWidget *mab = gtk_menu_item_new_with_label("About Task Manager");
    g_signal_connect(mab, "activate", G_CALLBACK(on_opt_about), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), mab);

    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), GTK_WIDGET(b), GDK_GRAVITY_SOUTH_EAST, GDK_GRAVITY_NORTH_EAST, NULL);
}

/* ==================== NAVIGATION, SEARCH & RESPONSIVE DRAWER ==================== */
static void ui_set_drawer_open(MonApp *app, bool open) {
    if (app->is_wide) {
        gtk_widget_hide(app->drawer_scrim);
        gtk_widget_hide(app->btn_drawer_close);
        gtk_widget_show(app->sidebar_revealer);
        gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), TRUE);
        return;
    }
    if (open) {
        gtk_widget_show(app->drawer_scrim);
        gtk_widget_show(app->btn_drawer_close);
        gtk_widget_show(app->sidebar_revealer);
        gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), TRUE);
    } else {
        gtk_widget_hide(app->drawer_scrim);
        gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), FALSE);
    }
}

static void ui_switch_tab(MonApp *app, MonTab tab) {
    app->active_nav = tab;
    const char *pg[5]  = { "procs", "perf", "startup", "details", "services" };
    const char *ttl[5] = { "Processes", "Performance", "Startup Apps", "Details", "Services" };
    const char *sub[5] = {
        "Active apps & background tasks",
        "Real-time CPU, Memory, Disk & Network telemetry",
        "Applications launched automatically at login",
        "All running PIDs, threads & priorities",
        "Systemd background services"
    };
    gtk_stack_set_visible_child_name(GTK_STACK(app->page_stack), pg[tab]);
    gtk_label_set_text(GTK_LABEL(app->lbl_header), ttl[tab]);
    gtk_label_set_text(GTK_LABEL(app->lbl_subhdr), sub[tab]);

    for (int i = 0; i < 5; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(app->nav_btns[i]);
        if (i == (int)tab) gtk_style_context_add_class(sc, "hm-nav-active");
        else               gtk_style_context_remove_class(sc, "hm-nav-active");
    }

    if (tab == NAV_PERF || app->is_narrow_hdr) gtk_widget_hide(app->search_entry);
    else                                       gtk_widget_show(app->search_entry);

    if (tab == NAV_PROCESSES)    ui_refresh_processes(app);
    else if (tab == NAV_PERF)    hm_perf_refresh_ui(app);
    else if (tab == NAV_STARTUP) ui_refresh_startup(app);
    else if (tab == NAV_DETAILS) ui_refresh_details(app);
    else if (tab == NAV_SERVICES) ui_refresh_services(app);

    ui_sync_end_task_btn(app);
    if (!app->is_wide) ui_set_drawer_open(app, false);
}

static void on_nav_btn_clicked(GtkButton *b, gpointer data) {
    MonTab t = (MonTab)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "nav-tab"));
    ui_switch_tab((MonApp *)data, t);
}

static void on_menu_btn(GtkButton *b, gpointer d) {
    (void)b;
    MonApp *app = (MonApp *)d;
    bool cur = gtk_revealer_get_reveal_child(GTK_REVEALER(app->sidebar_revealer));
    ui_set_drawer_open(app, !cur);
}
static void on_drawer_close(GtkButton *b, gpointer d) { (void)b; ui_set_drawer_open((MonApp *)d, false); }
static gboolean on_scrim_press(GtkWidget *w, GdkEventButton *ev, gpointer d) { (void)w; (void)ev; ui_set_drawer_open((MonApp *)d, false); return TRUE; }
static void on_revealer_done(GObject *obj, GParamSpec *ps, gpointer data) {
    (void)ps;
    MonApp *app = (MonApp *)data;
    if (!app->is_wide && !gtk_revealer_get_reveal_child(GTK_REVEALER(obj)) &&
        !gtk_revealer_get_child_revealed(GTK_REVEALER(obj))) {
        gtk_widget_hide(app->sidebar_revealer);
    }
}

static void update_responsive(MonApp *app, int w) {
    if (w <= 0) return;
    bool wide = (w >= 920);
    int cw = wide ? (w - SIDEBAR_W) : w;
    bool narrow_h = (cw < 580);

    bool ch_w = (wide != app->is_wide);
    bool ch_h = (narrow_h != app->is_narrow_hdr);
    app->is_wide = wide;
    app->is_narrow_hdr = narrow_h;

    if (ch_w) {
        if (wide) {
            gtk_widget_hide(app->btn_menu);
            gtk_widget_show(app->left_spacer);
            ui_set_drawer_open(app, true);
        } else {
            gtk_widget_show(app->btn_menu);
            gtk_widget_hide(app->left_spacer);
            ui_set_drawer_open(app, false);
            gtk_widget_hide(app->sidebar_revealer);
        }
    }
    if (ch_h || ch_w) {
        if (narrow_h || app->active_nav == NAV_PERF) gtk_widget_hide(app->search_entry);
        else                                         gtk_widget_show(app->search_entry);
    }
    hm_perf_update_layout(app, cw);
}

static gboolean on_deferred_resp(gpointer data) {
    MonApp *app = (MonApp *)data;
    app->resp_tid = 0;
    if (!app->win) return G_SOURCE_REMOVE;
    int ww = 0, wh = 0;
    gtk_window_get_size(GTK_WINDOW(app->win), &ww, &wh);
    if (ww > 0) update_responsive(app, ww);
    return G_SOURCE_REMOVE;
}

static gboolean on_win_configure(GtkWidget *w, GdkEventConfigure *ev, gpointer d) {
    (void)w; (void)ev;
    MonApp *app = (MonApp *)d;
    if (app->resp_tid > 0) g_source_remove(app->resp_tid);
    app->resp_tid = g_timeout_add(35, on_deferred_resp, app);
    return FALSE;
}

static gboolean on_win_state(GtkWidget *w, GdkEventWindowState *ev, gpointer d) {
    (void)w; (void)ev;
    MonApp *app = (MonApp *)d;
    if (app->resp_tid > 0) g_source_remove(app->resp_tid);
    app->resp_tid = g_timeout_add(50, on_deferred_resp, app);
    return FALSE;
}

static void on_search_changed(GtkSearchEntry *se, gpointer data) {
    (void)se;
    MonApp *app = (MonApp *)data;
    if (app->active_nav == NAV_PROCESSES)     ui_refresh_processes(app);
    else if (app->active_nav == NAV_STARTUP)  ui_refresh_startup(app);
    else if (app->active_nav == NAV_DETAILS)  ui_refresh_details(app);
    else if (app->active_nav == NAV_SERVICES) ui_refresh_services(app);
}

static gboolean on_search_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    if (ev->keyval == GDK_KEY_Escape) {
        MonApp *app = (MonApp *)data;
        gtk_entry_set_text(GTK_ENTRY(app->search_entry), "");
        gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_clear_init_focus(gpointer data) {
    MonApp *app = (MonApp *)data;
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
    return G_SOURCE_REMOVE;
}

static gboolean on_win_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    MonApp *app = (MonApp *)data;
    if (ev->keyval == GDK_KEY_F5) { on_opt_refresh(NULL, app); return TRUE; }
    if ((ev->state & GDK_CONTROL_MASK) && (ev->keyval == GDK_KEY_f || ev->keyval == GDK_KEY_F)) {
        if (app->active_nav != NAV_PERF) {
            gtk_widget_show(app->search_entry);
            gtk_widget_grab_focus(app->search_entry);
            return TRUE;
        }
    }
    if (ev->keyval == GDK_KEY_Delete && (app->active_nav == NAV_PROCESSES || app->active_nav == NAV_DETAILS)) {
        GtkWidget *foc = gtk_window_get_focus(GTK_WINDOW(app->win));
        if (!foc || !GTK_IS_ENTRY(foc)) {
            on_end_task_btn(NULL, app);
            return TRUE;
        }
    }
    return FALSE;
}

static GtkWidget *make_nav_btn(MonApp *app, MonTab tab, const char *icon_name, const char *label) {
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "hm-nav-btn");
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *ic = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(ic), 17);
    GtkWidget *lb = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lb), 0.0f);
    gtk_box_pack_start(GTK_BOX(hb), ic, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hb), lb, TRUE,  TRUE,  0);
    gtk_container_add(GTK_CONTAINER(b), hb);
    g_object_set_data(G_OBJECT(b), "nav-tab", GINT_TO_POINTER(tab));
    g_signal_connect(b, "clicked", G_CALLBACK(on_nav_btn_clicked), app);
    app->nav_btns[tab] = b;
    return b;
}

/* ==================== MAIN ==================== */
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    static MonApp app;
    memset(&app, 0, sizeof(app));
    app.update_ms = 1000;
    app.selected_pid = -1;

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir, sizeof(app.home_dir), "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.sys_conf, sizeof(app.sys_conf), "%s/.config/hikmah/taskbar.conf", app.home_dir);

    hm_read_sys_theme(&app);
    hm_init_hw_info(&app);
    hm_sample_perf(&app);
    hm_sample_procs(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(app.win, "hm-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Task Manager");
    int mon_w = 1366, mon_h = 768;
    GdkDisplay *gdpy = gdk_display_get_default();
    GdkMonitor *mon  = gdpy ? gdk_display_get_primary_monitor(gdpy) : NULL;
    if (!mon && gdpy) mon = gdk_display_get_monitor(gdpy, 0);
    if (mon) {
        GdkRectangle mg;
        gdk_monitor_get_geometry(mon, &mg);
        if (mg.width > 320 && mg.height > 320) { mon_w = mg.width; mon_h = mg.height; }
    }
    int min_w = (mon_w - 40 < 720) ? (mon_w - 40) : 720;
    int min_h = (mon_h - 76 < 690) ? (mon_h - 76) : 690;
    if (min_w < 480) min_w = 480;
    if (min_h < 460) min_h = 460;
    app.min_win_w = min_w;
    app.min_win_h = min_h;

    int def_w = (mon_w - 80 < 1040) ? (mon_w - 80) : 1040;
    int def_h = (mon_h - 90 < 710)  ? (mon_h - 90) : 710;
    if (def_w < min_w) def_w = min_w;
    if (def_h < min_h) def_h = min_h;

    gtk_window_set_resizable(GTK_WINDOW(app.win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(app.win), def_w, def_h);
    gtk_widget_set_size_request(app.win, min_w, min_h);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-monitor");
    g_signal_connect(app.win, "destroy",            G_CALLBACK(gtk_main_quit),    NULL);
    g_signal_connect(app.win, "configure-event",    G_CALLBACK(on_win_configure), &app);
    g_signal_connect(app.win, "window-state-event", G_CALLBACK(on_win_state),     &app);
    g_signal_connect(app.win, "key-press-event",    G_CALLBACK(on_win_key),       &app);

    app.overlay   = gtk_overlay_new();
    app.main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    app.left_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(app.left_spacer, SIDEBAR_W, -1);
    gtk_widget_set_no_show_all(app.left_spacer, TRUE);

    app.right_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_size_request(hdr, -1, 58);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "hm-hdr-bar");

    app.btn_menu = gtk_button_new_from_icon_name("open-menu-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(app.btn_menu), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_menu, FALSE);
    gtk_widget_set_valign(app.btn_menu, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_menu), "hm-icon-btn");
    g_signal_connect(app.btn_menu, "clicked", G_CALLBACK(on_menu_btn), &app);

    GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    app.lbl_header = gtk_label_new("Processes");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_header), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_header), "hm-title");
    app.lbl_subhdr = gtk_label_new("Active apps & background tasks");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_subhdr), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(app.lbl_subhdr), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_subhdr), "hm-sub");
    gtk_box_pack_start(GTK_BOX(tcol), app.lbl_header, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tcol), app.lbl_subhdr, FALSE, FALSE, 0);

    app.search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search name, PID...");
    gtk_entry_set_width_chars(GTK_ENTRY(app.search_entry), 11);
    gtk_widget_set_valign(app.search_entry, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.search_entry), "hm-search");
    g_signal_connect(app.search_entry, "search-changed",  G_CALLBACK(on_search_changed), &app);
    g_signal_connect(app.search_entry, "key-press-event", G_CALLBACK(on_search_key),     &app);

    app.btn_run_task = gtk_button_new_with_label("+ Run task");
    gtk_widget_set_can_focus(app.btn_run_task, FALSE);
    gtk_widget_set_valign(app.btn_run_task, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_run_task), "hm-pill-btn");
    g_signal_connect(app.btn_run_task, "clicked", G_CALLBACK(on_run_new_task), &app);

    app.btn_end_task = gtk_button_new_with_label("End task");
    gtk_widget_set_can_focus(app.btn_end_task, FALSE);
    gtk_widget_set_valign(app.btn_end_task, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(app.btn_end_task, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_end_task), "hm-danger-btn");
    g_signal_connect(app.btn_end_task, "clicked", G_CALLBACK(on_end_task_btn), &app);

    app.btn_more = gtk_button_new_with_label("⋮");
    gtk_button_set_relief(GTK_BUTTON(app.btn_more), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_more, FALSE);
    gtk_widget_set_valign(app.btn_more, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_more), "hm-icon-btn");
    g_signal_connect(app.btn_more, "clicked", G_CALLBACK(on_more_btn_clicked), &app);

    gtk_box_pack_start(GTK_BOX(hdr), app.btn_menu, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), tcol,         TRUE,  TRUE,  4);
    gtk_box_pack_end(GTK_BOX(hdr), app.btn_more,     FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), app.btn_end_task, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), app.btn_run_task, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), app.search_entry, FALSE, FALSE, 2);

    GtkWidget *hdr_sc = hdr;

    app.page_stack = gtk_stack_new();
    gtk_stack_set_homogeneous(GTK_STACK(app.page_stack), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(app.page_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(app.page_stack), 110);

    gtk_stack_add_named(GTK_STACK(app.page_stack), build_processes_page(&app), "procs");
    gtk_stack_add_named(GTK_STACK(app.page_stack), hm_perf_build_ui(&app),     "perf");
    gtk_stack_add_named(GTK_STACK(app.page_stack), build_startup_page(&app),   "startup");
    gtk_stack_add_named(GTK_STACK(app.page_stack), build_details_page(&app),   "details");
    gtk_stack_add_named(GTK_STACK(app.page_stack), build_services_page(&app),  "services");

    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_style_context_add_class(gtk_widget_get_style_context(footer), "hm-footer");
    app.lbl_foot_procs = gtk_label_new("Processes: 0");
    app.lbl_foot_cpu   = gtk_label_new("CPU: 0%");
    app.lbl_foot_mem   = gtk_label_new("Memory: 0%");
    app.lbl_foot_speed = gtk_label_new("Speed: Normal (1s)");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_foot_procs), "hm-sub");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_foot_cpu),   "hm-sub");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_foot_mem),   "hm-sub");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_foot_speed), "hm-sub");
    gtk_box_pack_start(GTK_BOX(footer), app.lbl_foot_procs, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(footer), app.lbl_foot_cpu,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(footer), app.lbl_foot_mem,   FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(footer),   app.lbl_foot_speed, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(app.right_vbox), hdr_sc,         FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.right_vbox), app.page_stack, TRUE,  TRUE,  0);
    gtk_box_pack_end(GTK_BOX(app.right_vbox),   footer,         FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.left_spacer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.right_vbox,  TRUE,  TRUE,  0);
    gtk_container_add(GTK_CONTAINER(app.overlay), app.main_hbox);

    app.drawer_scrim = gtk_event_box_new();
    gtk_widget_add_events(app.drawer_scrim, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_no_show_all(app.drawer_scrim, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.drawer_scrim), "hm-scrim");
    g_signal_connect(app.drawer_scrim, "button-press-event", G_CALLBACK(on_scrim_press), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.drawer_scrim);

    app.sidebar_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(app.sidebar_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(app.sidebar_revealer), 190);
    gtk_revealer_set_reveal_child(GTK_REVEALER(app.sidebar_revealer), FALSE);
    gtk_widget_set_halign(app.sidebar_revealer, GTK_ALIGN_START);
    gtk_widget_set_valign(app.sidebar_revealer, GTK_ALIGN_FILL);
    gtk_widget_set_no_show_all(app.sidebar_revealer, TRUE);
    g_signal_connect(app.sidebar_revealer, "notify::child-revealed", G_CALLBACK(on_revealer_done), &app);

    app.sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(app.sidebar_box, SIDEBAR_W, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.sidebar_box), "hm-sidebar");

    GtkWidget *sb_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *sb_ttl = gtk_label_new("Task Manager");
    gtk_label_set_xalign(GTK_LABEL(sb_ttl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sb_ttl), "hm-title");
    app.btn_drawer_close = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(app.btn_drawer_close), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_drawer_close, FALSE);
    gtk_widget_set_no_show_all(app.btn_drawer_close, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_drawer_close), "hm-icon-btn");
    g_signal_connect(app.btn_drawer_close, "clicked", G_CALLBACK(on_drawer_close), &app);
    gtk_box_pack_start(GTK_BOX(sb_top), sb_ttl, TRUE, TRUE, 4);
    gtk_box_pack_end(GTK_BOX(sb_top), app.btn_drawer_close, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(app.sidebar_box), sb_top, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_PROCESSES, "view-grid-symbolic",                "Processes"),    FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_PERF,      "utilities-system-monitor-symbolic", "Performance"),  FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_STARTUP,   "media-playback-start-symbolic",     "Startup Apps"), FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_DETAILS,   "view-list-symbolic",                "Details"),      FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_SERVICES,  "emblem-system-symbolic",            "Services"),     FALSE, FALSE, 1);

    gtk_widget_show_all(app.sidebar_box);
    gtk_container_add(GTK_CONTAINER(app.sidebar_revealer), app.sidebar_box);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.sidebar_revealer);

    gtk_container_add(GTK_CONTAINER(app.win), app.overlay);

    ui_apply_css(&app);
    gtk_widget_show_all(app.win);
    while (gtk_events_pending()) gtk_main_iteration_do(FALSE);

    update_responsive(&app, def_w);
    if (argc > 1 && strcasecmp(argv[1], "perf") == 0) ui_switch_tab(&app, NAV_PERF);
    else                                              ui_switch_tab(&app, NAV_PROCESSES);

    ui_update_footer(&app);
    ui_restart_timer(&app);
    gtk_window_set_focus(GTK_WINDOW(app.win), NULL);
    g_idle_add(on_clear_init_focus, &app);

    gtk_main();
    return 0;
}
