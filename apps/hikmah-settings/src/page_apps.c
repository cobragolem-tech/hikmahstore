/*
 * Hikmah Settings v2.0 — One UI Applications Manager:
 *   - Top Search Bar + Refresh (checks `apt list --upgradable` for real available updates!)
 *   - "Choose default apps" drill-down sub-page (Browser, File Manager, Terminal, Editor)
 *   - Clean A-Z grouped GUI applications list (NO bulky detail box stacked above!)
 *   - Clicking ANY app opens `< App info` cleanly INSIDE the right pane:
 *       * Icon, Name, Installed/System status, Package, Version, Storage Size, Category, Command
 *       * Bottom 3-button One UI Action Bar:
 *           [ Open ]   [ Uninstall ]   [ Update ] (enabled ONLY when update is available!)
 */

#include "hikmah-settings.h"

static void apps_go_list(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->apps_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->apps_stack), "list");
}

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
    const char *core[9] = {
        "hikmah-settings", "hikmah-taskbar", "thunar", "markaz",
        "xfce4-terminal", "xfdesktop", "xfwm4", "hikmah-startmenu", "hikmah-controlcenter"
    };
    for (int i = 0; i < 9; i++) {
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

static void resolve_app_pkg_and_update(GuiAppInfo *a) {
    if (!a->pkg_name[0]) {
        gchar *qp = g_shell_quote(a->desktop_path);
        gchar *cmd = g_strdup_printf("dpkg -S %s 2>/dev/null | head -n1 | cut -d: -f1", qp);
        hs_run_capture(cmd, a->pkg_name, sizeof(a->pkg_name));
        g_free(cmd); g_free(qp);
        if (!a->pkg_name[0]) {
            snprintf(a->pkg_name, sizeof(a->pkg_name), "Local / Custom App");
            snprintf(a->pkg_ver,  sizeof(a->pkg_ver),  "N/A");
            snprintf(a->pkg_size_kb, sizeof(a->pkg_size_kb), "Unknown");
            a->has_update = false;
            return;
        }
    }
    if (strcmp(a->pkg_name, "Local / Custom App") == 0) return;

    gchar *qk = g_shell_quote(a->pkg_name);
    if (!a->pkg_ver[0]) {
        gchar *vcmd = g_strdup_printf("dpkg-query -W -f='${Version}' %s 2>/dev/null || true", qk);
        hs_run_capture(vcmd, a->pkg_ver, sizeof(a->pkg_ver));
        g_free(vcmd);
    }
    if (!a->pkg_size_kb[0]) {
        gchar *scmd = g_strdup_printf("dpkg-query -W -f='${Installed-Size}' %s 2>/dev/null || true", qk);
        char kb[32] = "";
        hs_run_capture(scmd, kb, sizeof(kb));
        g_free(scmd);
        long k = atol(kb);
        if (k >= 1024) snprintf(a->pkg_size_kb, sizeof(a->pkg_size_kb), "%.1f MB", (double)k / 1024.0);
        else if (k > 0) snprintf(a->pkg_size_kb, sizeof(a->pkg_size_kb), "%ld KB", k);
        else snprintf(a->pkg_size_kb, sizeof(a->pkg_size_kb), "Unknown");
    }

    /* Check real APT upgradable cache: Update button enabled ONLY if an update actually exists! */
    gchar *ucmd = g_strdup_printf(
        "apt list --upgradable 2>/dev/null | awk -F'[ /]+' '$1 == %s {print $3; exit}'", qk);
    char av[64] = "";
    hs_run_capture(ucmd, av, sizeof(av));
    g_free(ucmd);
    g_free(qk);

    if (av[0]) {
        a->has_update = true;
        snprintf(a->avail_ver, sizeof(a->avail_ver), "%.63s", av);
    } else {
        a->has_update = false;
        a->avail_ver[0] = 0;
    }
}

static void open_app_info_subpage(HikmahSettings *hs, int idx) {
    if (idx < 0 || idx >= hs->gui_app_count) return;
    hs->sel_gui_app = idx;
    GuiAppInfo *a = &hs->gui_apps[idx];
    resolve_app_pkg_and_update(a);

    if (hs->app_info_icon) {
        gtk_image_set_from_icon_name(GTK_IMAGE(hs->app_info_icon), a->icon, GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(hs->app_info_icon), 44);
    }
    if (hs->app_info_name) gtk_label_set_text(GTK_LABEL(hs->app_info_name), a->name);
    if (hs->app_info_status) {
        char st[128];
        if (a->has_update) snprintf(st, sizeof(st), "Update available (%s)", a->avail_ver);
        else if (a->is_core_protected) snprintf(st, sizeof(st), "Installed • Core System App");
        else snprintf(st, sizeof(st), "Installed");
        gtk_label_set_text(GTK_LABEL(hs->app_info_status), st);
    }
    if (hs->app_info_pkg)  gtk_label_set_text(GTK_LABEL(hs->app_info_pkg),  a->pkg_name);
    if (hs->app_info_ver)  gtk_label_set_text(GTK_LABEL(hs->app_info_ver),  a->pkg_ver[0] ? a->pkg_ver : "Unknown");
    if (hs->app_info_size) gtk_label_set_text(GTK_LABEL(hs->app_info_size), a->pkg_size_kb[0] ? a->pkg_size_kb : "Unknown");
    if (hs->app_info_cat)  gtk_label_set_text(GTK_LABEL(hs->app_info_cat),  a->categories[0] ? a->categories : "General");
    if (hs->app_info_exec) gtk_label_set_text(GTK_LABEL(hs->app_info_exec), a->exec);
    if (hs->app_info_path) gtk_label_set_text(GTK_LABEL(hs->app_info_path), a->desktop_path);

    bool has_pkg = (a->pkg_name[0] && strcmp(a->pkg_name, "Local / Custom App") != 0);
    if (hs->app_btn_open)   gtk_widget_set_sensitive(hs->app_btn_open, TRUE);
    if (hs->app_btn_remove) gtk_widget_set_sensitive(hs->app_btn_remove, (!a->is_core_protected && has_pkg) ? TRUE : FALSE);
    /* Strictly disabled when no update is available, enabled ONLY when update exists! */
    if (hs->app_btn_update) {
        gtk_widget_set_sensitive(hs->app_btn_update, (has_pkg && a->has_update) ? TRUE : FALSE);
        gtk_button_set_label(GTK_BUTTON(hs->app_btn_update), a->has_update ? "Update Available" : "Up to date");
    }

    gtk_stack_set_visible_child_name(GTK_STACK(hs->apps_stack), "info");
}

static void on_gui_app_clicked(GtkWidget *btn, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "app-idx")) - 1;
    if (idx >= 0) open_app_info_subpage(hs, idx);
}

