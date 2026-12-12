/*
 * Hikmah Start Menu — 100% Mouse-Free Keyboard Navigation & Focus-Safe (Phase 4 Fix 3)
 */

#include "hikmah-taskbar.h"

enum {
    KB_ZONE_SEARCH      = 0,
    KB_ZONE_APPLIST     = 1,
    KB_ZONE_ALL_BTN     = 2,
    KB_ZONE_RIGHT_PANE  = 3,
    KB_ZONE_SHUTDOWN    = 4,
    KB_ZONE_POWER_ARROW = 5
};

static GtkTargetEntry SM_DND_TARGETS[] = {
    { (gchar *)"text/uri-list", 0, 0 }
};

static void render_sm_view(HikmahShell *sh);
static void sm_apply_kb_highlight(HikmahShell *sh);

/* ==================== PERSISTENT START PINS & TOP-4 RECENT ==================== */
static void save_sm_pins(HikmahShell *sh) {
    hikmah_ensure_config_dir(sh);
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/start-pins.conf", sh->home_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < sh->sm_pin_count; i++) {
        if (sh->sm_pins[i][0]) fprintf(f, "%s\n", sh->sm_pins[i]);
    }
    fclose(f);
}

static void load_sm_pins(HikmahShell *sh) {
    sh->sm_pin_count = 0;
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/start-pins.conf", sh->home_dir);
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(sh->sm_pins[sh->sm_pin_count++], 128, "thunar");
        if (access("/usr/bin/markaz", X_OK) == 0)
            snprintf(sh->sm_pins[sh->sm_pin_count++], 128, "markaz");
        else
            snprintf(sh->sm_pins[sh->sm_pin_count++], 128, "xfce4-terminal");
        save_sm_pins(sh);
        return;
    }
    char line[160];
    while (fgets(line, sizeof(line), f) && sh->sm_pin_count < MAX_PINS) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] && line[0] != '#' && strcasecmp(line, "thunar-bulk-rename") != 0) {
            snprintf(sh->sm_pins[sh->sm_pin_count++], 128, "%.127s", line);
        }
    }
    fclose(f);
}

static bool is_start_pinned(HikmahShell *sh, const char *app_id) {
    if (!app_id || !app_id[0]) return false;
    for (int i = 0; i < sh->sm_pin_count; i++) {
        if (strcasecmp(sh->sm_pins[i], app_id) == 0) return true;
    }
    return false;
}

static void toggle_start_pin(HikmahShell *sh, const char *app_id) {
    if (!app_id || !app_id[0]) return;
    for (int i = 0; i < sh->sm_pin_count; i++) {
        if (strcasecmp(sh->sm_pins[i], app_id) == 0) {
            for (int j = i; j + 1 < sh->sm_pin_count; j++) strcpy(sh->sm_pins[j], sh->sm_pins[j + 1]);
            sh->sm_pin_count--;
            save_sm_pins(sh);
            render_sm_view(sh);
            return;
        }
    }
    if (sh->sm_pin_count < MAX_PINS) {
        snprintf(sh->sm_pins[sh->sm_pin_count++], 128, "%.127s", app_id);
        save_sm_pins(sh);
        render_sm_view(sh);
    }
}

static void save_recents(HikmahShell *sh) {
    hikmah_ensure_config_dir(sh);
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/recent-apps.conf", sh->home_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < sh->recent_count; i++) {
        fprintf(f, "%s|%d|%ld\n", sh->recents[i].app_id, sh->recents[i].count, sh->recents[i].last_used);
    }
    fclose(f);
}

static void load_recents(HikmahShell *sh) {
    sh->recent_count = 0;
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/recent-apps.conf", sh->home_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f) && sh->recent_count < MAX_RECENTS) {
        line[strcspn(line, "\r\n")] = 0;
        char *p1 = strchr(line, '|');
        char *p2 = p1 ? strchr(p1 + 1, '|') : NULL;
        if (!p1 || !p2) continue;
        *p1 = 0;
        *p2 = 0;
        if (strcasecmp(line, "thunar-bulk-rename") == 0) continue;
        RecentEntry *r = &sh->recents[sh->recent_count++];
        snprintf(r->app_id, sizeof(r->app_id), "%.127s", line);
        r->count = atoi(p1 + 1);
        r->last_used = atol(p2 + 1);
    }
    fclose(f);
}

static int cmp_recents(const void *a, const void *b) {
    const RecentEntry *ra = (const RecentEntry *)a;
    const RecentEntry *rb = (const RecentEntry *)b;
    if (rb->count != ra->count) return rb->count - ra->count;
    if (rb->last_used > ra->last_used) return 1;
    if (rb->last_used < ra->last_used) return -1;
    return 0;
}

void hikmah_startmenu_record_launch(HikmahShell *sh, const char *app_id) {
    if (!app_id || !app_id[0]) return;
    long now = (long)time(NULL);
    for (int i = 0; i < sh->recent_count; i++) {
        if (strcasecmp(sh->recents[i].app_id, app_id) == 0) {
            sh->recents[i].count++;
            sh->recents[i].last_used = now;
            qsort(sh->recents, (size_t)sh->recent_count, sizeof(RecentEntry), cmp_recents);
            save_recents(sh);
            return;
        }
    }
    if (sh->recent_count >= MAX_RECENTS) sh->recent_count = MAX_RECENTS - 1;
    RecentEntry *r = &sh->recents[sh->recent_count++];
    snprintf(r->app_id, sizeof(r->app_id), "%.127s", app_id);
    r->count = 1;
    r->last_used = now;
    qsort(sh->recents, (size_t)sh->recent_count, sizeof(RecentEntry), cmp_recents);
    save_recents(sh);
}

/* ==================== PIXEL-FLUSH PLACEMENT & BULLETPROOF FOCUS ==================== */
static void place_start_menu_flush(HikmahShell *sh, int actual_h) {
    int bh = hikmah_effective_bar_h(sh);
    int mx = sh->mon_x;
    int my = sh->mon_y + sh->mon_h - bh - actual_h;
    if (my < sh->mon_y) my = sh->mon_y;
    gtk_window_move(GTK_WINDOW(sh->menu_win), mx, my);
}

static void on_sm_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (!gtk_widget_get_visible(sh->menu_win)) return;
    if (alloc->width != sh->sm_last_placed_w || alloc->height != sh->sm_last_placed_h) {
        sh->sm_last_placed_w = alloc->width;
        sh->sm_last_placed_h = alloc->height;
        place_start_menu_flush(sh, alloc->height);
    }
}

static void force_x11_focus_menu(HikmahShell *sh) {
    if (!sh->menu_win || !gtk_widget_get_visible(sh->menu_win)) return;
    gtk_window_present_with_time(GTK_WINDOW(sh->menu_win), GDK_CURRENT_TIME);
    GdkWindow *gw = gtk_widget_get_window(sh->menu_win);
    GdkDisplay *gdpy = gdk_display_get_default();
    if (gw && gdpy) {
        Display *xdpy = gdk_x11_display_get_xdisplay(gdpy);
        Window xid = gdk_x11_window_get_xid(gw);
        if (xdpy && xid) {
            gdk_x11_display_error_trap_push(gdpy);
            XSetInputFocus(xdpy, xid, RevertToParent, CurrentTime);
            XSync(xdpy, False);
            gdk_x11_display_error_trap_pop_ignored(gdpy);
        }
    }
    /* Keep entry unfocused on open so no blinking cursor steals the clean placeholder!
       Typing any letter/number immediately focuses entry and inserts that character. */
    gtk_window_set_focus(GTK_WINDOW(sh->menu_win), NULL);
}

