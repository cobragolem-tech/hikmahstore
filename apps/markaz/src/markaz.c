/*
 * Markaz — Official Native GTK3/VTE Terminal Emulator for Hikmah OS 2.0 (Zahida)
 * Clean, lightweight, zero-bloat X11 terminal with tabs, dark theme, zoom,
 * clipboard shortcuts, context menu, and working-directory support.
 */

#include <gtk/gtk.h>
#include <gdk/gdkkeysyms.h>
#include <vte/vte.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MARKAZ_APP_NAME    "Markaz"
#define MARKAZ_ICON_PATH   "/usr/share/hikmah/icons/markaz.png"
#define MARKAZ_DEFAULT_W   820
#define MARKAZ_DEFAULT_H   500

typedef struct {
    GtkWidget *window;
    GtkWidget *notebook;
    char *custom_title;
} MarkazApp;

static const char *MARKAZ_PALETTE_HEX[16] = {
    "#21262d", /* Black */
    "#ff7b72", /* Red */
    "#3fb950", /* Green */
    "#d29922", /* Yellow */
    "#58a6ff", /* Blue */
    "#bc8cff", /* Magenta */
    "#39c5cf", /* Cyan */
    "#b1bac4", /* White */
    "#6e7681", /* Bright Black */
    "#ffa198", /* Bright Red */
    "#56d364", /* Bright Green */
    "#e3b341", /* Bright Yellow */
    "#79c0ff", /* Bright Blue */
    "#d2a8ff", /* Bright Magenta */
    "#56d4dd", /* Bright Cyan */
    "#f0f6fc"  /* Bright White */
};

static const char *MARKAZ_CSS =
    "window { background-color: #0d1117; color: #e6edf3; }\n"
    "notebook header { background-color: #161b22; border-bottom: 1px solid #30363d; }\n"
    "notebook tab { background-color: #161b22; color: #8b949e; padding: 4px 12px; border: none; }\n"
    "notebook tab:checked { background-color: #0d1117; color: #e6edf3; border-bottom: 2px solid #58a6ff; }\n"
    "menu { background-color: #161b22; color: #e6edf3; border: 1px solid #30363d; }\n"
    "menuitem { padding: 5px 14px; }\n"
    "menuitem:hover { background-color: #1f6feb; color: #ffffff; }\n";

static void add_terminal_tab(MarkazApp *app, const char *workdir, char **cmd_argv);

static VteTerminal *get_active_terminal(MarkazApp *app) {
    gint page = gtk_notebook_get_current_page(GTK_NOTEBOOK(app->notebook));
    if (page < 0) return NULL;
    GtkWidget *scrolled = gtk_notebook_get_nth_page(GTK_NOTEBOOK(app->notebook), page);
    if (!scrolled) return NULL;
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(scrolled));
    return child ? VTE_TERMINAL(child) : NULL;
}

static char *get_terminal_cwd(VteTerminal *term) {
    if (!term) return NULL;
    const char *uri = vte_terminal_get_current_directory_uri(term);
    if (!uri || !uri[0]) return NULL;
    return g_filename_from_uri(uri, NULL, NULL);
}

static void update_tab_visibility(MarkazApp *app) {
    gint count = gtk_notebook_get_n_pages(GTK_NOTEBOOK(app->notebook));
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(app->notebook), count > 1);
}

static void update_window_title(MarkazApp *app) {
    if (app->custom_title && app->custom_title[0]) {
        gtk_window_set_title(GTK_WINDOW(app->window), app->custom_title);
        return;
    }
    VteTerminal *term = get_active_terminal(app);
    const char *vtitle = term ? vte_terminal_get_window_title(term) : NULL;
    if (vtitle && vtitle[0]) {
        gchar *full = g_strdup_printf("%s — %s", MARKAZ_APP_NAME, vtitle);
        gtk_window_set_title(GTK_WINDOW(app->window), full);
        g_free(full);
    } else {
        gtk_window_set_title(GTK_WINDOW(app->window), MARKAZ_APP_NAME);
    }
}

