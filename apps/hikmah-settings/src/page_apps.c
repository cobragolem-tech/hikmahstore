/*
 * Hikmah Settings — Applications Manager Page (NEW in v1.1.0):
 *   - Scans all installed GUI applications (.desktop in /usr/share/applications & ~/.local/share/applications)
 *   - Click any app to inspect full App Info (Name, Description, Package, Version, Command, Desktop Path)
 *   - Actions: Open, Update (via apt), and Uninstall (with safe core-system protection!)
 */

#include "hikmah-settings.h"

static int cmp_gui_apps(const void *a, const void *b) {
    return strcasecmp(((const GuiAppInfo *)a)->name, ((const GuiAppInfo *)b)->name);
}

static bool gui_app_exists(HikmahSettings *hs, const char *id) {
    for (int i = 0; i < hs->gui_app_count; i++) {
        if (strcasecmp(hs->gui_apps[i].id, id) == 0) return true;
    }
    return false;
}

static bool is_core_protected_id(const char *id) {
    const char *core[8] = {
        "hikmah-settings", "hikmah-taskbar", "thunar", "markaz",
        "xfce4-terminal", "xfdesktop", "xfwm4", "hikmah-startmenu"
    };
    for (int i = 0; i < 8; i++) {
        if (strcasecmp(id, core[i]) == 0) return true;
    }
    return false;
}

static void scan_gui_apps_dir(HikmahSettings *hs, const char *dir_path) {
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && hs->gui_app_count < MAX_GUI_APPS) {
        size_t nlen = strlen(de->d_name);
        if (nlen < 9 || strcmp(de->d_name + nlen - 8, ".desktop") != 0) continue;

        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%.360s/%.127s", dir_path, de->d_name);
        FILE *f = fopen(fpath, "r");
        if (!f) continue;

        GuiAppInfo a;
        memset(&a, 0, sizeof(a));
        snprintf(a.id, sizeof(a.id), "%.*s", (int)(nlen - 8), de->d_name);
        snprintf(a.desktop_path, sizeof(a.desktop_path), "%.511s", fpath);
        snprintf(a.icon, sizeof(a.icon), "application-x-executable");

        bool in_entry = false, nodisplay = false, hidden = false, terminal = false;
        char type[32] = "";
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '[') { in_entry = (strcmp(line, "[Desktop Entry]") == 0); continue; }
            if (!in_entry) continue;
            if (strncmp(line, "Type=", 5) == 0) snprintf(type, sizeof(type), "%.31s", line + 5);
            else if (strncmp(line, "Name=", 5) == 0 && !a.name[0]) snprintf(a.name, sizeof(a.name), "%.127s", line + 5);
            else if (strncmp(line, "Comment=", 8) == 0 && !a.comment[0]) snprintf(a.comment, sizeof(a.comment), "%.255s", line + 8);
            else if (strncmp(line, "Exec=", 5) == 0 && !a.exec[0]) snprintf(a.exec, sizeof(a.exec), "%.511s", line + 5);
            else if (strncmp(line, "Icon=", 5) == 0) snprintf(a.icon, sizeof(a.icon), "%.127s", line + 5);
            else if (strncmp(line, "Categories=", 11) == 0) snprintf(a.categories, sizeof(a.categories), "%.159s", line + 11);
            else if (strcmp(line, "NoDisplay=true") == 0) nodisplay = true;
            else if (strcmp(line, "Hidden=true") == 0) hidden = true;
            else if (strcmp(line, "Terminal=true") == 0) terminal = true;
        }
        fclose(f);

        /* Show GUI apps cleanly (skip hidden/XFCE internal dialogs) */
        if (!nodisplay && !hidden && !terminal && strcmp(type, "Application") == 0 &&
            a.name[0] && a.exec[0] && !gui_app_exists(hs, a.id)) {
            if (strstr(a.categories, "X-XFCE-SettingsDialog") != NULL) continue;
            for (char *p = a.exec; *p; p++) {
                if (p[0] == '%' && p[1] != '\0') { p[0] = ' '; p[1] = ' '; p++; }
            }
            a.is_core_protected = is_core_protected_id(a.id);
            hs->gui_apps[hs->gui_app_count++] = a;
        }
    }
    closedir(d);
}