static gboolean sm_post_show_place_idle(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->menu_win && gtk_widget_get_visible(sh->menu_win)) {
        int aw = 0, ah = 0;
        gtk_window_get_size(GTK_WINDOW(sh->menu_win), &aw, &ah);
        if (ah > 0) place_start_menu_flush(sh, ah);
        force_x11_focus_menu(sh);
    }
    return G_SOURCE_REMOVE;
}

void hikmah_startmenu_hide(HikmahShell *sh) {
    if (sh->sm_focus_hide_timer) {
        g_source_remove(sh->sm_focus_hide_timer);
        sh->sm_focus_hide_timer = 0;
    }
    sh->sm_ctx_open = false;
    sh->sm_last_placed_w = 0;
    sh->sm_last_placed_h = 0;
    if (sh->menu_win && gtk_widget_get_visible(sh->menu_win)) {
        gtk_widget_hide(sh->menu_win);
        sh->last_menu_close_us = g_get_monotonic_time();
    }
    if (sh->start_btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->start_btn), "active");
    }
}

/* ==================== UNIFIED KEYBOARD HIGHLIGHT ENGINE ==================== */
static void sm_clear_all_kb_highlights(HikmahShell *sh) {
    for (int i = 0; i < sh->sm_row_count; i++) {
        if (sh->sm_rows[i]) {
            gtk_style_context_remove_class(gtk_widget_get_style_context(sh->sm_rows[i]), "kb-selected");
        }
    }
    for (int i = 0; i < sh->sm_right_count; i++) {
        if (sh->sm_right_items[i]) {
            gtk_style_context_remove_class(gtk_widget_get_style_context(sh->sm_right_items[i]), "kb-selected");
        }
    }
    if (sh->sm_all_btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->sm_all_btn), "kb-selected");
    }
    if (sh->sm_sd_main_btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->sm_sd_main_btn), "kb-selected");
    }
    if (sh->sm_sd_arr_btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->sm_sd_arr_btn), "kb-selected");
    }
}

static void sm_scroll_row_into_view(HikmahShell *sh, GtkWidget *w) {
    if (!w || !sh->sm_scroll) return;
    GdkRectangle alloc;
    gtk_widget_get_allocation(w, &alloc);
    GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sh->sm_scroll));
    if (vadj && alloc.height > 0) {
        gdouble cur  = gtk_adjustment_get_value(vadj);
        gdouble page = gtk_adjustment_get_page_size(vadj);
        if ((gdouble)alloc.y < cur) {
            gtk_adjustment_set_value(vadj, (gdouble)alloc.y);
        } else if ((gdouble)(alloc.y + alloc.height) > cur + page) {
            gtk_adjustment_set_value(vadj, (gdouble)(alloc.y + alloc.height) - page);
        }
    }
}

static void sm_apply_kb_highlight(HikmahShell *sh) {
    sm_clear_all_kb_highlights(sh);

    if (sh->sm_kb_zone == KB_ZONE_APPLIST) {
        if (sh->sm_row_count > 0) {
            if (sh->sm_sel_idx < 0 || sh->sm_sel_idx >= sh->sm_row_count) sh->sm_sel_idx = 0;
            GtkWidget *w = sh->sm_rows[sh->sm_sel_idx];
            if (w) {
                gtk_style_context_add_class(gtk_widget_get_style_context(w), "kb-selected");
                sm_scroll_row_into_view(sh, w);
            }
        }
    } else if (sh->sm_kb_zone == KB_ZONE_ALL_BTN && sh->sm_all_btn) {
        gtk_style_context_add_class(gtk_widget_get_style_context(sh->sm_all_btn), "kb-selected");
    } else if (sh->sm_kb_zone == KB_ZONE_RIGHT_PANE && sh->sm_right_count > 0) {
        if (sh->sm_right_idx < 0 || sh->sm_right_idx >= sh->sm_right_count) sh->sm_right_idx = 0;
        GtkWidget *w = sh->sm_right_items[sh->sm_right_idx];
        if (w) gtk_style_context_add_class(gtk_widget_get_style_context(w), "kb-selected");
    } else if (sh->sm_kb_zone == KB_ZONE_SHUTDOWN && sh->sm_sd_main_btn) {
        gtk_style_context_add_class(gtk_widget_get_style_context(sh->sm_sd_main_btn), "kb-selected");
    } else if (sh->sm_kb_zone == KB_ZONE_POWER_ARROW && sh->sm_sd_arr_btn) {
        gtk_style_context_add_class(gtk_widget_get_style_context(sh->sm_sd_arr_btn), "kb-selected");
    }
}

/* ==================== ADD TO DESKTOP & DRAG-TO-DESKTOP ==================== */
static void add_app_to_desktop(HikmahShell *sh, const char *app_id) {
    const AppEntry *a = hikmah_find_app_by_id(sh, app_id);
    if (!a || !a->desktop_path[0]) return;

    char dst[768];
    snprintf(dst, sizeof(dst), "%s/Desktop/%s.desktop", sh->home_dir, a->id);
    FILE *in = fopen(a->desktop_path, "rb");
    if (!in) return;
    FILE *out = fopen(dst, "wb");
    if (out) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, out);
        fclose(out);
        chmod(dst, 0755);
    }
    fclose(in);
}

static void on_sm_drag_data_get(GtkWidget *w, GdkDragContext *ctx, GtkSelectionData *sel,
                                guint info, guint time_v, gpointer data) {
    (void)ctx; (void)info; (void)time_v; (void)data;
    const char *dpath = (const char *)g_object_get_data(G_OBJECT(w), "desktop-path");
    if (dpath && dpath[0]) {
        gchar *uri = g_filename_to_uri(dpath, NULL, NULL);
        if (uri) {
            gchar *uris[2] = { uri, NULL };
            gtk_selection_data_set_uris(sel, uris);
            g_free(uri);
        }
    }
}

/* ==================== APP ROW CLICK & STAY-OPEN RIGHT-CLICK MENU ==================== */
static void launch_app_entry(HikmahShell *sh, const char *app_id, const char *exec_cmd) {
    hikmah_startmenu_hide(sh);
    if (app_id && app_id[0]) hikmah_startmenu_record_launch(sh, app_id);
    if (exec_cmd && exec_cmd[0]) hikmah_spawn_detached(exec_cmd);
}

static void on_sm_app_click(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *app_id   = (const char *)g_object_get_data(G_OBJECT(btn), "app-id");
    const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(btn), "app-exec");
    launch_app_entry(sh, app_id, exec_cmd);
}

static void on_sm_file_click(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *fpath = (const char *)g_object_get_data(G_OBJECT(btn), "file-path");
    bool is_dir = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "file-isdir")) != 0;
    hikmah_startmenu_hide(sh);
    if (!fpath) return;
    if (is_dir) {
        hikmah_open_folder(fpath);
    } else {
        gchar *q = g_shell_quote(fpath);
        gchar *cmd = g_strdup_printf("xdg-open %s 2>/dev/null || /usr/bin/thunar %s", q, q);
        hikmah_spawn_detached(cmd);
        g_free(cmd);
        g_free(q);
    }
}