static void on_app_open_act(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->sel_gui_app >= 0 && hs->sel_gui_app < hs->gui_app_count)
        hs_spawn_bg(hs->gui_apps[hs->sel_gui_app].exec);
}

static void on_app_update_act(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->sel_gui_app < 0 || hs->sel_gui_app >= hs->gui_app_count) return;
    GuiAppInfo *a = &hs->gui_apps[hs->sel_gui_app];
    if (!a->has_update || !a->pkg_name[0]) return;
    gchar *qp = g_shell_quote(a->pkg_name);
    gchar *cmd = g_strdup_printf(
        "x-terminal-emulator -e sh -c 'echo \"=== Updating %s ===\"; sudo apt-get install --only-upgrade -y %s; echo; read -p \"Done. Press Enter...\" _'",
        a->pkg_name, qp);
    hs_spawn_bg(cmd);
    g_free(cmd); g_free(qp);
}

static void on_app_remove_act(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->sel_gui_app < 0 || hs->sel_gui_app >= hs->gui_app_count) return;
    GuiAppInfo *a = &hs->gui_apps[hs->sel_gui_app];
    if (a->is_core_protected || !a->pkg_name[0] || strcmp(a->pkg_name, "Local / Custom App") == 0) return;

    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(hs->win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO,
        "Uninstall %s?", a->name);
    g_object_set(G_OBJECT(dlg), "secondary-text", "This will uninstall the package from your PC via APT.", NULL);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (resp != GTK_RESPONSE_YES && resp != GTK_RESPONSE_OK) return;

    gchar *qp = g_shell_quote(a->pkg_name);
    gchar *cmd = g_strdup_printf(
        "x-terminal-emulator -e sh -c 'echo \"=== Uninstalling %s ===\"; sudo apt-get remove -y %s; echo; read -p \"Done. Press Enter...\" _'",
        a->pkg_name, qp);
    hs_spawn_bg(cmd);
    g_free(cmd); g_free(qp);
}