static void zoom_terminal(VteTerminal *term, double delta, gboolean reset) {
    if (!term) return;
    double scale = reset ? 1.0 : (vte_terminal_get_font_scale(term) + delta);
    if (scale < 0.5) scale = 0.5;
    if (scale > 2.5) scale = 2.5;
    vte_terminal_set_font_scale(term, scale);
}

static void close_tab_widget(MarkazApp *app, GtkWidget *scrolled) {
    gint page = gtk_notebook_page_num(GTK_NOTEBOOK(app->notebook), scrolled);
    if (page >= 0) {
        gtk_notebook_remove_page(GTK_NOTEBOOK(app->notebook), page);
    }
    if (gtk_notebook_get_n_pages(GTK_NOTEBOOK(app->notebook)) <= 0) {
        gtk_main_quit();
    } else {
        update_tab_visibility(app);
        update_window_title(app);
        VteTerminal *active = get_active_terminal(app);
        if (active) gtk_widget_grab_focus(GTK_WIDGET(active));
    }
}

static void on_child_exited(VteTerminal *term, int status, gpointer user_data) {
    (void)status;
    MarkazApp *app = (MarkazApp *)user_data;
    GtkWidget *scrolled = g_object_get_data(G_OBJECT(term), "markaz-scrolled");
    if (scrolled) {
        close_tab_widget(app, scrolled);
    } else {
        gtk_main_quit();
    }
}

static void on_title_changed(VteTerminal *term, gpointer user_data) {
    MarkazApp *app = (MarkazApp *)user_data;
    GtkWidget *scrolled = g_object_get_data(G_OBJECT(term), "markaz-scrolled");
    const char *vtitle = vte_terminal_get_window_title(term);
    if (scrolled) {
        gtk_notebook_set_tab_label_text(
            GTK_NOTEBOOK(app->notebook),
            scrolled,
            (vtitle && vtitle[0]) ? vtitle : MARKAZ_APP_NAME
        );
    }
    if (term == get_active_terminal(app)) {
        update_window_title(app);
    }
}

static void on_switch_page(GtkNotebook *nb, GtkWidget *page, guint page_num, gpointer user_data) {
    (void)nb; (void)page_num;
    MarkazApp *app = (MarkazApp *)user_data;
    if (page) {
        GtkWidget *child = gtk_bin_get_child(GTK_BIN(page));
        if (child) gtk_widget_grab_focus(child);
    }
    update_window_title(app);
}

/* ---- Context Menu Callbacks ---- */
static void ctx_copy(GtkWidget *item, gpointer data) {
    (void)item;
    VteTerminal *t = get_active_terminal((MarkazApp *)data);
    if (t) vte_terminal_copy_clipboard_format(t, VTE_FORMAT_TEXT);
}

static void ctx_paste(GtkWidget *item, gpointer data) {
    (void)item;
    VteTerminal *t = get_active_terminal((MarkazApp *)data);
    if (t) vte_terminal_paste_clipboard(t);
}

static void ctx_select_all(GtkWidget *item, gpointer data) {
    (void)item;
    VteTerminal *t = get_active_terminal((MarkazApp *)data);
    if (t) vte_terminal_select_all(t);
}

static void ctx_new_tab(GtkWidget *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    char *cwd = get_terminal_cwd(get_active_terminal(app));
    add_terminal_tab(app, cwd, NULL);
    g_free(cwd);
}

static void ctx_close_tab(GtkWidget *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    gint page = gtk_notebook_get_current_page(GTK_NOTEBOOK(app->notebook));
    if (page >= 0) {
        GtkWidget *scrolled = gtk_notebook_get_nth_page(GTK_NOTEBOOK(app->notebook), page);
        if (scrolled) close_tab_widget(app, scrolled);
    }
}

static void ctx_zoom_in(GtkWidget *item, gpointer data) {
    (void)item;
    zoom_terminal(get_active_terminal((MarkazApp *)data), 0.1, FALSE);
}