static void on_sm_ctx_deactivate(GtkWidget *menu, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->sm_ctx_open = false;
    hikmah_destroy_menu_deferred(menu);
    if (sh->menu_win && gtk_widget_get_visible(sh->menu_win)) {
        force_x11_focus_menu(sh);
    }
}

static void on_sm_ctx_open(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *app_id   = (const char *)g_object_get_data(G_OBJECT(mi), "app-id");
    const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(mi), "app-exec");
    launch_app_entry(sh, app_id, exec_cmd);
}

static void on_sm_ctx_open_root(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *cmd = (const char *)g_object_get_data(G_OBJECT(mi), "root-cmd");
    hikmah_startmenu_hide(sh);
    if (cmd) hikmah_spawn_detached(cmd);
}

static void on_sm_ctx_pin_start(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *app_id = (const char *)g_object_get_data(G_OBJECT(mi), "app-id");
    if (app_id) toggle_start_pin(sh, app_id);
}

static void on_sm_ctx_pin_tb(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *app_id = (const char *)g_object_get_data(G_OBJECT(mi), "app-id");
    if (app_id) hikmah_toggle_taskbar_pin(sh, app_id);
}

static void on_sm_ctx_add_desk(GtkWidget *mi, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *app_id = (const char *)g_object_get_data(G_OBJECT(mi), "app-id");
    if (app_id) add_app_to_desktop(sh, app_id);
}

static gboolean on_sm_app_rclick(GtkWidget *btn, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->button != 3) return FALSE;

    const char *app_id   = (const char *)g_object_get_data(G_OBJECT(btn), "app-id");
    const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(btn), "app-exec");
    if (!app_id) return FALSE;

    GtkWidget *menu = gtk_menu_new();

    GtkWidget *m_open = gtk_menu_item_new_with_label("Open");
    g_object_set_data_full(G_OBJECT(m_open), "app-id",   g_strdup(app_id), g_free);
    g_object_set_data_full(G_OBJECT(m_open), "app-exec", g_strdup(exec_cmd ? exec_cmd : ""), g_free);
    g_signal_connect(m_open, "activate", G_CALLBACK(on_sm_ctx_open), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_open);

    if (strcasecmp(app_id, "markaz") == 0) {
        GtkWidget *m_root = gtk_menu_item_new_with_label("Open as Root");
        g_object_set_data_full(G_OBJECT(m_root), "root-cmd",
            g_strdup("/usr/bin/markaz -T 'Markaz (Root)' -e 'echo \"Enter root password:\"; exec su -'"), g_free);
        g_signal_connect(m_root, "activate", G_CALLBACK(on_sm_ctx_open_root), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_root);
    } else if (strcasecmp(app_id, "thunar") == 0) {
        GtkWidget *m_root = gtk_menu_item_new_with_label("Open as Root (/)");
        g_object_set_data_full(G_OBJECT(m_root), "root-cmd",
            g_strdup("/usr/bin/markaz -T 'Thunar Root Auth' -e 'sudo /usr/bin/thunar /'"), g_free);
        g_signal_connect(m_root, "activate", G_CALLBACK(on_sm_ctx_open_root), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_root);
    }

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());

    bool sp = is_start_pinned(sh, app_id);
    GtkWidget *m_sp = gtk_menu_item_new_with_label(sp ? "Unpin from Start Menu" : "Pin to Start Menu");
    g_object_set_data_full(G_OBJECT(m_sp), "app-id", g_strdup(app_id), g_free);
    g_signal_connect(m_sp, "activate", G_CALLBACK(on_sm_ctx_pin_start), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_sp);

    bool tp = hikmah_is_taskbar_pinned(sh, app_id);
    GtkWidget *m_tp = gtk_menu_item_new_with_label(tp ? "Unpin from Taskbar" : "Pin to Taskbar");
    g_object_set_data_full(G_OBJECT(m_tp), "app-id", g_strdup(app_id), g_free);
    g_signal_connect(m_tp, "activate", G_CALLBACK(on_sm_ctx_pin_tb), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_tp);

    GtkWidget *m_dk = gtk_menu_item_new_with_label("Add to Desktop");
    g_object_set_data_full(G_OBJECT(m_dk), "app-id", g_strdup(app_id), g_free);
    g_signal_connect(m_dk, "activate", G_CALLBACK(on_sm_ctx_add_desk), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_dk);

    sh->sm_ctx_open = true;
    g_signal_connect(menu, "deactivate", G_CALLBACK(on_sm_ctx_deactivate), sh);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
    return TRUE;
}

static GtkWidget *make_app_row(HikmahShell *sh, const AppEntry *a) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "sm-prog-btn");

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
    GtkWidget *ic  = hikmah_make_icon(a->icon, 22);
    GtkWidget *lbl = gtk_label_new(a->name);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(btn), row);

    g_object_set_data_full(G_OBJECT(btn), "app-id",       g_strdup(a->id),           g_free);
    g_object_set_data_full(G_OBJECT(btn), "app-exec",     g_strdup(a->exec),         g_free);
    g_object_set_data_full(G_OBJECT(btn), "desktop-path", g_strdup(a->desktop_path), g_free);
    g_signal_connect(btn, "clicked",            G_CALLBACK(on_sm_app_click), sh);
    g_signal_connect(btn, "button-press-event", G_CALLBACK(on_sm_app_rclick), sh);

    if (a->desktop_path[0]) {
        gtk_drag_source_set(btn, GDK_BUTTON1_MASK, SM_DND_TARGETS, 1, GDK_ACTION_COPY);
        g_signal_connect(btn, "drag-data-get", G_CALLBACK(on_sm_drag_data_get), sh);
    }

    if (sh->sm_row_count < MAX_APPS) sh->sm_rows[sh->sm_row_count++] = btn;
    return btn;
}

/* ==================== A-Z ALPHABET JUMP GRID & UNIVERSAL FILE SEARCH ==================== */
typedef struct {
    HikmahShell *sh;
    int bucket;
} AzJumpCtx;

static gboolean scroll_to_bucket_idle(gpointer data) {
    AzJumpCtx *ctx = (AzJumpCtx *)data;
    HikmahShell *sh = ctx->sh;
    int b = ctx->bucket;
    if (b >= 0 && b < 27 && sh->az_letter_headers[b] && sh->sm_scroll) {
        GdkRectangle alloc;
        gtk_widget_get_allocation(sh->az_letter_headers[b], &alloc);
        GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sh->sm_scroll));
        if (vadj) gtk_adjustment_set_value(vadj, (gdouble)alloc.y);
    }
    g_free(ctx);
    return G_SOURCE_REMOVE;
}

static void on_az_header_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    sh->sm_view = SM_VIEW_AZ_GRID;
    render_sm_view(sh);
}

static void on_az_grid_letter_clicked(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    int bucket = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "az-bucket"));
    sh->sm_view = SM_VIEW_ALL_AZ;
    render_sm_view(sh);
    AzJumpCtx *ctx = g_new0(AzJumpCtx, 1);
    ctx->sh = sh;
    ctx->bucket = bucket;
    g_idle_add(scroll_to_bucket_idle, ctx);
}