static void rebuild_apps_list_widgets(HikmahSettings *hs) {
    if (!hs->apps_list_box) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(hs->apps_list_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    const char *q = hs->apps_search_entry ? gtk_entry_get_text(GTK_ENTRY(hs->apps_search_entry)) : "";
    bool has_q = (q && q[0] != '\0');
    char last_letter = 0;
    GtkWidget *cur_card = NULL;
    int card_items = 0;

    for (int i = 0; i < hs->gui_app_count; i++) {
        GuiAppInfo *a = &hs->gui_apps[i];
        if (has_q && !strcasestr(a->name, q) && !strcasestr(a->id, q) && !strcasestr(a->comment, q))
            continue;

        char c = isalpha((unsigned char)a->name[0]) ? (char)toupper((unsigned char)a->name[0]) : '#';
        if (c != last_letter) {
            char hdr[4] = { c, 0, 0, 0 };
            gtk_box_pack_start(GTK_BOX(hs->apps_list_box), hs_make_group_lbl(hdr), FALSE, FALSE, 0);
            cur_card = hs_make_card();
            gtk_box_pack_start(GTK_BOX(hs->apps_list_box), cur_card, FALSE, FALSE, 0);
            last_letter = c;
            card_items = 0;
        }
        if (card_items > 0) hs_add_card_sep(cur_card);

        GtkWidget *btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hs-drill-btn");
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_box_pack_start(GTK_BOX(row), hs_make_icon(a->icon, 26), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), hs_make_row_text(a->name, a->comment[0] ? a->comment : NULL), TRUE, TRUE, 0);
        if (a->has_update) {
            GtkWidget *bdg = gtk_label_new("Update");
            gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hs-badge");
            gtk_box_pack_end(GTK_BOX(row), bdg, FALSE, FALSE, 0);
        }
        GtkWidget *arr = gtk_label_new("›");
        gtk_style_context_add_class(gtk_widget_get_style_context(arr), "hs-drill-arr");
        gtk_box_pack_end(GTK_BOX(row), arr, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(btn), row);

        g_object_set_data(G_OBJECT(btn), "app-idx", GINT_TO_POINTER(i + 1));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_gui_app_clicked), hs);
        gtk_box_pack_start(GTK_BOX(cur_card), btn, FALSE, FALSE, 0);
        card_items++;
    }
    gtk_widget_show_all(hs->apps_list_box);
}

static void apps_scan_all(HikmahSettings *hs) {
    hs->gui_app_count = 0;
    scan_gui_apps_dir(hs, "/usr/share/applications");
    char ld[640];
    snprintf(ld, sizeof(ld), "%s/.local/share/applications", hs->home_dir);
    scan_gui_apps_dir(hs, ld);
    qsort(hs->gui_apps, (size_t)hs->gui_app_count, sizeof(GuiAppInfo), cmp_gui_apps);
    rebuild_apps_list_widgets(hs);
}

static void on_apps_search_changed(GtkEntry *e, gpointer d) {
    (void)e;
    rebuild_apps_list_widgets((HikmahSettings *)d);
}

typedef struct { HikmahSettings *hs; int count; } AppsUpdRes;