static void ctx_zoom_out(GtkWidget *item, gpointer data) {
    (void)item;
    zoom_terminal(get_active_terminal((MarkazApp *)data), -0.1, FALSE);
}

static void ctx_zoom_reset(GtkWidget *item, gpointer data) {
    (void)item;
    zoom_terminal(get_active_terminal((MarkazApp *)data), 0.0, TRUE);
}

static void ctx_clear(GtkWidget *item, gpointer data) {
    (void)item;
    VteTerminal *t = get_active_terminal((MarkazApp *)data);
    if (t) vte_terminal_reset(t, FALSE, TRUE);
}

static GtkCssProvider *g_mkz_menu_css = NULL;

static void markaz_sync_menu_theme(void) {
    gboolean dk = TRUE;
    char accent[16] = "#0078d7";
    const char *hd = g_get_home_dir();
    if (hd && hd[0]) {
        char cfg[512];
        snprintf(cfg, sizeof(cfg), "%s/.config/hikmah/taskbar.conf", hd);
        FILE *f = fopen(cfg, "r");
        if (f) {
            char ln[256];
            while (fgets(ln, sizeof(ln), f)) {
                ln[strcspn(ln, "\r\n")] = '\0';
                if (strncmp(ln, "THEME=", 6) == 0) {
                    dk = (strcmp(ln + 6, "light") != 0 && strcmp(ln + 6, "Light") != 0 && strcmp(ln + 6, "LIGHT") != 0);
                } else if (strncmp(ln, "ACCENT_COLOR=", 13) == 0 && ln[13] == '#' && strlen(ln + 13) >= 4) {
                    snprintf(accent, sizeof(accent), "%.15s", ln + 13);
                }
            }
            fclose(f);
        }
    }

    const char *bg   = dk ? "#23262f" : "#ffffff";
    const char *fg   = dk ? "#f3f4f6" : "#15171c";
    const char *sub  = dk ? "#989eab" : "#626875";
    const char *bdr  = dk ? "#2e3340" : "#d6dbe5";

    gchar *css = g_strdup_printf(
        "menu.mkz-ctx-menu { background-color: %s; color: %s; border: 1px solid %s; border-radius: 8px; padding: 6px 0; min-width: 224px; }\n"
        "menu.mkz-ctx-menu > menuitem { padding: 7px 14px; color: %s; font-size: 12.5px; }\n"
        "menu.mkz-ctx-menu > menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "menu.mkz-ctx-menu > menuitem label.mkz-accel { color: %s; font-size: 11.5px; }\n"
        "menu.mkz-ctx-menu > menuitem:hover label.mkz-accel { color: rgba(255,255,255,0.88); }\n"
        "menu.mkz-ctx-menu > separator { background-color: %s; min-height: 1px; margin: 4px 10px; }\n",
        bg, fg, bdr, fg, accent, sub, bdr
    );

    if (!g_mkz_menu_css) {
        g_mkz_menu_css = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(g_mkz_menu_css), GTK_STYLE_PROVIDER_PRIORITY_USER + 15
            );
        }
    }
    gtk_css_provider_load_from_data(g_mkz_menu_css, css, -1, NULL);
    g_free(css);
}


/* ==================== MARKAZ ENHANCED ACTIONS & CONTINUOUS DRAG-SCROLL ==================== */
static void mkz_get_term_cwd(VteTerminal *term, char *out, size_t n) {
    out[0] = '\0';
    if (!term) { snprintf(out, n, "%s", g_get_home_dir()); return; }
    const char *uri = vte_terminal_get_current_directory_uri(term);
    if (uri && uri[0]) {
        gchar *path = g_filename_from_uri(uri, NULL, NULL);
        if (path && path[0]) {
            snprintf(out, n, "%s", path);
            g_free(path);
            return;
        }
        if (path) g_free(path);
    }
    GPid pid = (GPid)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(term), "mkz-child-pid"));
    if (pid > 0) {
        char proc_cwd[64];
        snprintf(proc_cwd, sizeof(proc_cwd), "/proc/%d/cwd", (int)pid);
        ssize_t len = readlink(proc_cwd, out, n - 1);
        if (len > 0) { out[len] = '\0'; return; }
    }
    snprintf(out, n, "%s", g_get_home_dir());
}