static void resolve_app_pkg_info(GuiAppInfo *a) {
    if (a->pkg_name[0]) return;
    gchar *qp = g_shell_quote(a->desktop_path);
    gchar *cmd = g_strdup_printf("dpkg -S %s 2>/dev/null | head -n1 | cut -d: -f1", qp);
    hs_run_capture(cmd, a->pkg_name, sizeof(a->pkg_name));
    g_free(cmd);
    g_free(qp);

    if (a->pkg_name[0]) {
        gchar *qk = g_shell_quote(a->pkg_name);
        gchar *vcmd = g_strdup_printf("dpkg-query -W -f='${Version}' %s 2>/dev/null || true", qk);
        hs_run_capture(vcmd, a->pkg_ver, sizeof(a->pkg_ver));
        g_free(vcmd);
        g_free(qk);
    } else {
        snprintf(a->pkg_name, sizeof(a->pkg_name), "Local / Custom App");
        snprintf(a->pkg_ver,  sizeof(a->pkg_ver),  "N/A");
    }
}

static void show_app_details(HikmahSettings *hs, int idx) {
    if (idx < 0 || idx >= hs->gui_app_count) return;
    hs->sel_gui_app = idx;
    GuiAppInfo *a = &hs->gui_apps[idx];
    resolve_app_pkg_info(a);

    if (hs->app_det_icon) {
        gtk_image_set_from_icon_name(GTK_IMAGE(hs->app_det_icon), a->icon, GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(hs->app_det_icon), 36);
    }
    if (hs->app_det_name) gtk_label_set_text(GTK_LABEL(hs->app_det_name), a->name);
    if (hs->app_det_desc) gtk_label_set_text(GTK_LABEL(hs->app_det_desc),
        a->comment[0] ? a->comment : "Installed Desktop Application");

    if (hs->app_det_meta) {
        char meta[1024];
        snprintf(meta, sizeof(meta),
            "Package : %s\nVersion : %s\nCommand : %s\nCategory: %s\nDesktop : %s%s",
            a->pkg_name, a->pkg_ver[0] ? a->pkg_ver : "Unknown",
            a->exec, a->categories[0] ? a->categories : "General",
            a->desktop_path,
            a->is_core_protected ? "\nStatus  : Core System App (Uninstall protected)" : "");
        gtk_label_set_text(GTK_LABEL(hs->app_det_meta), meta);
    }

    bool has_deb_pkg = (a->pkg_name[0] && strcmp(a->pkg_name, "Local / Custom App") != 0);
    if (hs->app_btn_open)   gtk_widget_set_sensitive(hs->app_btn_open, TRUE);
    if (hs->app_btn_update) gtk_widget_set_sensitive(hs->app_btn_update, has_deb_pkg ? TRUE : FALSE);
    if (hs->app_btn_remove) gtk_widget_set_sensitive(hs->app_btn_remove, (!a->is_core_protected && has_deb_pkg) ? TRUE : FALSE);
    if (hs->app_det_box) gtk_widget_show_all(hs->app_det_box);
}

static void on_gui_app_row_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (!row) return;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "app-idx")) - 1;
    if (idx >= 0) show_app_details(hs, idx);
}

static void on_app_open_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->sel_gui_app < 0 || hs->sel_gui_app >= hs->gui_app_count) return;
    hs_spawn_bg(hs->gui_apps[hs->sel_gui_app].exec);
}