static gboolean apps_refresh_done_idle(gpointer data) {
    AppsUpdRes *res = (AppsUpdRes *)data;
    HikmahSettings *hs = res->hs;
    int n = res->count;
    g_free(res);

    hs->apps_checking = false;
    if (hs->apps_spinner) {
        gtk_spinner_stop(GTK_SPINNER(hs->apps_spinner));
        gtk_widget_hide(hs->apps_spinner);
    }
    if (hs->apps_refresh_btn) {
        gtk_widget_set_sensitive(hs->apps_refresh_btn, TRUE);
        gtk_button_set_label(GTK_BUTTON(hs->apps_refresh_btn), "↻ Refresh Updates");
    }
    if (hs->apps_upd_status_lbl) {
        GtkStyleContext *sc = gtk_widget_get_style_context(hs->apps_upd_status_lbl);
        char msg[128];
        if (n > 0) {
            gtk_style_context_remove_class(sc, "hs-ok-lbl");
            snprintf(msg, sizeof(msg), "%d update%s available — open an app to update", n, n == 1 ? "" : "s");
        } else {
            gtk_style_context_add_class(sc, "hs-ok-lbl");
            snprintf(msg, sizeof(msg), "All installed apps are up to date");
        }
        gtk_label_set_text(GTK_LABEL(hs->apps_upd_status_lbl), msg);
    }
    apps_scan_all(hs);
    return G_SOURCE_REMOVE;
}

static gpointer apps_refresh_worker(gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    char cnt_str[32] = "";
    hs_run_capture(
        "(sudo -n apt-get update -qq 2>/dev/null || true); "
        "apt-get -s --with-new-pkgs upgrade 2>/dev/null | grep -c '^Inst ' || true",
        cnt_str, sizeof(cnt_str));
    AppsUpdRes *res = g_new0(AppsUpdRes, 1);
    res->hs = hs;
    res->count = atoi(cnt_str);
    g_idle_add(apps_refresh_done_idle, res);
    return NULL;
}

static void on_apps_refresh_apt(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->apps_checking) return;
    hs->apps_checking = true;
    if (hs->apps_refresh_btn) {
        gtk_widget_set_sensitive(hs->apps_refresh_btn, FALSE);
        gtk_button_set_label(GTK_BUTTON(hs->apps_refresh_btn), "Checking...");
    }
    if (hs->apps_upd_status_lbl) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(hs->apps_upd_status_lbl), "hs-ok-lbl");
        gtk_label_set_text(GTK_LABEL(hs->apps_upd_status_lbl), "Checking for app updates...");
    }
    if (hs->apps_spinner) {
        gtk_widget_show(hs->apps_spinner);
        gtk_spinner_start(GTK_SPINNER(hs->apps_spinner));
    }
    g_thread_unref(g_thread_new("apps-upd", apps_refresh_worker, hs));
}

/* ==================== DYNAMIC INSTALLED DEFAULT APPS SUB-PAGE ==================== */
static void populate_def_combo(HikmahSettings *hs, GtkWidget *combo, const char *cat_tok,
                               char ids_out[24][128], int *cnt_out, const char *cur_desktop) {
    if (!combo) return;
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(combo));
    *cnt_out = 0;
    int active = 0;

    for (int i = 0; i < hs->gui_app_count && *cnt_out < 24; i++) {
        GuiAppInfo *a = &hs->gui_apps[i];
        bool match = (strcasestr(a->categories, cat_tok) != NULL);
        if (!match && strcmp(cat_tok, "TerminalEmulator") == 0 &&
            (strcasestr(a->id, "terminal") != NULL || strcasecmp(a->id, "markaz") == 0)) match = true;
        if (!match) continue;

        char did[160];
        snprintf(did, sizeof(did), "%.120s.desktop", a->id);
        snprintf(ids_out[*cnt_out], 128, "%.127s", did);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), a->name);
        if (cur_desktop && cur_desktop[0] &&
            (strcasecmp(did, cur_desktop) == 0 || strcasestr(cur_desktop, a->id) != NULL)) {
            active = *cnt_out;
        }
        (*cnt_out)++;
    }
    if (*cnt_out == 0) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "None installed");
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
        gtk_widget_set_sensitive(combo, FALSE);
    } else {
        gtk_widget_set_sensitive(combo, TRUE);
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo), active);
    }
}