static int app_az_bucket(const char *name) {
    if (!name || !name[0]) return 0;
    unsigned char c = (unsigned char)toupper((unsigned char)name[0]);
    if (c >= 'A' && c <= 'Z') return (c - 'A') + 1;
    return 0;
}

typedef struct {
    char name[128];
    char path[640];
    bool is_dir;
} FileHit;

static void search_files_rec(const char *dir_path, const char *q, int depth,
                             FileHit *hits, int *hit_cnt, int max_hits) {
    if (depth > 3 || *hit_cnt >= max_hits) return;
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && *hit_cnt < max_hits) {
        if (de->d_name[0] == '.') continue;
        char full[640];
        snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        struct stat st;
        if (lstat(full, &st) != 0) continue;
        bool is_dir = S_ISDIR(st.st_mode);
        if (strcasestr(de->d_name, q) != NULL) {
            FileHit *h = &hits[(*hit_cnt)++];
            snprintf(h->name, sizeof(h->name), "%.127s", de->d_name);
            snprintf(h->path, sizeof(h->path), "%.639s", full);
            h->is_dir = is_dir;
        }
        if (is_dir && depth < 3) search_files_rec(full, q, depth + 1, hits, hit_cnt, max_hits);
    }
    closedir(d);
}

static void clear_sm_list(HikmahShell *sh) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(sh->sm_list_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
    memset(sh->az_letter_headers, 0, sizeof(sh->az_letter_headers));
    sh->sm_row_count = 0;
    sh->sm_sel_idx = -1;
}

static void add_section_lbl(HikmahShell *sh, const char *txt) {
    GtkWidget *lbl = gtk_label_new(txt);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "sm-sec-hdr");
    gtk_box_pack_start(GTK_BOX(sh->sm_list_box), lbl, FALSE, FALSE, 1);
}

static void add_divider(HikmahShell *sh) {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "sm-sep");
    gtk_box_pack_start(GTK_BOX(sh->sm_list_box), sep, FALSE, FALSE, 2);
}

static void render_sm_view(HikmahShell *sh) {
    clear_sm_list(sh);
    const char *q = sh->sm_search_entry ? gtk_entry_get_text(GTK_ENTRY(sh->sm_search_entry)) : "";

    if (q && q[0] != '\0') sh->sm_view = SM_VIEW_SEARCH;

    if (sh->sm_view == SM_VIEW_SEARCH) {
        gtk_label_set_text(GTK_LABEL(sh->sm_all_lbl), "◂  Clear Search");
        add_section_lbl(sh, "Programs");
        int pcnt = 0;
        for (int i = 0; i < sh->app_count; i++) {
            AppEntry *a = &sh->apps[i];
            if (strcasestr(a->name, q) || strcasestr(a->id, q)) {
                gtk_box_pack_start(GTK_BOX(sh->sm_list_box), make_app_row(sh, a), FALSE, FALSE, 0);
                pcnt++;
            }
        }
        if (pcnt == 0) {
            GtkWidget *np = gtk_label_new("No matching programs");
            gtk_label_set_xalign(GTK_LABEL(np), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(np), "sm-muted");
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), np, FALSE, FALSE, 4);
        }

        add_divider(sh);
        add_section_lbl(sh, "Files");
        FileHit hits[12];
        int fcnt = 0;
        search_files_rec(sh->home_dir, q, 0, hits, &fcnt, 12);
        for (int i = 0; i < fcnt; i++) {
            GtkWidget *fbtn = gtk_button_new();
            gtk_button_set_relief(GTK_BUTTON(fbtn), GTK_RELIEF_NONE);
            gtk_widget_set_can_focus(fbtn, FALSE);
            gtk_style_context_add_class(gtk_widget_get_style_context(fbtn), "sm-prog-btn");
            gtk_widget_set_tooltip_text(fbtn, hits[i].path);

            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 9);
            GtkWidget *ic  = hikmah_make_icon(hits[i].is_dir ? "folder" : "text-x-generic", 18);
            GtkWidget *lbl = gtk_label_new(hits[i].name);
            gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
            gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);
            gtk_container_add(GTK_CONTAINER(fbtn), row);

            g_object_set_data_full(G_OBJECT(fbtn), "file-path", g_strdup(hits[i].path), g_free);
            g_object_set_data(G_OBJECT(fbtn), "file-isdir", GINT_TO_POINTER(hits[i].is_dir ? 1 : 0));
            g_signal_connect(fbtn, "clicked", G_CALLBACK(on_sm_file_click), sh);
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), fbtn, FALSE, FALSE, 0);
            if (sh->sm_row_count < MAX_APPS) sh->sm_rows[sh->sm_row_count++] = fbtn;
        }
        if (fcnt == 0) {
            GtkWidget *nf = gtk_label_new("No matching files");
            gtk_label_set_xalign(GTK_LABEL(nf), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(nf), "sm-muted");
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), nf, FALSE, FALSE, 4);
        }
        if (sh->sm_row_count > 0) {
            sh->sm_kb_zone = KB_ZONE_APPLIST;
            sh->sm_sel_idx = 0;
        }
    } else if (sh->sm_view == SM_VIEW_AZ_GRID) {
        gtk_label_set_text(GTK_LABEL(sh->sm_all_lbl), "◂  Back to All Programs");
        bool present[27] = { false };
        for (int i = 0; i < sh->app_count; i++) {
            if (!sh->apps[i].is_settings) present[app_az_bucket(sh->apps[i].name)] = true;
        }

        GtkWidget *grid = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(grid), 4);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 4);
        gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
        gtk_container_set_border_width(GTK_CONTAINER(grid), 8);

        for (int b = 0; b < 27; b++) {
            char lbuf[2] = { (b == 0) ? '#' : (char)('A' + (b - 1)), 0 };
            GtkWidget *lbtn = gtk_button_new_with_label(lbuf);
            gtk_widget_set_can_focus(lbtn, FALSE);
            gtk_style_context_add_class(gtk_widget_get_style_context(lbtn), "az-tile");
            if (present[b]) {
                gtk_style_context_add_class(gtk_widget_get_style_context(lbtn), "active");
                g_object_set_data(G_OBJECT(lbtn), "az-bucket", GINT_TO_POINTER(b));
                g_signal_connect(lbtn, "clicked", G_CALLBACK(on_az_grid_letter_clicked), sh);
            } else {
                gtk_widget_set_sensitive(lbtn, FALSE);
            }
            gtk_grid_attach(GTK_GRID(grid), lbtn, b % 4, b / 4, 1, 1);
        }
        gtk_box_pack_start(GTK_BOX(sh->sm_list_box), grid, TRUE, TRUE, 4);
    } else if (sh->sm_view == SM_VIEW_ALL_AZ) {
        gtk_label_set_text(GTK_LABEL(sh->sm_all_lbl), "◂  Back");
        int last_bucket = -1;
        int total = 0;
        for (int i = 0; i < sh->app_count; i++) {
            AppEntry *a = &sh->apps[i];
            if (a->is_settings) continue;
            int b = app_az_bucket(a->name);
            if (b != last_bucket) {
                char lbuf[2] = { (b == 0) ? '#' : (char)('A' + (b - 1)), 0 };
                GtkWidget *hbtn = gtk_button_new_with_label(lbuf);
                gtk_button_set_relief(GTK_BUTTON(hbtn), GTK_RELIEF_NONE);
                gtk_widget_set_can_focus(hbtn, FALSE);
                gtk_widget_set_halign(hbtn, GTK_ALIGN_START);
                gtk_style_context_add_class(gtk_widget_get_style_context(hbtn), "az-hdr-btn");
                g_signal_connect(hbtn, "clicked", G_CALLBACK(on_az_header_clicked), sh);
                gtk_box_pack_start(GTK_BOX(sh->sm_list_box), hbtn, FALSE, FALSE, 2);
                sh->az_letter_headers[b] = hbtn;
                last_bucket = b;
            }
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), make_app_row(sh, a), FALSE, FALSE, 0);
            total++;
        }
        if (total == 0) {
            GtkWidget *none = gtk_label_new("No applications installed.");
            gtk_style_context_add_class(gtk_widget_get_style_context(none), "sm-muted");
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), none, FALSE, FALSE, 8);
        }
    } else {
        gtk_label_set_text(GTK_LABEL(sh->sm_all_lbl), "▸  All Programs");

        int rec_shown = 0;
        for (int i = 0; i < sh->recent_count && rec_shown < 4; i++) {
            const AppEntry *a = hikmah_find_app_by_id(sh, sh->recents[i].app_id);
            if (!a || a->is_settings) continue;
            if (rec_shown == 0) add_section_lbl(sh, "Recent");
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), make_app_row(sh, a), FALSE, FALSE, 0);
            rec_shown++;
        }
        if (rec_shown == 0) {
            add_section_lbl(sh, "Recent");
            for (int i = 0; i < sh->app_count && rec_shown < 4; i++) {
                if (sh->apps[i].is_settings) continue;
                gtk_box_pack_start(GTK_BOX(sh->sm_list_box), make_app_row(sh, &sh->apps[i]), FALSE, FALSE, 0);
                rec_shown++;
            }
        }

        add_divider(sh);
        add_section_lbl(sh, "Pinned");

        int p_shown = 0;
        for (int i = 0; i < sh->sm_pin_count; i++) {
            const AppEntry *a = hikmah_find_app_by_id(sh, sh->sm_pins[i]);
            if (!a) continue;
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), make_app_row(sh, a), FALSE, FALSE, 0);
            p_shown++;
        }
        if (p_shown == 0) {
            GtkWidget *np = gtk_label_new("Right-click any app to Pin here");
            gtk_label_set_xalign(GTK_LABEL(np), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(np), "sm-muted");
            gtk_box_pack_start(GTK_BOX(sh->sm_list_box), np, FALSE, FALSE, 4);
        }
    }

    gtk_widget_show_all(sh->sm_list_box);
    sm_apply_kb_highlight(sh);
}

