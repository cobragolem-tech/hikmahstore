/*
 * Hikmah Start Menu — Hard-Boxed Solid Light/Dark Module (Step 4A)
 * Synced with Hikmah Taskbar pins & Light/Dark theme.
 */

#include "hikmah-taskbar.h"

void hikmah_startmenu_hide(HikmahShell *sh) {
    if (sh->menu_win && gtk_widget_get_visible(sh->menu_win)) {
        gtk_widget_hide(sh->menu_win);
        sh->last_menu_close_us = g_get_monotonic_time();
    }
    if (sh->start_btn) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(sh->start_btn), "active");
    }
}

static void on_sm_app_click(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(btn), "app-exec");
    hikmah_startmenu_hide(sh);
    if (exec_cmd) hikmah_spawn_detached(exec_cmd);
}

static void on_sm_ctx_open(GtkWidget *m, gpointer data) {
    (void)m;
    const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(m), "app-exec");
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_startmenu_hide(sh);
    if (exec_cmd) hikmah_spawn_detached(exec_cmd);
}

static void on_sm_ctx_pin_tb(GtkWidget *m, gpointer data) {
    const char *app_id = (const char *)g_object_get_data(G_OBJECT(m), "app-id");
    HikmahShell *sh = (HikmahShell *)data;
    if (app_id) hikmah_toggle_taskbar_pin(sh, app_id);
}

static gboolean on_sm_app_rclick(GtkWidget *btn, GdkEventButton *ev, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->button != 3) return FALSE;

    const char *app_id   = (const char *)g_object_get_data(G_OBJECT(btn), "app-id");
    const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(btn), "app-exec");
    if (!app_id) return FALSE;

    GtkWidget *menu = gtk_menu_new();
    GtkWidget *mi_open = gtk_menu_item_new_with_label("Open");
    g_object_set_data_full(G_OBJECT(mi_open), "app-exec", g_strdup(exec_cmd ? exec_cmd : ""), g_free);
    g_signal_connect(mi_open, "activate", G_CALLBACK(on_sm_ctx_open), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_open);

    bool pinned = hikmah_is_taskbar_pinned(sh, app_id);
    GtkWidget *mi_pin = gtk_menu_item_new_with_label(pinned ? "Unpin from Taskbar" : "Pin to Taskbar");
    g_object_set_data_full(G_OBJECT(mi_pin), "app-id", g_strdup(app_id), g_free);
    g_signal_connect(mi_pin, "activate", G_CALLBACK(on_sm_ctx_pin_tb), sh);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi_pin);

    sh->power_menu_open = TRUE;
    g_signal_connect_swapped(menu, "deactivate", G_CALLBACK(gtk_widget_destroy), menu);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
    sh->power_menu_open = FALSE;
    return TRUE;
}

static void populate_sm_list(HikmahShell *sh, const char *filter) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(sh->sm_list_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    bool has_filter = (filter && filter[0] != '\0');
    int added = 0;

    for (int i = 0; i < sh->app_count; i++) {
        AppEntry *a = &sh->apps[i];
        if (a->is_settings && !has_filter) continue;
        if (has_filter && !strcasestr(a->name, filter) && !strcasestr(a->id, filter)) continue;
        if (!has_filter && !sh->showing_all_programs && added >= 10) break;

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

        g_object_set_data_full(G_OBJECT(btn), "app-id",   g_strdup(a->id),   g_free);
        g_object_set_data_full(G_OBJECT(btn), "app-exec", g_strdup(a->exec), g_free);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_sm_app_click), sh);
        g_signal_connect(btn, "button-press-event", G_CALLBACK(on_sm_app_rclick), sh);
        gtk_box_pack_start(GTK_BOX(sh->sm_list_box), btn, FALSE, FALSE, 0);
        added++;
    }

    if (added == 0) {
        GtkWidget *lbl = gtk_label_new("No matching programs.");
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_box_pack_start(GTK_BOX(sh->sm_list_box), lbl, FALSE, FALSE, 8);
    }
    gtk_widget_show_all(sh->sm_list_box);
}