static void refresh_default_apps_combos(HikmahSettings *hs) {
    char cur_br[128] = "", cur_fm[128] = "", cur_ed[128] = "", cur_tm[128] = "";
    hs_run_capture("xdg-settings get default-web-browser 2>/dev/null || true", cur_br, sizeof(cur_br));
    hs_run_capture("xdg-mime query default inode/directory 2>/dev/null || true", cur_fm, sizeof(cur_fm));
    hs_run_capture("xdg-mime query default text/plain 2>/dev/null || true", cur_ed, sizeof(cur_ed));
    hs_run_capture("grep -E '^TerminalEmulator=' ~/.config/xfce4/helpers.rc 2>/dev/null | cut -d= -f2 || true", cur_tm, sizeof(cur_tm));

    populate_def_combo(hs, hs->def_browser_combo, "WebBrowser",       hs->def_br_ids, &hs->def_br_cnt, cur_br);
    populate_def_combo(hs, hs->def_fm_combo,      "FileManager",      hs->def_fm_ids, &hs->def_fm_cnt, cur_fm);
    populate_def_combo(hs, hs->def_term_combo,    "TerminalEmulator", hs->def_tm_ids, &hs->def_tm_cnt, cur_tm);
    populate_def_combo(hs, hs->def_editor_combo,  "TextEditor",       hs->def_ed_ids, &hs->def_ed_cnt, cur_ed);
}

static const char *xfce_helper_name_for_id(const char *did, const char *fallback) {
    if (strcasestr(did, "brave"))    return "brave";
    if (strcasestr(did, "firefox"))  return "firefox";
    if (strcasestr(did, "chromium")) return "chromium";
    if (strcasestr(did, "chrome"))   return "google-chrome";
    if (strcasestr(did, "thunar"))   return "Thunar";
    if (strcasestr(did, "nemo"))     return "nemo";
    if (strcasestr(did, "pcmanfm"))  return "pcmanfm";
    if (strcasestr(did, "xfce4-terminal")) return "xfce4-terminal";
    if (strcasestr(did, "markaz"))   return "custom-TerminalEmulator";
    return fallback;
}

static void on_def_app_save(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    int ibr = gtk_combo_box_get_active(GTK_COMBO_BOX(hs->def_browser_combo));
    int ifm = gtk_combo_box_get_active(GTK_COMBO_BOX(hs->def_fm_combo));
    int itm = gtk_combo_box_get_active(GTK_COMBO_BOX(hs->def_term_combo));
    int ied = gtk_combo_box_get_active(GTK_COMBO_BOX(hs->def_editor_combo));

    char xdir[640], hrc[680];
    snprintf(xdir, sizeof(xdir), "%s/.config/xfce4", hs->home_dir);
    mkdir(xdir, 0700);
    snprintf(hrc, sizeof(hrc), "%s/helpers.rc", xdir);

    FILE *hf = fopen(hrc, "w");
    if (ibr >= 0 && ibr < hs->def_br_cnt) {
        gchar *q = g_shell_quote(hs->def_br_ids[ibr]);
        gchar *cmd = g_strdup_printf("xdg-settings set default-web-browser %s 2>/dev/null || true; xdg-mime default %s x-scheme-handler/http x-scheme-handler/https 2>/dev/null || true", q, q);
        hs_spawn_bg(cmd); g_free(cmd); g_free(q);
        if (hf) fprintf(hf, "WebBrowser=%s\n", xfce_helper_name_for_id(hs->def_br_ids[ibr], "firefox"));
    }
    if (ifm >= 0 && ifm < hs->def_fm_cnt) {
        gchar *q = g_shell_quote(hs->def_fm_ids[ifm]);
        gchar *cmd = g_strdup_printf("xdg-mime default %s inode/directory 2>/dev/null || true", q);
        hs_spawn_bg(cmd); g_free(cmd); g_free(q);
        if (hf) fprintf(hf, "FileManager=%s\n", xfce_helper_name_for_id(hs->def_fm_ids[ifm], "Thunar"));
    }
    if (itm >= 0 && itm < hs->def_tm_cnt) {
        if (hf) fprintf(hf, "TerminalEmulator=%s\n", xfce_helper_name_for_id(hs->def_tm_ids[itm], "xfce4-terminal"));
    }
    if (hf) fclose(hf);

    if (ied >= 0 && ied < hs->def_ed_cnt) {
        gchar *q = g_shell_quote(hs->def_ed_ids[ied]);
        gchar *cmd = g_strdup_printf("xdg-mime default %s text/plain 2>/dev/null || true", q);
        hs_spawn_bg(cmd); g_free(cmd); g_free(q);
    }
    hs_show_alert(hs, GTK_MESSAGE_INFO, "Default Apps Saved", "Your installed default applications have been updated and synced with XFCE.");
}