/* ==================== SEARCH, FULL TAB/ARROW NAVIGATION & SAFE DEACTIVATE ==================== */
static void sm_update_search_placeholder(HikmahShell *sh) {
    if (!sh->sm_search_ph_lbl || !sh->sm_search_entry) return;
    const char *q = gtk_entry_get_text(GTK_ENTRY(sh->sm_search_entry));
    if (q && q[0] != '\0') gtk_widget_hide(sh->sm_search_ph_lbl);
    else gtk_widget_show(sh->sm_search_ph_lbl);
}

static void on_sm_search_changed(GtkEntry *e, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *q = gtk_entry_get_text(e);
    sm_update_search_placeholder(sh);
    if (q && q[0] != '\0') {
        sh->sm_view = SM_VIEW_SEARCH;
    } else {
        if (sh->sm_view == SM_VIEW_SEARCH) {
            sh->sm_view = SM_VIEW_DEFAULT;
            sh->sm_kb_zone = KB_ZONE_SEARCH;
        }
        /* Release cursor cleanly when emptied so placeholder shines without blinking bar */
        if (sh->menu_win) gtk_window_set_focus(GTK_WINDOW(sh->menu_win), NULL);
    }
    render_sm_view(sh);
}

static void on_sm_all_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->sm_view == SM_VIEW_SEARCH) {
        gtk_entry_set_text(GTK_ENTRY(sh->sm_search_entry), "");
        sh->sm_view = SM_VIEW_DEFAULT;
    } else if (sh->sm_view == SM_VIEW_AZ_GRID) {
        sh->sm_view = SM_VIEW_ALL_AZ;
    } else if (sh->sm_view == SM_VIEW_ALL_AZ) {
        sh->sm_view = SM_VIEW_DEFAULT;
    } else {
        sh->sm_view = SM_VIEW_ALL_AZ;
    }
    sh->sm_kb_zone = KB_ZONE_APPLIST;
    sh->sm_sel_idx = 0;
    render_sm_view(sh);
    if (sh->menu_win) gtk_window_set_focus(GTK_WINDOW(sh->menu_win), NULL);
}

static void sm_activate_current_kb_item(HikmahShell *sh) {
    if (sh->sm_kb_zone == KB_ZONE_ALL_BTN && sh->sm_all_btn) {
        gtk_button_clicked(GTK_BUTTON(sh->sm_all_btn));
        return;
    }
    if (sh->sm_kb_zone == KB_ZONE_RIGHT_PANE && sh->sm_right_idx >= 0 && sh->sm_right_idx < sh->sm_right_count) {
        gtk_button_clicked(GTK_BUTTON(sh->sm_right_items[sh->sm_right_idx]));
        return;
    }
    if (sh->sm_kb_zone == KB_ZONE_SHUTDOWN && sh->sm_sd_main_btn) {
        gtk_button_clicked(GTK_BUTTON(sh->sm_sd_main_btn));
        return;
    }
    if (sh->sm_kb_zone == KB_ZONE_POWER_ARROW && sh->sm_sd_arr_btn) {
        gtk_button_clicked(GTK_BUTTON(sh->sm_sd_arr_btn));
        return;
    }
    if (sh->sm_row_count > 0) {
        int idx = (sh->sm_sel_idx >= 0 && sh->sm_sel_idx < sh->sm_row_count) ? sh->sm_sel_idx : 0;
        GtkWidget *row_w = sh->sm_rows[idx];
        if (row_w) {
            const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(row_w), "app-exec");
            if (exec_cmd && exec_cmd[0]) {
                const char *app_id = (const char *)g_object_get_data(G_OBJECT(row_w), "app-id");
                launch_app_entry(sh, app_id, exec_cmd);
                return;
            }
            const char *fpath = (const char *)g_object_get_data(G_OBJECT(row_w), "file-path");
            if (fpath && fpath[0]) {
                on_sm_file_click(row_w, sh);
                return;
            }
        }
    }
}