static void ctx_new_window(GtkMenuItem *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    VteTerminal *term = get_active_terminal(app);
    char cwd[512];
    mkz_get_term_cwd(term, cwd, sizeof(cwd));
    gchar *argv[] = { (gchar *)"/usr/bin/markaz", NULL };
    g_spawn_async(cwd[0] ? cwd : NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static void ctx_open_fm_here(GtkMenuItem *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    VteTerminal *term = get_active_terminal(app);
    char cwd[512];
    mkz_get_term_cwd(term, cwd, sizeof(cwd));
    gchar *q = g_shell_quote(cwd[0] ? cwd : g_get_home_dir());
    gchar *cmd = g_strdup_printf("nautilus --new-window %s >/dev/null 2>&1 &", q);
    gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    g_free(cmd);
    g_free(q);
}

static void ctx_toggle_fullscreen(GtkMenuItem *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    if (!app || !app->window) return;
    GdkWindow *gw = gtk_widget_get_window(app->window);
    gboolean is_fs = gw && (gdk_window_get_state(gw) & GDK_WINDOW_STATE_FULLSCREEN);
    if (is_fs) gtk_window_unfullscreen(GTK_WINDOW(app->window));
    else       gtk_window_fullscreen(GTK_WINDOW(app->window));
}

static void ctx_toggle_readonly(GtkMenuItem *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    VteTerminal *term = get_active_terminal(app);
    if (!term) return;
    gboolean en = vte_terminal_get_input_enabled(term);
    vte_terminal_set_input_enabled(term, !en);
}

static void ctx_send_sigint(GtkMenuItem *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    VteTerminal *term = get_active_terminal(app);
    if (!term) return;
    vte_terminal_feed_child(term, "\x03", 1);
}

static void ctx_save_output(GtkMenuItem *item, gpointer data) {
    (void)item;
    MarkazApp *app = (MarkazApp *)data;
    VteTerminal *term = get_active_terminal(app);
    if (!term) return;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Save Terminal Output", GTK_WINDOW(app->window), GTK_FILE_CHOOSER_ACTION_SAVE,
        "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "markaz-output.txt");
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            GFile *gf = g_file_new_for_path(fn);
            GFileOutputStream *os = g_file_replace(gf, NULL, FALSE, G_FILE_CREATE_NONE, NULL, NULL);
            if (os) {
                vte_terminal_write_contents_sync(term, G_OUTPUT_STREAM(os), VTE_WRITE_DEFAULT, NULL, NULL);
                g_output_stream_close(G_OUTPUT_STREAM(os), NULL, NULL);
                g_object_unref(os);
            }
            g_object_unref(gf);
            g_free(fn);
        }
    }
    gtk_widget_destroy(dlg);
}

/* Continuous Drag-to-Scroll Selection: keeps selection alive & extends smoothly through scrollback */
typedef struct {
    GtkWidget *term_w;
    gboolean selecting;
    double last_x;
    double last_y;
    guint timer_id;
} MkzDragState;