static void on_app_update_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->sel_gui_app < 0 || hs->sel_gui_app >= hs->gui_app_count) return;
    GuiAppInfo *a = &hs->gui_apps[hs->sel_gui_app];
    if (!a->pkg_name[0] || strcmp(a->pkg_name, "Local / Custom App") == 0) return;

    gchar *qp = g_shell_quote(a->pkg_name);
    gchar *cmd = g_strdup_printf(
        "x-terminal-emulator -e sh -c 'echo \"=== Updating %s ===\"; sudo apt-get update && sudo apt-get install --only-upgrade -y %s; echo; read -p \"Done. Press Enter...\" _'",
        a->pkg_name, qp);
    hs_spawn_bg(cmd);
    g_free(cmd);
    g_free(qp);
}

static void on_app_remove_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->sel_gui_app < 0 || hs->sel_gui_app >= hs->gui_app_count) return;
    GuiAppInfo *a = &hs->gui_apps[hs->sel_gui_app];
    if (a->is_core_protected || !a->pkg_name[0] || strcmp(a->pkg_name, "Local / Custom App") == 0) return;

    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(hs->win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO,
        "Uninstall %s?", a->name);
    g_object_set(G_OBJECT(dlg), "secondary-text",
                 "This will remove the package via APT. You can reinstall it anytime.", NULL);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (resp != GTK_RESPONSE_OK && resp != -8) return; /* GTK_RESPONSE_YES = -8 */

    gchar *qp = g_shell_quote(a->pkg_name);
    gchar *cmd = g_strdup_printf(
        "x-terminal-emulator -e sh -c 'echo \"=== Uninstalling %s ===\"; sudo apt-get remove -y %s; echo; read -p \"Done. Press Enter...\" _'",
        a->pkg_name, qp);
    hs_spawn_bg(cmd);
    g_free(cmd);
    g_free(qp);
}

static void on_apps_filter_changed(GtkEntry *e, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    const char *q = gtk_entry_get_text(e);
    bool empty = (!q || !q[0]);

    GList *rows = gtk_container_get_children(GTK_CONTAINER(hs->apps_list_box));
    for (GList *l = rows; l != NULL; l = l->next) {
        GtkWidget *r = GTK_WIDGET(l->data);
        int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(r), "app-idx")) - 1;
        if (idx < 0 || idx >= hs->gui_app_count) continue;
        GuiAppInfo *a = &hs->gui_apps[idx];
        if (empty || strcasestr(a->name, q) || strcasestr(a->id, q) || strcasestr(a->comment, q))
            gtk_widget_show(r);
        else
            gtk_widget_hide(r);
    }
    g_list_free(rows);
}

void hs_refresh_apps_list(HikmahSettings *hs) {
    if (!hs->apps_list_box) return;
    hs->gui_app_count = 0;
    hs->sel_gui_app = -1;

    scan_gui_apps_dir(hs, "/usr/share/applications");
    char local_dir[640];
    snprintf(local_dir, sizeof(local_dir), "%s/.local/share/applications", hs->home_dir);
    scan_gui_apps_dir(hs, local_dir);
    qsort(hs->gui_apps, (size_t)hs->gui_app_count, sizeof(GuiAppInfo), cmp_gui_apps);

    GList *old = gtk_container_get_children(GTK_CONTAINER(hs->apps_list_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    for (int i = 0; i < hs->gui_app_count; i++) {
        GuiAppInfo *a = &hs->gui_apps[i];
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget *ic  = hs_make_icon(a->icon, 24);
        GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
        GtkWidget *tl  = gtk_label_new(a->name);
        gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-row-title");
        gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
        if (a->comment[0]) {
            GtkWidget *sl = gtk_label_new(a->comment);
            gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(sl), "hs-row-sub");
            gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
        }
        gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
        if (a->is_core_protected) {
            GtkWidget *bdg = gtk_label_new("System");
            gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hs-badge");
            gtk_box_pack_end(GTK_BOX(row), bdg, FALSE, FALSE, 0);
        }

        gtk_container_add(GTK_CONTAINER(hs->apps_list_box), row);
        GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->apps_list_box));
        GtkWidget *lbr = GTK_WIDGET(g_list_last(ch)->data);
        g_list_free(ch);
        g_object_set_data(G_OBJECT(lbr), "app-idx", GINT_TO_POINTER(i + 1));
    }
    gtk_widget_show_all(hs->apps_list_box);
    if (hs->gui_app_count > 0) show_app_details(hs, 0);
}