static gboolean on_sm_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;

    if (ev->keyval == GDK_KEY_Super_L || ev->keyval == GDK_KEY_Super_R) {
        hikmah_startmenu_hide(sh);
        return TRUE;
    }

    if (ev->keyval == GDK_KEY_Escape) {
        const char *q = gtk_entry_get_text(GTK_ENTRY(sh->sm_search_entry));
        if ((q && q[0]) || sh->sm_view != SM_VIEW_DEFAULT) {
            gtk_entry_set_text(GTK_ENTRY(sh->sm_search_entry), "");
            sh->sm_view = SM_VIEW_DEFAULT;
            sh->sm_kb_zone = KB_ZONE_SEARCH;
            render_sm_view(sh);
            return TRUE;
        }
        hikmah_startmenu_hide(sh);
        return TRUE;
    }

    /* TAB / SHIFT+TAB: Cycle cleanly across ALL Start Menu zones! */
    if (ev->keyval == GDK_KEY_Tab || ev->keyval == GDK_KEY_ISO_Left_Tab) {
        bool rev = (ev->keyval == GDK_KEY_ISO_Left_Tab) || ((ev->state & GDK_SHIFT_MASK) != 0);
        int z = sh->sm_kb_zone;
        for (int tries = 0; tries < 6; tries++) {
            z = rev ? ((z + 5) % 6) : ((z + 1) % 6);
            if (z == KB_ZONE_APPLIST && sh->sm_row_count <= 0) continue;
            if (z == KB_ZONE_RIGHT_PANE && sh->sm_right_count <= 0) continue;
            break;
        }
        sh->sm_kb_zone = z;
        if (z == KB_ZONE_APPLIST && sh->sm_sel_idx < 0) sh->sm_sel_idx = 0;
        if (z == KB_ZONE_RIGHT_PANE && sh->sm_right_idx < 0) sh->sm_right_idx = 0;
        sm_apply_kb_highlight(sh);
        return TRUE;
    }

    /* UP / DOWN ARROWS: Smooth step navigation within Left Pane OR Right Pane */
    if (ev->keyval == GDK_KEY_Down) {
        if (sh->sm_kb_zone == KB_ZONE_SEARCH) {
            if (sh->sm_row_count > 0) { sh->sm_kb_zone = KB_ZONE_APPLIST; sh->sm_sel_idx = 0; }
            else { sh->sm_kb_zone = KB_ZONE_ALL_BTN; }
        } else if (sh->sm_kb_zone == KB_ZONE_APPLIST) {
            if (sh->sm_sel_idx + 1 < sh->sm_row_count) sh->sm_sel_idx++;
            else sh->sm_kb_zone = KB_ZONE_ALL_BTN;
        } else if (sh->sm_kb_zone == KB_ZONE_ALL_BTN) {
            if (sh->sm_row_count > 0) { sh->sm_kb_zone = KB_ZONE_APPLIST; sh->sm_sel_idx = 0; }
        } else if (sh->sm_kb_zone == KB_ZONE_RIGHT_PANE) {
            if (sh->sm_right_idx + 1 < sh->sm_right_count) sh->sm_right_idx++;
            else sh->sm_kb_zone = KB_ZONE_SHUTDOWN;
        } else if (sh->sm_kb_zone == KB_ZONE_SHUTDOWN || sh->sm_kb_zone == KB_ZONE_POWER_ARROW) {
            sh->sm_kb_zone = KB_ZONE_RIGHT_PANE;
            sh->sm_right_idx = 0;
        }
        sm_apply_kb_highlight(sh);
        return TRUE;
    }

    if (ev->keyval == GDK_KEY_Up) {
        if (sh->sm_kb_zone == KB_ZONE_SEARCH) {
            sh->sm_kb_zone = KB_ZONE_ALL_BTN;
        } else if (sh->sm_kb_zone == KB_ZONE_APPLIST) {
            if (sh->sm_sel_idx > 0) sh->sm_sel_idx--;
            else sh->sm_kb_zone = KB_ZONE_ALL_BTN;
        } else if (sh->sm_kb_zone == KB_ZONE_ALL_BTN) {
            if (sh->sm_row_count > 0) { sh->sm_kb_zone = KB_ZONE_APPLIST; sh->sm_sel_idx = sh->sm_row_count - 1; }
        } else if (sh->sm_kb_zone == KB_ZONE_RIGHT_PANE) {
            if (sh->sm_right_idx > 0) sh->sm_right_idx--;
            else sh->sm_kb_zone = KB_ZONE_SHUTDOWN;
        } else if (sh->sm_kb_zone == KB_ZONE_SHUTDOWN || sh->sm_kb_zone == KB_ZONE_POWER_ARROW) {
            sh->sm_kb_zone = KB_ZONE_RIGHT_PANE;
            sh->sm_right_idx = sh->sm_right_count - 1;
        }
        sm_apply_kb_highlight(sh);
        return TRUE;
    }

    /* LEFT / RIGHT ARROWS (when Search box is empty): Jump between Left Pane, Right Pane & Power Arrow */
    const char *cur_q = gtk_entry_get_text(GTK_ENTRY(sh->sm_search_entry));
    bool q_empty = (!cur_q || !cur_q[0]);
    if (q_empty && ev->keyval == GDK_KEY_Right) {
        if (sh->sm_kb_zone == KB_ZONE_SHUTDOWN) {
            sh->sm_kb_zone = KB_ZONE_POWER_ARROW;
        } else if (sh->sm_kb_zone != KB_ZONE_RIGHT_PANE && sh->sm_kb_zone != KB_ZONE_POWER_ARROW) {
            sh->sm_kb_zone = KB_ZONE_RIGHT_PANE;
            if (sh->sm_right_idx < 0) sh->sm_right_idx = 0;
        }
        sm_apply_kb_highlight(sh);
        return TRUE;
    }
    if (q_empty && ev->keyval == GDK_KEY_Left) {
        if (sh->sm_kb_zone == KB_ZONE_POWER_ARROW) {
            sh->sm_kb_zone = KB_ZONE_SHUTDOWN;
        } else if (sh->sm_kb_zone == KB_ZONE_RIGHT_PANE || sh->sm_kb_zone == KB_ZONE_SHUTDOWN) {
            if (sh->sm_row_count > 0) { sh->sm_kb_zone = KB_ZONE_APPLIST; if (sh->sm_sel_idx < 0) sh->sm_sel_idx = 0; }
            else sh->sm_kb_zone = KB_ZONE_ALL_BTN;
        }
        sm_apply_kb_highlight(sh);
        return TRUE;
    }

    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        sm_activate_current_kb_item(sh);
        return TRUE;
    }

    if (!(ev->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) &&
        ev->keyval >= 0x20 && ev->keyval <= 0x7e) {
        sh->sm_kb_zone = KB_ZONE_SEARCH;
        if (!gtk_widget_has_focus(sh->sm_search_entry)) {
            char ch_buf[2] = { (char)ev->keyval, 0 };
            const char *cur = gtk_entry_get_text(GTK_ENTRY(sh->sm_search_entry));
            gchar *next = g_strdup_printf("%s%s", cur ? cur : "", ch_buf);
            gtk_widget_grab_focus(sh->sm_search_entry);
            gtk_entry_set_text(GTK_ENTRY(sh->sm_search_entry), next);
            gtk_editable_set_position(GTK_EDITABLE(sh->sm_search_entry), -1);
            g_free(next);
            return TRUE;
        }
        return FALSE;
    }

    return FALSE;
}

static gboolean sm_check_inactive_cb(gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    sh->sm_focus_hide_timer = 0;
    if (sh->sm_ctx_open || !sh->menu_win || !gtk_widget_get_visible(sh->menu_win)) return G_SOURCE_REMOVE;
    if ((g_get_monotonic_time() - sh->sm_opened_us) < 300000) return G_SOURCE_REMOVE;

    if (!gtk_window_is_active(GTK_WINDOW(sh->menu_win)) &&
        !gtk_window_has_toplevel_focus(GTK_WINDOW(sh->menu_win))) {
        hikmah_startmenu_hide(sh);
    }
    return G_SOURCE_REMOVE;
}