static void on_sm_search(GtkEntry *e, gpointer data) {
    populate_sm_list((HikmahShell *)data, gtk_entry_get_text(e));
}

static void on_sm_all_toggle(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahShell *sh = (HikmahShell *)data;
    sh->showing_all_programs = !sh->showing_all_programs;
    gtk_label_set_text(GTK_LABEL(sh->sm_all_lbl),
        sh->showing_all_programs ? "◂  Back" : "▸  All Programs");
    gtk_entry_set_text(GTK_ENTRY(sh->sm_search_entry), "");
    populate_sm_list(sh, "");
}

static void on_sm_place(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(btn), "place-path");
    const char *cmd  = (const char *)g_object_get_data(G_OBJECT(btn), "place-cmd");
    hikmah_startmenu_hide(sh);
    if (path) hikmah_open_folder(path);
    else if (cmd) hikmah_spawn_detached(cmd);
}

static void on_sm_settings(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_startmenu_hide(sh);
    hikmah_open_taskbar_settings(sh);
}

static void on_sm_power(GtkWidget *w, gpointer data) {
    const char *action = (const char *)g_object_get_data(G_OBJECT(w), "pwr-act");
    HikmahShell *sh = (HikmahShell *)data;
    hikmah_startmenu_hide(sh);
    if (action) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "/usr/bin/hikmah-power %s", action);
        hikmah_spawn_detached(cmd);
    }
}

static void on_pwr_menu_done(GtkWidget *m, gpointer data) {
    (void)m;
    ((HikmahShell *)data)->power_menu_open = FALSE;
}

static void on_sm_power_arrow(GtkWidget *btn, gpointer data) {
    HikmahShell *sh = (HikmahShell *)data;
    GtkWidget *menu = gtk_menu_new();
    const char *items[4][2] = {
        { "Restart",   "reboot" },
        { "Log off",   "logout" },
        { "Shut down", "poweroff" },
        { NULL, NULL }
    };
    for (int i = 0; items[i][0]; i++) {
        GtkWidget *mi = gtk_menu_item_new_with_label(items[i][0]);
        g_object_set_data(G_OBJECT(mi), "pwr-act", (gpointer)items[i][1]);
        g_signal_connect(mi, "activate", G_CALLBACK(on_sm_power), sh);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    }
    sh->power_menu_open = TRUE;
    g_signal_connect(menu, "deactivate", G_CALLBACK(on_pwr_menu_done), sh);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_widget(GTK_MENU(menu), btn, GDK_GRAVITY_NORTH_WEST, GDK_GRAVITY_SOUTH_WEST, NULL);
}

static gboolean on_sm_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer data) {
    (void)w; (void)ev;
    HikmahShell *sh = (HikmahShell *)data;
    if (!sh->power_menu_open) hikmah_startmenu_hide(sh);
    return FALSE;
}

static gboolean on_sm_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    HikmahShell *sh = (HikmahShell *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        hikmah_startmenu_hide(sh);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        GList *ch = gtk_container_get_children(GTK_CONTAINER(sh->sm_list_box));
        if (ch) {
            const char *exec_cmd = (const char *)g_object_get_data(G_OBJECT(ch->data), "app-exec");
            if (exec_cmd) {
                hikmah_startmenu_hide(sh);
                hikmah_spawn_detached(exec_cmd);
            }
            g_list_free(ch);
        }
        return TRUE;
    }
    return FALSE;
}

static GtkWidget *make_place_item(HikmahShell *sh, const char *label, const char *path, const char *cmd) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "sm-place-btn");
    GtkWidget *lbl = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_container_add(GTK_CONTAINER(btn), lbl);
    if (path) g_object_set_data_full(G_OBJECT(btn), "place-path", g_strdup(path), g_free);
    if (cmd)  g_object_set_data_full(G_OBJECT(btn), "place-cmd",  g_strdup(cmd),  g_free);
    g_signal_connect(btn, "clicked", G_CALLBACK(on_sm_place), sh);
    return btn;
}