static gboolean mkz_drag_autoscroll_tick(gpointer d) {
    MkzDragState *ds = (MkzDragState *)d;
    if (!ds->selecting || !GTK_IS_WIDGET(ds->term_w)) {
        ds->timer_id = 0;
        return G_SOURCE_REMOVE;
    }
    GtkAdjustment *vadj = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(ds->term_w));
    if (!vadj) return G_SOURCE_CONTINUE;

    int ah = gtk_widget_get_allocated_height(ds->term_w);
    double val = gtk_adjustment_get_value(vadj);
    double lo  = gtk_adjustment_get_lower(vadj);
    double hi  = gtk_adjustment_get_upper(vadj) - gtk_adjustment_get_page_size(vadj);
    double step = 0.0;
    double synth_y = ds->last_y;

    if (ds->last_y <= 22.0 && val > lo) {
        step = (ds->last_y < 0.0) ? -3.0 : -1.5;
        synth_y = 2.0;
    } else if (ds->last_y >= (double)(ah - 22) && val < hi) {
        step = (ds->last_y > (double)ah) ? 3.0 : 1.5;
        synth_y = (double)(ah - 3);
    }

    if (step != 0.0) {
        double nv = val + step;
        if (nv < lo) nv = lo;
        if (nv > hi) nv = hi;
        gtk_adjustment_set_value(vadj, nv);

        GdkWindow *gw = gtk_widget_get_window(ds->term_w);
        if (gw) {
            GdkEvent *ev = gdk_event_new(GDK_MOTION_NOTIFY);
            ev->motion.window = g_object_ref(gw);
            ev->motion.send_event = TRUE;
            ev->motion.time = GDK_CURRENT_TIME;
            ev->motion.x = ds->last_x;
            ev->motion.y = synth_y;
            ev->motion.state = GDK_BUTTON1_MASK;
            GdkDisplay *dp = gdk_window_get_display(gw);
            GdkSeat *seat = dp ? gdk_display_get_default_seat(dp) : NULL;
            if (seat) gdk_event_set_device(ev, gdk_seat_get_pointer(seat));
            gtk_widget_event(ds->term_w, ev);
            gdk_event_free(ev);
        }
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_mkz_drag_press(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    MkzDragState *ds = (MkzDragState *)d;
    if (ev->button == 1) {
        ds->selecting = TRUE;
        ds->last_x = ev->x;
        ds->last_y = ev->y;
        if (!ds->timer_id) ds->timer_id = g_timeout_add(35, mkz_drag_autoscroll_tick, ds);
    }
    return FALSE;
}

static gboolean on_mkz_drag_motion(GtkWidget *w, GdkEventMotion *ev, gpointer d) {
    (void)w;
    MkzDragState *ds = (MkzDragState *)d;
    if (ev->state & GDK_BUTTON1_MASK) {
        ds->selecting = TRUE;
        ds->last_x = ev->x;
        ds->last_y = ev->y;
    }
    return FALSE;
}

static gboolean on_mkz_drag_release(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    MkzDragState *ds = (MkzDragState *)d;
    if (ev->button == 1) {
        ds->selecting = FALSE;
        if (ds->timer_id) { g_source_remove(ds->timer_id); ds->timer_id = 0; }
    }
    return FALSE;
}

static void on_mkz_drag_destroy(GtkWidget *w, gpointer d) {
    (void)w;
    MkzDragState *ds = (MkzDragState *)d;
    ds->selecting = FALSE;
    if (ds->timer_id) { g_source_remove(ds->timer_id); ds->timer_id = 0; }
    g_free(ds);
}

static void mkz_attach_drag_scroll(GtkWidget *term_w, GtkWidget *scrolled) {
    if (scrolled && GTK_IS_SCROLLED_WINDOW(scrolled)) {
        gtk_scrolled_window_set_kinetic_scrolling(GTK_SCROLLED_WINDOW(scrolled), FALSE);
    }
    MkzDragState *ds = g_new0(MkzDragState, 1);
    ds->term_w = term_w;
    gtk_widget_add_events(term_w, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(term_w, "button-press-event",   G_CALLBACK(on_mkz_drag_press),   ds);
    g_signal_connect(term_w, "motion-notify-event",  G_CALLBACK(on_mkz_drag_motion),  ds);
    g_signal_connect(term_w, "button-release-event", G_CALLBACK(on_mkz_drag_release), ds);
    g_signal_connect(term_w, "destroy",              G_CALLBACK(on_mkz_drag_destroy), ds);
}

static void add_menu_entry(GtkWidget *menu, const char *label, const char *accel, GCallback cb, gpointer data) {
    GtkWidget *mi = gtk_menu_item_new();
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 24);
    GtkWidget *l_txt = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(l_txt), 0.0f);
    gtk_box_pack_start(GTK_BOX(hb), l_txt, TRUE, TRUE, 0);
    if (accel && accel[0]) {
        GtkWidget *l_acc = gtk_label_new(accel);
        gtk_label_set_xalign(GTK_LABEL(l_acc), 1.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(l_acc), "mkz-accel");
        gtk_box_pack_end(GTK_BOX(hb), l_acc, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(mi), hb);
    g_signal_connect(mi, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
}

static gboolean on_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer user_data) {
    (void)widget;
    MarkazApp *app = (MarkazApp *)user_data;
    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        markaz_sync_menu_theme();
        GtkWidget *menu = gtk_menu_new();
        gtk_menu_set_reserve_toggle_size(GTK_MENU(menu), FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(menu), "mkz-ctx-menu");

        add_menu_entry(menu, "Copy",         "Ctrl+Shift+C", G_CALLBACK(ctx_copy), app);
        add_menu_entry(menu, "Paste",        "Ctrl+Shift+V", G_CALLBACK(ctx_paste), app);
        add_menu_entry(menu, "Select All",   NULL,           G_CALLBACK(ctx_select_all), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_menu_entry(menu, "New Tab",               "Ctrl+Shift+T", G_CALLBACK(ctx_new_tab), app);
        add_menu_entry(menu, "New Window",            NULL,           G_CALLBACK(ctx_new_window), app);
        add_menu_entry(menu, "Open File Manager Here",NULL,           G_CALLBACK(ctx_open_fm_here), app);
        add_menu_entry(menu, "Close Tab",             "Ctrl+Shift+W", G_CALLBACK(ctx_close_tab), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        VteTerminal *_cur_t = get_active_terminal(app);
        GdkWindow *_gw = app->window ? gtk_widget_get_window(app->window) : NULL;
        gboolean _is_fs = _gw && (gdk_window_get_state(_gw) & GDK_WINDOW_STATE_FULLSCREEN);
        gboolean _is_ro = _cur_t && !vte_terminal_get_input_enabled(_cur_t);
        add_menu_entry(menu, _is_fs ? "Exit Fullscreen" : "Fullscreen", "F11", G_CALLBACK(ctx_toggle_fullscreen), app);
        add_menu_entry(menu, _is_ro ? "Read-Only: ON" : "Read-Only: OFF", NULL, G_CALLBACK(ctx_toggle_readonly), app);
        add_menu_entry(menu, "Send Interrupt",        "Ctrl+C",       G_CALLBACK(ctx_send_sigint), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_menu_entry(menu, "Zoom In",               "Ctrl++",       G_CALLBACK(ctx_zoom_in), app);
        add_menu_entry(menu, "Zoom Out",              "Ctrl+-",       G_CALLBACK(ctx_zoom_out), app);
        add_menu_entry(menu, "Reset Zoom",            "Ctrl+0",       G_CALLBACK(ctx_zoom_reset), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_menu_entry(menu, "Save Output...",        NULL,           G_CALLBACK(ctx_save_output), app);
        add_menu_entry(menu, "Clear Screen",          NULL,           G_CALLBACK(ctx_clear), app);

        gtk_widget_show_all(menu);
        gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer user_data) {
    (void)widget;
    MarkazApp *app = (MarkazApp *)user_data;
    VteTerminal *term = get_active_terminal(app);
    guint mods = ev->state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK | GDK_MOD1_MASK);

    if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        if (ev->keyval == GDK_KEY_C || ev->keyval == GDK_KEY_c) {
            if (term) vte_terminal_copy_clipboard_format(term, VTE_FORMAT_TEXT);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_V || ev->keyval == GDK_KEY_v) {
            if (term) vte_terminal_paste_clipboard(term);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_T || ev->keyval == GDK_KEY_t) {
            char *cwd = get_terminal_cwd(term);
            add_terminal_tab(app, cwd, NULL);
            g_free(cwd);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_W || ev->keyval == GDK_KEY_w) {
            ctx_close_tab(NULL, app);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_F11) { ctx_toggle_fullscreen(NULL, app); return TRUE; }
    if (ev->keyval == GDK_KEY_plus || ev->keyval == GDK_KEY_equal) {
            zoom_terminal(term, 0.1, FALSE);
            return TRUE;
        }
    }

    if (mods == GDK_CONTROL_MASK) {
        if (ev->keyval == GDK_KEY_plus || ev->keyval == GDK_KEY_equal || ev->keyval == GDK_KEY_KP_Add) {
            zoom_terminal(term, 0.1, FALSE);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_minus || ev->keyval == GDK_KEY_KP_Subtract) {
            zoom_terminal(term, -0.1, FALSE);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_0 || ev->keyval == GDK_KEY_KP_0) {
            zoom_terminal(term, 0.0, TRUE);
            return TRUE;
        }
        if (ev->keyval == GDK_KEY_Tab) {
            gtk_notebook_next_page(GTK_NOTEBOOK(app->notebook));
            return TRUE;
        }
    }

    if (mods == (GDK_CONTROL_MASK | GDK_SHIFT_MASK) && ev->keyval == GDK_KEY_ISO_Left_Tab) {
        gtk_notebook_prev_page(GTK_NOTEBOOK(app->notebook));
        return TRUE;
    }

    return FALSE;
}

static void apply_terminal_theme(VteTerminal *term) {
    GdkRGBA fg, bg, cur_bg, cur_fg, pal[16];
    gdk_rgba_parse(&bg, "#0d1117");
    gdk_rgba_parse(&fg, "#e6edf3");
    gdk_rgba_parse(&cur_bg, "#58a6ff");
    gdk_rgba_parse(&cur_fg, "#0d1117");
    for (int i = 0; i < 16; i++) {
        gdk_rgba_parse(&pal[i], MARKAZ_PALETTE_HEX[i]);
    }

    vte_terminal_set_colors(term, &fg, &bg, pal, 16);
    vte_terminal_set_color_cursor(term, &cur_bg);
    vte_terminal_set_color_cursor_foreground(term, &cur_fg);
    vte_terminal_set_cursor_shape(term, VTE_CURSOR_SHAPE_BLOCK);
    vte_terminal_set_cursor_blink_mode(term, VTE_CURSOR_BLINK_ON);
    vte_terminal_set_scrollback_lines(term, 10000);
    vte_terminal_set_scroll_on_output(term, FALSE);
    vte_terminal_set_scroll_on_keystroke(term, TRUE);
    vte_terminal_set_audible_bell(term, FALSE);

    PangoFontDescription *font = pango_font_description_from_string("DejaVu Sans Mono 11");
    if (font) {
        vte_terminal_set_font(term, font);
        pango_font_description_free(font);
    }
}

static void add_terminal_tab(MarkazApp *app, const char *workdir, char **cmd_argv) {
    GtkWidget *term_w = vte_terminal_new();
    VteTerminal *term = VTE_TERMINAL(term_w);
    apply_terminal_theme(term);

    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scrolled), term_w);
    mkz_attach_drag_scroll(term_w, scrolled);

    g_object_set_data(G_OBJECT(term), "markaz-scrolled", scrolled);
    g_signal_connect(term_w, "child-exited", G_CALLBACK(on_child_exited), app);
    g_signal_connect(term_w, "window-title-changed", G_CALLBACK(on_title_changed), app);
    g_signal_connect(term_w, "button-press-event", G_CALLBACK(on_button_press), app);

    GtkWidget *tab_lbl = gtk_label_new(MARKAZ_APP_NAME);
    gint page = gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), scrolled, tab_lbl);
    gtk_widget_show_all(scrolled);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(app->notebook), page);
    update_tab_visibility(app);

    char *default_argv[2];
    char **spawn_argv = cmd_argv;
    if (!spawn_argv || !spawn_argv[0]) {
        const char *sh = g_getenv("SHELL");
        if (!sh || !sh[0] || access(sh, X_OK) != 0) sh = "/bin/bash";
        default_argv[0] = (char *)sh;
        default_argv[1] = NULL;
        spawn_argv = default_argv;
    }

    char **envp = g_get_environ();
    envp = g_environ_setenv(envp, "TERM", "xterm-256color", TRUE);
    envp = g_environ_setenv(envp, "COLORTERM", "truecolor", TRUE);
    envp = g_environ_setenv(envp, "HIKMAH_TERMINAL", "markaz", TRUE);
    envp = g_environ_unsetenv(envp, "MARKAZ_BANNER_SHOWN");

    /* Inherit process CWD when workdir is NULL so "Open Terminal Here" lands in exact folder */
    const char *dir = (workdir && workdir[0] && access(workdir, R_OK | X_OK) == 0)
        ? workdir : NULL;

    vte_terminal_spawn_async(
        term,
        VTE_PTY_DEFAULT,
        dir,
        spawn_argv,
        envp,
        G_SPAWN_SEARCH_PATH,
        NULL, NULL, NULL,
        -1, NULL, NULL, NULL
    );
    g_strfreev(envp);

    gtk_widget_grab_focus(term_w);
    update_window_title(app);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    const char *workdir = NULL;
    char *custom_title = NULL;
    char **exec_argv = NULL;
    char *sh_wrap[4] = { NULL, NULL, NULL, NULL };

    for (int i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "--working-directory") == 0 ||
             strcmp(argv[i], "-d") == 0 ||
             strcmp(argv[i], "-D") == 0) && i + 1 < argc) {
            workdir = argv[++i];
        } else if (strncmp(argv[i], "--working-directory=", 20) == 0) {
            workdir = argv[i] + 20;
        } else if ((strcmp(argv[i], "-T") == 0 || strcmp(argv[i], "--title") == 0) && i + 1 < argc) {
            custom_title = argv[++i];
        } else if ((strcmp(argv[i], "-x") == 0 || strcmp(argv[i], "--execute") == 0) && i + 1 < argc) {
            exec_argv = &argv[i + 1];
            break;
        } else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc) {
            if (i + 2 == argc) {
                /* Single string argument: execute via /bin/sh -c */
                sh_wrap[0] = (char *)"/bin/sh";
                sh_wrap[1] = (char *)"-c";
                sh_wrap[2] = argv[i + 1];
                sh_wrap[3] = NULL;
                exec_argv = sh_wrap;
            } else {
                exec_argv = &argv[i + 1];
            }
            break;
        }
    }

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, MARKAZ_CSS, -1, NULL);
    GdkScreen *scr = gdk_screen_get_default();
    if (scr) {
        gtk_style_context_add_provider_for_screen(
            scr, GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }
    g_object_unref(css);

    MarkazApp app;
    memset(&app, 0, sizeof(app));
    app.custom_title = custom_title;

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), custom_title ? custom_title : MARKAZ_APP_NAME);
    gtk_window_set_default_size(GTK_WINDOW(app.window), MARKAZ_DEFAULT_W, MARKAZ_DEFAULT_H);
    if (access(MARKAZ_ICON_PATH, R_OK) == 0) {
        gtk_window_set_icon_from_file(GTK_WINDOW(app.window), MARKAZ_ICON_PATH, NULL);
    } else {
        gtk_window_set_icon_name(GTK_WINDOW(app.window), "utilities-terminal");
    }

    app.notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(app.notebook), TRUE);
    gtk_notebook_set_show_border(GTK_NOTEBOOK(app.notebook), FALSE);
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(app.notebook), FALSE);
    gtk_container_add(GTK_CONTAINER(app.window), app.notebook);

    g_signal_connect(app.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(app.window, "key-press-event", G_CALLBACK(on_key_press), &app);
    g_signal_connect(app.notebook, "switch-page", G_CALLBACK(on_switch_page), &app);

    add_terminal_tab(&app, workdir, exec_argv);
    gtk_widget_show_all(app.window);
    gtk_main();
    return 0;
}