static void on_sm_notify_is_active(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)obj; (void)pspec;
    HikmahShell *sh = (HikmahShell *)data;
    if (sh->sm_ctx_open || !gtk_widget_get_visible(sh->menu_win)) return;
    if (!gtk_window_is_active(GTK_WINDOW(sh->menu_win))) {
        if (sh->sm_focus_hide_timer) g_source_remove(sh->sm_focus_hide_timer);
        sh->sm_focus_hide_timer = g_timeout_add(110, sm_check_inactive_cb, sh);
    } else if (sh->sm_focus_hide_timer) {
        g_source_remove(sh->sm_focus_hide_timer);
        sh->sm_focus_hide_timer = 0;
    }
}

/* ==================== RIGHT PANE: USER, PLACES, SYSTEM & POWER ==================== */
static void on_sm_user_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_startmenu_hide(sh);
    if (access("/usr/bin/hikmah-settings", X_OK) == 0) hikmah_spawn_detached("/usr/bin/hikmah-settings accounts");
    else hikmah_open_user_profile(sh);
}

static void on_sm_place_clicked(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(btn), "place-path");
    const char *cmd  = (const char *)g_object_get_data(G_OBJECT(btn), "place-cmd");
    hikmah_startmenu_hide(sh);
    if (path) hikmah_open_folder(path);
    else if (cmd) hikmah_spawn_detached(cmd);
}

static void on_sm_settings_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_startmenu_hide(sh);
    if (access("/usr/bin/hikmah-settings", X_OK) == 0) hikmah_spawn_detached("/usr/bin/hikmah-settings");
    else hikmah_open_taskbar_settings(sh);
}

static void on_sm_power_action(GtkWidget *w, gpointer data) {
    const char *act = (const char *)g_object_get_data(G_OBJECT(w), "pwr-act");
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_startmenu_hide(sh);
    if (!act) return;
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "/usr/bin/hikmah-power %s", act);
    hikmah_spawn_detached(cmd);
}

static void on_sm_power_arrow(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    GtkWidget *menu = gtk_menu_new();
    const char *items[7][2] = {
        { "Switch user", "logout"   },
        { "Log off",     "logout"   },
        { "Lock",        "lock"     },
        { "---",         NULL       },
        { "Restart",     "reboot"   },
        { "Sleep",       "sleep"    },
        { "Shut down",   "poweroff" }
    };
    for (int i = 0; i < 7; i++) {
        if (strcmp(items[i][0], "---") == 0) {
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
            continue;
        }
        GtkWidget *mi = gtk_menu_item_new_with_label(items[i][0]);
        g_object_set_data(G_OBJECT(mi), "pwr-act", (gpointer)items[i][1]);
        g_signal_connect(mi, "activate", G_CALLBACK(on_sm_power_action), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    }
    sh->sm_ctx_open = true;
    g_signal_connect(menu, "deactivate", G_CALLBACK(on_sm_ctx_deactivate), sh);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu), btn, GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

static void register_right_item(HikmahShell *sh, GtkWidget *btn) {
    if (sh->sm_right_count < 24) sh->sm_right_items[sh->sm_right_count++] = btn;
}

static GtkWidget *make_place_btn(HikmahShell *sh, const char *label, const char *path, const char *cmd) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "sm-place-btn");
    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_container_add(GTK_CONTAINER(btn), lbl);
    if (path) g_object_set_data_full(G_OBJECT(btn), "place-path", g_strdup(path), g_free);
    if (cmd)  g_object_set_data_full(G_OBJECT(btn), "place-cmd",  g_strdup(cmd),  g_free);
    g_signal_connect(btn, "clicked", G_CALLBACK(on_sm_place_clicked), sh);
    register_right_item(sh, btn);
    return btn;
}