void hikmah_startmenu_init(HikmahShell *sh) {
    sh->menu_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(sh->menu_win, "hikmah-start-menu");
    gtk_window_set_decorated(GTK_WINDOW(sh->menu_win), FALSE);
    gtk_window_set_type_hint(GTK_WINDOW(sh->menu_win), GDK_WINDOW_TYPE_HINT_DIALOG);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(sh->menu_win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(sh->menu_win), TRUE);
    gtk_window_set_keep_above(GTK_WINDOW(sh->menu_win), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(sh->menu_win), FALSE);
    gtk_window_stick(GTK_WINDOW(sh->menu_win));

    g_signal_connect(sh->menu_win, "focus-out-event", G_CALLBACK(on_sm_focus_out), sh);
    g_signal_connect(sh->menu_win, "key-press-event", G_CALLBACK(on_sm_key), sh);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_container_add(GTK_CONTAINER(sh->menu_win), outer);

    /* Left Pane (Boxed Programs + All Programs + Search) */
    GtkWidget *left = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(left, "sm-left-pane");
    gtk_widget_set_size_request(left, 254, -1);
    gtk_box_pack_start(GTK_BOX(outer), left, TRUE, TRUE, 0);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    sh->sm_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_container_add(GTK_CONTAINER(scroll), sh->sm_list_box);
    gtk_box_pack_start(GTK_BOX(left), scroll, TRUE, TRUE, 4);

    GtkWidget *all_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(all_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(all_btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(all_btn), "sm-all-btn");
    sh->sm_all_lbl = gtk_label_new("▸  All Programs");
    gtk_label_set_xalign(GTK_LABEL(sh->sm_all_lbl), 0.0f);
    gtk_container_add(GTK_CONTAINER(all_btn), sh->sm_all_lbl);
    g_signal_connect(all_btn, "clicked", G_CALLBACK(on_sm_all_toggle), sh);
    gtk_box_pack_start(GTK_BOX(left), all_btn, FALSE, FALSE, 0);

    GtkWidget *srch_sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(srch_sep), "sm-sep");
    gtk_box_pack_start(GTK_BOX(left), srch_sep, FALSE, FALSE, 0);

    GtkWidget *srch_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(srch_wrap, "sm-search-wrap");
    sh->sm_search_entry = gtk_entry_new();
    gtk_widget_set_name(sh->sm_search_entry, "sm-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(sh->sm_search_entry), "Search programs and files");
    g_signal_connect(sh->sm_search_entry, "changed", G_CALLBACK(on_sm_search), sh);
    gtk_box_pack_start(GTK_BOX(srch_wrap), sh->sm_search_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(left), srch_wrap, FALSE, FALSE, 0);

    /* Right Pane (User + Folders + System + Shut Down) */
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_size_request(right, 158, -1);
    gtk_box_pack_end(GTK_BOX(outer), right, FALSE, FALSE, 0);

    GtkWidget *ucard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_name(ucard, "sm-user-card");
    gtk_widget_set_halign(ucard, GTK_ALIGN_CENTER);
    char init_c[2] = { (char)toupper((unsigned char)sh->user_name[0]), 0 };
    GtkWidget *av = gtk_label_new(init_c);
    gtk_widget_set_name(av, "sm-user-avatar");
    gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
    GtkWidget *ulbl = gtk_label_new(sh->user_name);
    gtk_style_context_add_class(gtk_widget_get_style_context(ulbl), "sm-user-name");
    gtk_box_pack_start(GTK_BOX(ucard), av, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ucard), ulbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), ucard, FALSE, FALSE, 4);

    char p_doc[600], p_pic[600], p_mus[600], p_dl[600], p_vid[600];
    snprintf(p_doc, sizeof(p_doc), "%s/Documents", sh->home_dir);
    snprintf(p_pic, sizeof(p_pic), "%s/Pictures",  sh->home_dir);
    snprintf(p_mus, sizeof(p_mus), "%s/Music",     sh->home_dir);
    snprintf(p_dl,  sizeof(p_dl),  "%s/Downloads", sh->home_dir);
    snprintf(p_vid, sizeof(p_vid), "%s/Videos",    sh->home_dir);

    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Documents", p_doc, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Pictures",  p_pic, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Music",     p_mus, NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Downloads", p_dl,  NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Videos",    p_vid, NULL), FALSE, FALSE, 0);

    GtkWidget *sep1 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep1), "sm-sep");
    gtk_box_pack_start(GTK_BOX(right), sep1, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "File Manager", NULL, "/usr/bin/thunar"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Recycle Bin",  NULL, "/usr/bin/thunar trash:///"), FALSE, FALSE, 0);

    GtkWidget *set_btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(set_btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(set_btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(set_btn), "sm-place-btn");
    GtkWidget *set_lbl = gtk_label_new("Settings");
    gtk_label_set_xalign(GTK_LABEL(set_lbl), 0.0f);
    gtk_container_add(GTK_CONTAINER(set_btn), set_lbl);
    g_signal_connect(set_btn, "clicked", G_CALLBACK(on_sm_settings), sh);
    gtk_box_pack_start(GTK_BOX(right), set_btn, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(right), make_place_item(sh, "Markaz Terminal", NULL, "/usr/bin/markaz"), FALSE, FALSE, 0);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(right), spacer, TRUE, TRUE, 0);

    GtkWidget *sd_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *sd_main = gtk_button_new_with_label("Shut down");
    GtkWidget *sd_arr  = gtk_button_new_with_label("▸");
    gtk_widget_set_can_focus(sd_main, FALSE);
    gtk_widget_set_can_focus(sd_arr, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(sd_main), "sd-main");
    gtk_style_context_add_class(gtk_widget_get_style_context(sd_arr),  "sd-arrow");
    g_object_set_data(G_OBJECT(sd_main), "pwr-act", (gpointer)"poweroff");
    g_signal_connect(sd_main, "clicked", G_CALLBACK(on_sm_power), sh);
    g_signal_connect(sd_arr,  "clicked", G_CALLBACK(on_sm_power_arrow), sh);
    gtk_box_pack_start(GTK_BOX(sd_box), sd_main, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(sd_box), sd_arr,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right), sd_box, FALSE, FALSE, 4);
}