static void on_apps_reload_clicked(GtkWidget *b, gpointer d) {
    (void)b;
    hs_refresh_apps_list((HikmahSettings *)d);
}

GtkWidget *hs_build_apps_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Applications", "View installed GUI apps — Open, Update, Uninstall & Inspect Details", &inner);

    /* Top Search + Refresh Bar */
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->apps_search_entry = gtk_entry_new();
    gtk_widget_set_name(hs->apps_search_entry, "hs-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs->apps_search_entry), "Filter installed applications...");
    g_signal_connect(hs->apps_search_entry, "changed", G_CALLBACK(on_apps_filter_changed), hs);
    GtkWidget *ref_btn = gtk_button_new_with_label("Refresh");
    gtk_style_context_add_class(gtk_widget_get_style_context(ref_btn), "hs-btn");
    g_signal_connect(ref_btn, "clicked", G_CALLBACK(on_apps_reload_clicked), hs);
    gtk_box_pack_start(GTK_BOX(bar), hs->apps_search_entry, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(bar), ref_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), bar, FALSE, FALSE, 0);

    /* Selected App Info & Action Card */
    hs->app_det_box = hs_make_card();
    GtkWidget *dhdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    hs->app_det_icon = hs_make_icon("application-x-executable", 36);
    GtkWidget *dcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    hs->app_det_name = gtk_label_new("Select an application");
    gtk_label_set_xalign(GTK_LABEL(hs->app_det_name), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_det_name), "hs-row-title");
    hs->app_det_desc = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hs->app_det_desc), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(hs->app_det_desc), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_det_desc), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(dcol), hs->app_det_name, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dcol), hs->app_det_desc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dhdr), hs->app_det_icon, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dhdr), dcol, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs->app_det_box), dhdr, FALSE, FALSE, 0);

    hs_add_card_sep(hs->app_det_box);

    hs->app_det_meta = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hs->app_det_meta), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(hs->app_det_meta), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_det_meta), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(hs->app_det_box), hs->app_det_meta, FALSE, FALSE, 2);

    GtkWidget *abtn_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->app_btn_open   = gtk_button_new_with_label("Open");
    hs->app_btn_update = gtk_button_new_with_label("Update");
    hs->app_btn_remove = gtk_button_new_with_label("Uninstall");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_open),   "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_open),   "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_update), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_remove), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_remove), "danger");
    g_signal_connect(hs->app_btn_open,   "clicked", G_CALLBACK(on_app_open_clicked),   hs);
    g_signal_connect(hs->app_btn_update, "clicked", G_CALLBACK(on_app_update_clicked), hs);
    g_signal_connect(hs->app_btn_remove, "clicked", G_CALLBACK(on_app_remove_clicked), hs);
    gtk_box_pack_start(GTK_BOX(abtn_row), hs->app_btn_open,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(abtn_row), hs->app_btn_update, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(abtn_row),   hs->app_btn_remove, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hs->app_det_box), abtn_row, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(inner), hs->app_det_box, FALSE, FALSE, 0);

    /* Scrollable Installed GUI Apps List */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Installed GUI Applications"), FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(sc, -1, 240);
    hs->apps_list_box = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->apps_list_box), "hs-pack-list");
    g_signal_connect(hs->apps_list_box, "row-selected", G_CALLBACK(on_gui_app_row_selected), hs);
    gtk_container_add(GTK_CONTAINER(sc), hs->apps_list_box);
    gtk_box_pack_start(GTK_BOX(inner), sc, TRUE, TRUE, 0);

    hs_refresh_apps_list(hs);
    return page;
}