void hikmah_startmenu_init(HikmahShell *sh) {
    load_sm_pins(sh);
    load_recents(sh);
    sh->sm_right_count = 0;

    sh->menu_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->menu_win, "hikmah-start-menu");
    gtk_window_set_decorated(GTK_WINDOW(sh->menu_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->menu_win), GDK_WINDOW_TYPE_HINT_NORMAL);
    gtk_window_set_gravity(GTK_WINDOW(sh->menu_win), GDK_GRAVITY_NORTH_WEST);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->menu_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->menu_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->menu_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->menu_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->menu_win));

    g_signal_connect(sh->menu_win, "notify::is-active", G_CALLBACK(on_sm_notify_is_active), sh);
    g_signal_connect(sh->menu_win, "key-press-event",   G_CALLBACK(on_sm_key_press), sh);
    g_signal_connect(sh->menu_win, "size-allocate",     G_CALLBACK(on_sm_size_allocate), sh);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(outer), 7);
    gtk_container_add(GTK_CONTAINER(sh->menu_win), outer);

    /* ---- LEFT PANE ---- */
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(left, "sm-left-pane");
    gtk_widget_set_size_request(left, 248, -1);
    gtk_box_pack_start(GTK_BOX(outer), left, TRUE, TRUE, 0);

    sh->sm_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sh->sm_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    sh->sm_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_container_add(GTK_CONTAINER(sh->sm_scroll), sh->sm_list_box);
    gtk_box_pack_start(GTK_BOX(left), sh->sm_scroll, TRUE, TRUE, 3);

    sh->sm_all_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(sh->sm_all_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(sh->sm_all_btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->sm_all_btn), "sm-all-btn");
    sh->sm_all_lbl = gtk_label_new("▸  All Programs");
    gtk_label_set_xalign(GTK_LABEL(sh->sm_all_lbl), 0.0f);
    gtk_container_add(GTK_CONTAINER(sh->sm_all_btn), sh->sm_all_lbl);
    g_signal_connect(sh->sm_all_btn, "clicked", G_CALLBACK(on_sm_all_clicked), sh);
    gtk_box_pack_start(GTK_BOX(left), sh->sm_all_btn, FALSE, FALSE, 0);

    GtkWidget *srch_sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(srch_sep), "sm-sep");
    gtk_box_pack_start(GTK_BOX(left), srch_sep, FALSE, FALSE, 0);

    GtkWidget *srch_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(srch_wrap, "sm-search-wrap");
    GtkWidget *srch_ov = gtk_overlay_new();
    sh->sm_search_entry = gtk_entry_new();
    gtk_widget_set_name(sh->sm_search_entry, "sm-search");
    g_signal_connect(sh->sm_search_entry, "changed",         G_CALLBACK(on_sm_search_changed), sh);
    g_signal_connect(sh->sm_search_entry, "key-press-event", G_CALLBACK(on_sm_key_press), sh);
    gtk_container_add(GTK_CONTAINER(srch_ov), sh->sm_search_entry);

    sh->sm_search_ph_lbl = gtk_label_new("Search programs and files...");
    gtk_widget_set_name(sh->sm_search_ph_lbl, "sm-search-ph");
    gtk_label_set_xalign(GTK_LABEL(sh->sm_search_ph_lbl), 0.0f);
    gtk_widget_set_halign(sh->sm_search_ph_lbl, GTK_ALIGN_START);
    gtk_widget_set_valign(sh->sm_search_ph_lbl, GTK_ALIGN_CENTER);
    gtk_overlay_add_overlay(GTK_OVERLAY(srch_ov), sh->sm_search_ph_lbl);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(srch_ov), sh->sm_search_ph_lbl, TRUE);

    gtk_box_pack_start(GTK_BOX(srch_wrap), srch_ov, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(left), srch_wrap, FALSE, FALSE, 0);

    /* ---- RIGHT PANE ---- */
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(right, 166, -1);
    gtk_box_pack_end(GTK_BOX(outer), right, FALSE, FALSE, 0);

    GtkWidget *ubtn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(ubtn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(ubtn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(ubtn), "sm-user-btn");
    GtkWidget *ucard = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    char init_c[2] = { (char)toupper((unsigned char)sh->user_name[0]), 0 };
    GtkWidget *av = gtk_label_new(init_c);
    gtk_widget_set_name(av, "sm-user-avatar");
    GtkWidget *ucol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_valign(ucol, GTK_ALIGN_CENTER);
    GtkWidget *ulbl = gtk_label_new(sh->user_name);
    gtk_label_set_xalign(GTK_LABEL(ulbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(ulbl), "sm-user-name");
    GtkWidget *usub = gtk_label_new(sh->os_pretty[0] ? sh->os_pretty : "Hikmah Shell");
    gtk_label_set_xalign(GTK_LABEL(usub), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(usub), "sm-user-sub");
    gtk_box_pack_start(GTK_BOX(ucol), ulbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ucol), usub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ucard), av, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ucard), ucol, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(ubtn), ucard);
    g_signal_connect(ubtn, "clicked", G_CALLBACK(on_sm_user_clicked), sh);
    register_right_item(sh, ubtn);
    gtk_box_pack_start(GTK_BOX(right), ubtn, FALSE, FALSE, 1);

    GtkWidget *sep0 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep0), "sm-right-sep");
    gtk_box_pack_start(GTK_BOX(right), sep0, FALSE, FALSE, 2);

    char p_doc[600], p_pic[600], p_mus[600], p_dl[600], p_vid[600];
    snprintf(p_doc, sizeof(p_doc), "%s/Documents", sh->home_dir);
    snprintf(p_pic, sizeof(p_pic), "%s/Pictures",  sh->home_dir);
    snprintf(p_mus, sizeof(p_mus), "%s/Music",     sh->home_dir);
    snprintf(p_dl,  sizeof(p_dl),  "%s/Downloads", sh->home_dir);
    snprintf(p_vid, sizeof(p_vid), "%s/Videos",    sh->home_dir);

    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Documents", p_doc, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Pictures",  p_pic, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Music",     p_mus, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Downloads", p_dl,  NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Videos",    p_vid, NULL), FALSE, FALSE, 0);

    GtkWidget *sep1 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep1), "sm-right-sep");
    gtk_box_pack_start(GTK_BOX(right), sep1, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "File Manager", NULL, "/usr/bin/thunar"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Recycle Bin",  NULL, "/usr/bin/thunar trash:///"), FALSE, FALSE, 0);

    GtkWidget *set_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(set_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(set_btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(set_btn), "sm-place-btn");
    GtkWidget *set_lbl = gtk_label_new("Settings");
    gtk_label_set_xalign(GTK_LABEL(set_lbl), 0.0f);
    gtk_container_add(GTK_CONTAINER(set_btn), set_lbl);
    g_signal_connect(set_btn, "clicked", G_CALLBACK(on_sm_settings_clicked), sh);
    register_right_item(sh, set_btn);
    gtk_box_pack_start(GTK_BOX(right), set_btn, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Devices & Printers", NULL, "xfdesktop-settings"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Startup Apps",       NULL, "xfce4-session-settings"), FALSE, FALSE, 0);
    const char *help_cmd = (access("/usr/bin/markaz", X_OK) == 0)
        ? "/usr/bin/markaz -T 'Hikmah Help' -e 'neofetch; echo \"Press Enter to close...\"; read'"
        : "x-terminal-emulator -e sh -c 'uname -a; lsb_release -a 2>/dev/null || cat /etc/os-release; echo; read -p \"Press Enter...\" _'";
    gtk_box_pack_start(GTK_BOX(right), make_place_btn(sh, "Help & Support",     NULL, help_cmd), FALSE, FALSE, 0);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(right), spacer, TRUE, TRUE, 0);

    GtkWidget *sd_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    sh->sm_sd_main_btn = gtk_button_new_with_label("Shut down");
    sh->sm_sd_arr_btn  = gtk_button_new_with_label("▸");
    gtk_widget_set_can_focus(sh->sm_sd_main_btn, FALSE);
    gtk_widget_set_can_focus(sh->sm_sd_arr_btn,  FALSE);
    gtk_widget_set_hexpand(sh->sm_sd_main_btn, TRUE);
    gtk_widget_set_size_request(sh->sm_sd_arr_btn, 26, 28);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->sm_sd_main_btn), "sd-main");
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->sm_sd_arr_btn),  "sd-arrow");
    g_object_set_data(G_OBJECT(sh->sm_sd_main_btn), "pwr-act", (gpointer)"poweroff");
    g_signal_connect(sh->sm_sd_main_btn, "clicked", G_CALLBACK(on_sm_power_action), sh);
    g_signal_connect(sh->sm_sd_arr_btn,  "clicked", G_CALLBACK(on_sm_power_arrow),  sh);
    gtk_box_pack_start(GTK_BOX(sd_box), sh->sm_sd_main_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(sd_box), sh->sm_sd_arr_btn,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right), sd_box, FALSE, FALSE, 0);
}

void hikmah_startmenu_toggle(HikmahShell *sh) {
    if (gtk_widget_get_visible(sh->menu_win)) {
        hikmah_startmenu_hide(sh);
        return;
    }
    if ((g_get_monotonic_time() - sh->last_menu_close_us) < 220000) return;

    hikmah_hide_popups_except(sh, "start");
    hikmah_load_applications(sh);
    load_sm_pins(sh);
    load_recents(sh);

    sh->sm_view = SM_VIEW_DEFAULT;
    sh->sm_kb_zone = KB_ZONE_SEARCH;
    sh->sm_sel_idx = -1;
    sh->sm_right_idx = 0;
    sh->sm_opened_us = g_get_monotonic_time();

    gtk_entry_set_text(GTK_ENTRY(sh->sm_search_entry), "");
    render_sm_view(sh);

    int bh = hikmah_effective_bar_h(sh);
    int mw = 436;
    int mh = 474;
    if (mh > sh->mon_h - bh - 12) mh = sh->mon_h - bh - 12;

    sh->sm_last_placed_w = 0;
    sh->sm_last_placed_h = 0;
    gtk_widget_set_size_request(sh->menu_win, mw, mh);
    gtk_window_resize(GTK_WINDOW(sh->menu_win), mw, mh);
    place_start_menu_flush(sh, mh);
    gtk_widget_show_all(sh->menu_win);
    sm_update_search_placeholder(sh);
    force_x11_focus_menu(sh);
    g_idle_add(sm_post_show_place_idle, sh);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->start_btn), "active");
}