void hikmah_startmenu_toggle(HikmahShell *sh) {
    if (gtk_widget_get_visible(sh->menu_win)) {
        hikmah_startmenu_hide(sh);
        return;
    }
    if ((g_get_monotonic_time() - sh->last_menu_close_us) < 220000) return;

    hikmah_hide_popups_except(sh, "start");
    hikmah_load_applications(sh);
    sh->showing_all_programs = FALSE;
    gtk_label_set_text(GTK_LABEL(sh->sm_all_lbl), "▸  All Programs");
    gtk_entry_set_text(GTK_ENTRY(sh->sm_search_entry), "");
    populate_sm_list(sh, "");

    int mw = 430;
    int mh = 500;
    if (mh > sh->mon_h - sh->bar_h - 12) mh = sh->mon_h - sh->bar_h - 12;

    /* Flush to bottom-left corner touching taskbar & left edge (zero gap!) */
    gtk_widget_set_size_request(sh->menu_win, mw, mh);
    gtk_window_resize(GTK_WINDOW(sh->menu_win), mw, mh);
    gtk_window_move(GTK_WINDOW(sh->menu_win), sh->mon_x, sh->mon_y + sh->mon_h - sh->bar_h - mh);
    gtk_widget_show_all(sh->menu_win);
    gtk_window_present(GTK_WINDOW(sh->menu_win));
    gtk_widget_grab_focus(sh->sm_search_entry);
    gtk_style_context_add_class(gtk_widget_get_style_context(sh->start_btn), "active");
}