static void apps_open_defaults(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    refresh_default_apps_combos(hs);
    gtk_stack_set_visible_child_name(GTK_STACK(hs->apps_stack), "defaults");
}

static GtkWidget *build_default_apps_subpage(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *pg = hs_wrap_subpage("Choose default apps", G_CALLBACK(apps_go_list), hs, &inner);

    GtkWidget *c = hs_make_card();
    const char *cats[4] = { "Browser app", "File manager", "Terminal app", "Text editor" };
    GtkWidget **combos[4] = { &hs->def_browser_combo, &hs->def_fm_combo, &hs->def_term_combo, &hs->def_editor_combo };
    for (int i = 0; i < 4; i++) {
        if (i > 0) hs_add_card_sep(c);
        GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_box_pack_start(GTK_BOX(r), hs_make_row_text(cats[i], NULL), TRUE, TRUE, 0);
        *combos[i] = gtk_combo_box_text_new();
        gtk_box_pack_end(GTK_BOX(r), *combos[i], FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(c), r, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(inner), c, FALSE, FALSE, 0);

    GtkWidget *sb = gtk_button_new_with_label("Save Default Apps");
    gtk_style_context_add_class(gtk_widget_get_style_context(sb), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(sb), "primary");
    g_signal_connect(sb, "clicked", G_CALLBACK(on_def_app_save), hs);
    gtk_box_pack_start(GTK_BOX(inner), sb, FALSE, FALSE, 6);
    return pg;
}

/* ==================== APP INFO SUB-PAGE (ONE UI DETAIL + 3-BUTTON BOTTOM BAR!) ==================== */
static void add_info_row(GtkWidget *card, const char *k, GtkWidget **out_lbl, bool sep) {
    if (sep) hs_add_card_sep(card);
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *kl = gtk_label_new(k);
    gtk_label_set_xalign(GTK_LABEL(kl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(kl), "hs-row-title");
    GtkWidget *vl = gtk_label_new("...");
    gtk_label_set_xalign(GTK_LABEL(vl), 1.0f);
    gtk_label_set_ellipsize(GTK_LABEL(vl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(vl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(r), kl, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(r), vl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(card), r, FALSE, FALSE, 0);
    *out_lbl = vl;
}

static GtkWidget *build_app_info_subpage(HikmahSettings *hs) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *inner = NULL;
    GtkWidget *sc = hs_wrap_subpage("App info", G_CALLBACK(apps_go_list), hs, &inner);

    /* App Hero Header Card */
    GtkWidget *hero = hs_make_card();
    GtkWidget *hrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    hs->app_info_icon = hs_make_icon("application-x-executable", 44);
    GtkWidget *hcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    hs->app_info_name = gtk_label_new("Application");
    gtk_label_set_xalign(GTK_LABEL(hs->app_info_name), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_info_name), "hs-page-title");
    hs->app_info_status = gtk_label_new("Installed");
    gtk_label_set_xalign(GTK_LABEL(hs->app_info_status), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_info_status), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(hcol), hs->app_info_name,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hcol), hs->app_info_status, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hrow), hs->app_info_icon,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hrow), hcol, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hero), hrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), hero, FALSE, FALSE, 0);

    /* Package & Storage Info Card */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Package & Storage"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    add_info_row(c1, "Package name",   &hs->app_info_pkg,  false);
    add_info_row(c1, "Version",        &hs->app_info_ver,  true);
    add_info_row(c1, "Installed size", &hs->app_info_size, true);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    /* Defaults & Execution Info Card */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Permissions & Launch Details"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    add_info_row(c2, "Categories",    &hs->app_info_cat,  false);
    add_info_row(c2, "Launch command",&hs->app_info_exec, true);
    add_info_row(c2, "Desktop entry", &hs->app_info_path, true);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(root), sc, TRUE, TRUE, 0);

    /* Fixed One UI 3-Button Bottom Action Bar: Open | Uninstall | Update (conditional!) */
    GtkWidget *bbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(bbar, "hs-app-bottom-bar");
    gtk_container_set_border_width(GTK_CONTAINER(bbar), 12);

    hs->app_btn_open   = gtk_button_new_with_label("Open");
    hs->app_btn_remove = gtk_button_new_with_label("Uninstall");
    hs->app_btn_update = gtk_button_new_with_label("Up to date");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_open),   "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_open),   "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_remove), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_remove), "danger");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->app_btn_update), "hs-btn");
    g_signal_connect(hs->app_btn_open,   "clicked", G_CALLBACK(on_app_open_act),   hs);
    g_signal_connect(hs->app_btn_remove, "clicked", G_CALLBACK(on_app_remove_act), hs);
    g_signal_connect(hs->app_btn_update, "clicked", G_CALLBACK(on_app_update_act), hs);

    gtk_box_pack_start(GTK_BOX(bbar), hs->app_btn_open,   TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bbar), hs->app_btn_remove, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bbar), hs->app_btn_update, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(root), bbar, FALSE, FALSE, 0);
    return root;
}

void hs_apps_on_enter(HikmahSettings *hs) {
    if (hs->apps_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->apps_stack), "list");
    apps_scan_all(hs);
}

GtkWidget *hs_build_apps_page(HikmahSettings *hs) {
    hs->apps_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hs->apps_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hs->apps_stack), 160);

    GtkWidget *inner = NULL;
    GtkWidget *list_pg = hs_wrap_page("Apps", "Installed applications, default apps & package updates", &inner);

    /* Top Search + Refresh (APT Fetch) Bar */
    GtkWidget *tbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->apps_search_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->apps_search_entry), "hs-field");
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs->apps_search_entry), "Search apps...");
    g_signal_connect(hs->apps_search_entry, "changed", G_CALLBACK(on_apps_search_changed), hs);
    hs->apps_refresh_btn = gtk_button_new_with_label("↻ Refresh Updates");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->apps_refresh_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->apps_refresh_btn), "primary");
    g_signal_connect(hs->apps_refresh_btn, "clicked", G_CALLBACK(on_apps_refresh_apt), hs);
    gtk_box_pack_start(GTK_BOX(tbar), hs->apps_search_entry, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(tbar), hs->apps_refresh_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), tbar, FALSE, FALSE, 0);

    GtkWidget *ast_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->apps_spinner = gtk_spinner_new();
    gtk_widget_set_no_show_all(hs->apps_spinner, TRUE);
    hs->apps_upd_status_lbl = gtk_label_new("Click Refresh Updates to check for newer app versions.");
    gtk_label_set_xalign(GTK_LABEL(hs->apps_upd_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->apps_upd_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(ast_row), hs->apps_spinner, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ast_row), hs->apps_upd_status_lbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(inner), ast_row, FALSE, FALSE, 0);

    GtkWidget *def_card = hs_make_card();
    gtk_box_pack_start(GTK_BOX(def_card), hs_make_drill_row("system-run-symbolic", "Choose default apps", "Browser, File Manager, Terminal & Text Editor", NULL, G_CALLBACK(apps_open_defaults), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), def_card, FALSE, FALSE, 2);

    /* A-Z Grouped Installed Apps Container */
    hs->apps_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_box_pack_start(GTK_BOX(inner), hs->apps_list_box, TRUE, TRUE, 0);

    gtk_stack_add_named(GTK_STACK(hs->apps_stack), list_pg,                      "list");
    gtk_stack_add_named(GTK_STACK(hs->apps_stack), build_app_info_subpage(hs),   "info");
    gtk_stack_add_named(GTK_STACK(hs->apps_stack), build_default_apps_subpage(hs),"defaults");

    apps_scan_all(hs);
    return hs->apps_stack;
}
