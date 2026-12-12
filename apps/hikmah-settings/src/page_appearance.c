/*
 * Hikmah Settings — Appearance Page (v1.1.0):
 *   - Locked Adwaita / Adwaita-dark Whole-System Theme (updates XFWM4, Thunar, GTK3/4, Shell!)
 *   - Global System Accent Color (presets + custom color picker, syncs across OS & GTK3!)
 *   - Wallpaper + Fit Style
 *   - Icons & Cursors ZIP Manager (Tango default, strict validation, Auto Light/Dark pairing)
 *   - System Font
 */

#include "hikmah-settings.h"

static bool dir_has_cursor_files(const char *theme_dir) {
    char cdir[640];
    snprintf(cdir, sizeof(cdir), "%s/cursors", theme_dir);
    DIR *d = opendir(cdir);
    if (!d) return false;
    struct dirent *de;
    int count = 0;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        count++;
        if (count >= 1) break;
    }
    closedir(d);
    return count >= 1;
}

static bool dir_has_icon_index(const char *theme_dir) {
    char idx[640];
    snprintf(idx, sizeof(idx), "%s/index.theme", theme_dir);
    FILE *f = fopen(idx, "r");
    if (!f) return false;
    bool has_section = false, has_dirs = false;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "[Icon Theme]")) has_section = true;
        if (strncmp(line, "Directories=", 12) == 0 && line[12] != '\n' && line[12] != '\r' && line[12] != 0)
            has_dirs = true;
    }
    fclose(f);
    return (has_section && has_dirs);
}

static bool pack_exists(PackEntry *arr, int cnt, const char *name) {
    for (int i = 0; i < cnt; i++) {
        if (strcasecmp(arr[i].name, name) == 0) return true;
    }
    return false;
}

static void scan_packs_in_dir(HikmahSettings *hs, const char *base_dir, bool is_custom_dir) {
    DIR *d = opendir(base_dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (strcasecmp(de->d_name, "hicolor") == 0 || strcasecmp(de->d_name, "locolor") == 0 ||
            strcasecmp(de->d_name, "default") == 0) continue;

        char full[512];
        snprintf(full, sizeof(full), "%.360s/%.127s", base_dir, de->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        bool is_cur = dir_has_cursor_files(full);
        bool is_ico = dir_has_icon_index(full);

        char mark[640];
        snprintf(mark, sizeof(mark), "%s/.hikmah-custom", full);
        bool custom_flag = is_custom_dir || (access(mark, F_OK) == 0);

        if (is_ico && hs->icon_pack_count < MAX_PACKS &&
            !pack_exists(hs->icon_packs, hs->icon_pack_count, de->d_name)) {
            PackEntry *p = &hs->icon_packs[hs->icon_pack_count++];
            memset(p, 0, sizeof(*p));
            snprintf(p->name, sizeof(p->name), "%.127s", de->d_name);
            snprintf(p->path, sizeof(p->path), "%.511s", full);
            p->is_default = (strcasecmp(de->d_name, DEFAULT_ICON_THEME) == 0);
            p->is_custom  = (!p->is_default && custom_flag);
        }

        if (is_cur && hs->cursor_pack_count < MAX_PACKS &&
            !pack_exists(hs->cursor_packs, hs->cursor_pack_count, de->d_name)) {
            PackEntry *p = &hs->cursor_packs[hs->cursor_pack_count++];
            memset(p, 0, sizeof(*p));
            snprintf(p->name, sizeof(p->name), "%.127s", de->d_name);
            snprintf(p->path, sizeof(p->path), "%.511s", full);
            p->is_default = (strcasecmp(de->d_name, DEFAULT_CURSOR_THEME) == 0);
            p->is_custom  = (!p->is_default && custom_flag);
        }
    }
    closedir(d);
}

static int cmp_packs(const void *a, const void *b) {
    const PackEntry *pa = (const PackEntry *)a;
    const PackEntry *pb = (const PackEntry *)b;
    if (pa->is_default != pb->is_default) return pa->is_default ? -1 : 1;
    return strcasecmp(pa->name, pb->name);
}

static void scan_all_icon_cursor_packs(HikmahSettings *hs) {
    hs->icon_pack_count = 0;
    hs->cursor_pack_count = 0;

    char user_icons[640];
    snprintf(user_icons, sizeof(user_icons), "%s/.local/share/icons", hs->home_dir);
    scan_packs_in_dir(hs, user_icons, true);
    scan_packs_in_dir(hs, "/usr/share/icons", false);

    qsort(hs->icon_packs,   (size_t)hs->icon_pack_count,   sizeof(PackEntry), cmp_packs);
    qsort(hs->cursor_packs, (size_t)hs->cursor_pack_count, sizeof(PackEntry), cmp_packs);
}

/* ==================== THEME & GLOBAL SYSTEM ACCENT COLOR ==================== */
static void on_app_dark_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    hs->dark_theme = true;
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
    hs_refresh_icon_and_cursor_lists(hs);
}

static void on_app_light_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    hs->dark_theme = false;
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
    hs_refresh_icon_and_cursor_lists(hs);
}

static void on_accent_swatch(GtkWidget *b, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    const char *hex = (const char *)g_object_get_data(G_OBJECT(b), "accent-hex");
    if (!hex || hex[0] != '#') return;
    snprintf(hs->accent_color, sizeof(hs->accent_color), "%.15s", hex);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
}

static void on_accent_custom_set(GtkColorChooser *cc, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    GdkRGBA c;
    gtk_color_chooser_get_rgba(cc, &c);
    snprintf(hs->accent_color, sizeof(hs->accent_color), "#%02x%02x%02x",
             (int)(c.red * 255.0 + 0.5), (int)(c.green * 255.0 + 0.5), (int)(c.blue * 255.0 + 0.5));
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
}

/* ==================== WALLPAPER & FONT ==================== */
static void apply_wallpaper_live(HikmahSettings *hs) {
    if (!hs->wallpaper[0]) snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%s", DEFAULT_WALLPAPER);
    gchar *q = g_shell_quote(hs->wallpaper);
    gchar *cmd = g_strdup_printf(
        "OUT=$(xrandr 2>/dev/null | awk '/ connected/{print $1; exit}'); "
        "for m in \"monitor${OUT}\" monitorVirtual-1 monitor0; do "
        "  xfconf-query -c xfce4-desktop -p \"/backdrop/screen0/$m/workspace0/image-style\" -n -t int -s %d 2>/dev/null || true; "
        "  xfconf-query -c xfce4-desktop -p \"/backdrop/screen0/$m/workspace0/last-image\" -n -t string -s %s 2>/dev/null || true; "
        "done; xfdesktop --reload 2>/dev/null || true",
        hs->wallpaper_style, q);
    hs_spawn_bg(cmd);
    g_free(cmd);
    g_free(q);
    if (hs->wall_path_lbl) gtk_label_set_text(GTK_LABEL(hs->wall_path_lbl), hs->wallpaper);
    hs_save_and_enforce(hs);
}

static void on_wall_browse(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Choose Wallpaper Image", GTK_WINDOW(hs->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Apply", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Images (PNG, JPG, WebP)");
    gtk_file_filter_add_pattern(flt, "*.png");
    gtk_file_filter_add_pattern(flt, "*.jpg");
    gtk_file_filter_add_pattern(flt, "*.jpeg");
    gtk_file_filter_add_pattern(flt, "*.webp");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%.511s", fn);
            g_free(fn);
            apply_wallpaper_live(hs);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_wall_default(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%s", DEFAULT_WALLPAPER);
    hs->wallpaper_style = 5;
    apply_wallpaper_live(hs);
}

static void on_wall_style_changed(GtkComboBox *cb, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui) return;
    gchar *txt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (!txt) return;
    if (strstr(txt, "Zoom"))         hs->wallpaper_style = 5;
    else if (strstr(txt, "Scaled"))  hs->wallpaper_style = 4;
    else if (strstr(txt, "Stretch")) hs->wallpaper_style = 3;
    else if (strstr(txt, "Center"))  hs->wallpaper_style = 1;
    else if (strstr(txt, "Tile"))    hs->wallpaper_style = 2;
    g_free(txt);
    apply_wallpaper_live(hs);
}

static void on_font_changed(GtkComboBox *cb, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui) return;
    gchar *txt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (txt && txt[0]) {
        snprintf(hs->font_name, sizeof(hs->font_name), "%.127s", txt);
        hs_save_and_enforce(hs);
    }
    g_free(txt);
}

/* ==================== ICON & CURSOR PACK UPLOAD / APPLY / DELETE ==================== */
static void on_icon_row_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui || !row) return;
    const char *name = (const char *)g_object_get_data(G_OBJECT(row), "pack-name");
    bool is_custom = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "pack-custom")) != 0;
    if (!name || !name[0]) return;

    snprintf(hs->sel_icon_pack, sizeof(hs->sel_icon_pack), "%.127s", name);
    if (hs->icon_del_btn) gtk_widget_set_sensitive(hs->icon_del_btn, is_custom ? TRUE : FALSE);

    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%.127s", name);
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);

    if (hs->icon_status_lbl) {
        char st[256];
        if (strcasecmp(hs->icon_theme_pref, hs->icon_theme_active) != 0) {
            snprintf(st, sizeof(st), "Active: %s (auto-matched for %s mode from %s)",
                     hs->icon_theme_active, hs->dark_theme ? "Dark" : "Light", hs->icon_theme_pref);
        } else {
            snprintf(st, sizeof(st), "Active Icon Pack: %s", hs->icon_theme_active);
        }
        gtk_label_set_text(GTK_LABEL(hs->icon_status_lbl), st);
    }
}

static void on_cursor_row_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui || !row) return;
    const char *name = (const char *)g_object_get_data(G_OBJECT(row), "pack-name");
    bool is_custom = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "pack-custom")) != 0;
    if (!name || !name[0]) return;

    snprintf(hs->sel_cursor_pack, sizeof(hs->sel_cursor_pack), "%.127s", name);
    if (hs->cursor_del_btn) gtk_widget_set_sensitive(hs->cursor_del_btn, is_custom ? TRUE : FALSE);

    snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%.127s", name);
    hs_save_and_enforce(hs);
    if (hs->cursor_status_lbl) {
        char st[192];
        snprintf(st, sizeof(st), "Active Cursor Pack: %s (%dpx)", hs->cursor_theme, hs->cursor_size);
        gtk_label_set_text(GTK_LABEL(hs->cursor_status_lbl), st);
    }
}

static void on_icon_default_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);
    hs_resolve_smart_icon_theme(hs);
    hs_save_and_enforce(hs);
    hs_refresh_icon_and_cursor_lists(hs);
}

static void on_cursor_default_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%s", DEFAULT_CURSOR_THEME);
    hs->cursor_size = 24;
    hs_save_and_enforce(hs);
    hs_refresh_icon_and_cursor_lists(hs);
}

static void on_cursor_size_changed(GtkComboBox *cb, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->updating_ui) return;
    gchar *txt = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(cb));
    if (txt) {
        int sz = atoi(txt);
        if (sz == 24 || sz == 32 || sz == 48) {
            hs->cursor_size = sz;
            hs_save_and_enforce(hs);
        }
        g_free(txt);
    }
}

static void upload_zip_pack(HikmahSettings *hs, const char *kind) {
    const char *dlg_title = (strcmp(kind, "cursor") == 0)
        ? "Upload Cursor Pack (.zip)"
        : "Upload Icon Pack (.zip)";
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        dlg_title, GTK_WINDOW(hs->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Upload", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "ZIP Archives (*.zip)");
    gtk_file_filter_add_pattern(flt, "*.zip");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *zpath = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (zpath && zpath[0]) {
            gchar *qz = g_shell_quote(zpath);
            gchar *cmd = g_strdup_printf(
                "sudo -n /usr/bin/hikmah-theme-helper install-%s %s 2>&1 || /usr/bin/hikmah-theme-helper install-%s %s 2>&1",
                kind, qz, kind, qz);
            char out[512] = "";
            hs_run_capture(cmd, out, sizeof(out));
            g_free(cmd);
            g_free(qz);
            g_free(zpath);

            if (strncmp(out, "OK:", 3) == 0) {
                const char *installed_name = out + 3;
                if (strcmp(kind, "icon") == 0) {
                    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%.127s", installed_name);
                    hs_resolve_smart_icon_theme(hs);
                } else {
                    snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%.127s", installed_name);
                }
                hs_save_and_enforce(hs);
                hs_refresh_icon_and_cursor_lists(hs);
                hs_show_alert(hs, GTK_MESSAGE_INFO, "Pack Installed",
                    strcmp(kind, "icon") == 0
                        ? "Icon pack validated, installed, and applied across the system!"
                        : "Cursor pack validated, installed, and applied across the system!");
            } else {
                const char *err = out[0] ? out : "Not Supported: Invalid ZIP structure.";
                hs_show_alert(hs, GTK_MESSAGE_ERROR, "Not Supported", err);
            }
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_icon_upload_clicked(GtkWidget *b, gpointer d)   { (void)b; upload_zip_pack((HikmahSettings *)d, "icon"); }
static void on_cursor_upload_clicked(GtkWidget *b, gpointer d) { (void)b; upload_zip_pack((HikmahSettings *)d, "cursor"); }

static void delete_custom_pack(HikmahSettings *hs, const char *kind, const char *pack_name) {
    if (!pack_name || !pack_name[0]) return;
    if ((strcmp(kind, "icon") == 0 && strcasecmp(pack_name, DEFAULT_ICON_THEME) == 0) ||
        (strcmp(kind, "cursor") == 0 && strcasecmp(pack_name, DEFAULT_CURSOR_THEME) == 0)) {
        hs_show_alert(hs, GTK_MESSAGE_WARNING, "Protected Default",
                      "The system default pack cannot be removed.");
        return;
    }

    gchar *qn = g_shell_quote(pack_name);
    gchar *cmd = g_strdup_printf(
        "sudo -n /usr/bin/hikmah-theme-helper remove %s 2>&1 || /usr/bin/hikmah-theme-helper remove %s 2>&1",
        qn, qn);
    char out[256] = "";
    hs_run_capture(cmd, out, sizeof(out));
    g_free(cmd);
    g_free(qn);

    if (strncmp(out, "OK:", 3) == 0) {
        if (strcmp(kind, "icon") == 0 && strcasecmp(hs->icon_theme_pref, pack_name) == 0) {
            snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);
            hs_resolve_smart_icon_theme(hs);
            hs_save_and_enforce(hs);
        } else if (strcmp(kind, "cursor") == 0 && strcasecmp(hs->cursor_theme, pack_name) == 0) {
            snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%s", DEFAULT_CURSOR_THEME);
            hs_save_and_enforce(hs);
        }
        hs_refresh_icon_and_cursor_lists(hs);
    } else {
        hs_show_alert(hs, GTK_MESSAGE_WARNING, "Cannot Remove",
                      out[0] ? out : "Only user-uploaded custom packs can be removed.");
    }
}

static void on_icon_del_clicked(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    delete_custom_pack(hs, "icon", hs->sel_icon_pack);
}

static void on_cursor_del_clicked(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    delete_custom_pack(hs, "cursor", hs->sel_cursor_pack);
}

void hs_refresh_icon_and_cursor_lists(HikmahSettings *hs) {
    scan_all_icon_cursor_packs(hs);
    hs->updating_ui = true;

    if (hs->icon_list_box) {
        GList *old = gtk_container_get_children(GTK_CONTAINER(hs->icon_list_box));
        for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(old);

        GtkListBoxRow *sel_r = NULL;
        bool sel_custom = false;
        for (int i = 0; i < hs->icon_pack_count; i++) {
            PackEntry *p = &hs->icon_packs[i];
            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            GtkWidget *ic  = hs_make_icon("folder", 20);
            char lbl_txt[180];
            if (p->is_default) snprintf(lbl_txt, sizeof(lbl_txt), "Default (%s)", p->name);
            else if (p->is_custom) snprintf(lbl_txt, sizeof(lbl_txt), "%s  [Custom]", p->name);
            else snprintf(lbl_txt, sizeof(lbl_txt), "%s", p->name);

            GtkWidget *lbl = gtk_label_new(lbl_txt);
            gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "hs-row-title");
            gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);

            if (strcasecmp(p->name, hs->icon_theme_active) == 0) {
                GtkWidget *bdg = gtk_label_new("Active");
                gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hs-badge");
                gtk_box_pack_end(GTK_BOX(row), bdg, FALSE, FALSE, 0);
            }

            gtk_container_add(GTK_CONTAINER(hs->icon_list_box), row);
            GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->icon_list_box));
            GtkListBoxRow *lbr = GTK_LIST_BOX_ROW(g_list_last(ch)->data);
            g_list_free(ch);
            g_object_set_data_full(G_OBJECT(lbr), "pack-name", g_strdup(p->name), g_free);
            g_object_set_data(G_OBJECT(lbr), "pack-custom", GINT_TO_POINTER(p->is_custom ? 1 : 0));

            if (strcasecmp(p->name, hs->icon_theme_pref) == 0 ||
                strcasecmp(p->name, hs->icon_theme_active) == 0) {
                sel_r = lbr;
                sel_custom = p->is_custom;
                snprintf(hs->sel_icon_pack, sizeof(hs->sel_icon_pack), "%.127s", p->name);
            }
        }
        gtk_widget_show_all(hs->icon_list_box);
        if (sel_r) gtk_list_box_select_row(GTK_LIST_BOX(hs->icon_list_box), sel_r);
        if (hs->icon_del_btn) gtk_widget_set_sensitive(hs->icon_del_btn, sel_custom ? TRUE : FALSE);
        if (hs->icon_status_lbl) {
            char st[256];
            if (strcasecmp(hs->icon_theme_pref, hs->icon_theme_active) != 0) {
                snprintf(st, sizeof(st), "Active: %s (auto-matched for %s mode from %s)",
                         hs->icon_theme_active, hs->dark_theme ? "Dark" : "Light", hs->icon_theme_pref);
            } else {
                snprintf(st, sizeof(st), "Active Icon Pack: %s", hs->icon_theme_active);
            }
            gtk_label_set_text(GTK_LABEL(hs->icon_status_lbl), st);
        }
    }

    if (hs->cursor_list_box) {
        GList *old = gtk_container_get_children(GTK_CONTAINER(hs->cursor_list_box));
        for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(old);

        GtkListBoxRow *sel_r = NULL;
        bool sel_custom = false;
        for (int i = 0; i < hs->cursor_pack_count; i++) {
            PackEntry *p = &hs->cursor_packs[i];
            GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            GtkWidget *ic  = hs_make_icon("input-mouse-symbolic", 18);
            char lbl_txt[180];
            if (p->is_default) snprintf(lbl_txt, sizeof(lbl_txt), "Default (%s)", p->name);
            else if (p->is_custom) snprintf(lbl_txt, sizeof(lbl_txt), "%s  [Custom]", p->name);
            else snprintf(lbl_txt, sizeof(lbl_txt), "%s", p->name);

            GtkWidget *lbl = gtk_label_new(lbl_txt);
            gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "hs-row-title");
            gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(row), lbl, TRUE, TRUE, 0);

            if (strcasecmp(p->name, hs->cursor_theme) == 0) {
                GtkWidget *bdg = gtk_label_new("Active");
                gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hs-badge");
                gtk_box_pack_end(GTK_BOX(row), bdg, FALSE, FALSE, 0);
            }

            gtk_container_add(GTK_CONTAINER(hs->cursor_list_box), row);
            GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->cursor_list_box));
            GtkListBoxRow *lbr = GTK_LIST_BOX_ROW(g_list_last(ch)->data);
            g_list_free(ch);
            g_object_set_data_full(G_OBJECT(lbr), "pack-name", g_strdup(p->name), g_free);
            g_object_set_data(G_OBJECT(lbr), "pack-custom", GINT_TO_POINTER(p->is_custom ? 1 : 0));

            if (strcasecmp(p->name, hs->cursor_theme) == 0) {
                sel_r = lbr;
                sel_custom = p->is_custom;
                snprintf(hs->sel_cursor_pack, sizeof(hs->sel_cursor_pack), "%.127s", p->name);
            }
        }
        gtk_widget_show_all(hs->cursor_list_box);
        if (sel_r) gtk_list_box_select_row(GTK_LIST_BOX(hs->cursor_list_box), sel_r);
        if (hs->cursor_del_btn) gtk_widget_set_sensitive(hs->cursor_del_btn, sel_custom ? TRUE : FALSE);
        if (hs->cursor_status_lbl) {
            char st[192];
            snprintf(st, sizeof(st), "Active Cursor Pack: %s (%dpx)", hs->cursor_theme, hs->cursor_size);
            gtk_label_set_text(GTK_LABEL(hs->cursor_status_lbl), st);
        }
    }

    hs->updating_ui = false;
}

GtkWidget *hs_build_appearance_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Appearance", "Whole-System Light/Dark Mode, Accent Color, Wallpaper, Icons & Cursors", &inner);

    /* 1. Strict Whole-System Light / Dark Theme */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("System Theme (Applies to Apps, Thunar & Window Borders)"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    GtkWidget *trow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    hs->light_card_btn = gtk_button_new_with_label("Light  (Adwaita)");
    hs->dark_card_btn  = gtk_button_new_with_label("Dark  (Adwaita-dark)");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->light_card_btn), "hs-theme-card");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->dark_card_btn),  "hs-theme-card");
    g_signal_connect(hs->light_card_btn, "clicked", G_CALLBACK(on_app_light_clicked), hs);
    g_signal_connect(hs->dark_card_btn,  "clicked", G_CALLBACK(on_app_dark_clicked),  hs);
    gtk_box_pack_start(GTK_BOX(trow), hs->light_card_btn, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(trow), hs->dark_card_btn,  TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(c1), trow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    /* 2. Global System Accent Color */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("System Accent Color"), FALSE, FALSE, 0);
    GtkWidget *c_acc = hs_make_card();
    GtkWidget *arow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *acc_presets[6][2] = {
        { "Blue",    "#3b82f6" },
        { "Emerald", "#10b981" },
        { "Purple",  "#8b5cf6" },
        { "Rose",    "#f43f5e" },
        { "Amber",   "#f59e0b" },
        { "Teal",    "#14b8a6" }
    };
    for (int i = 0; i < 6; i++) {
        GtkWidget *ab = gtk_button_new_with_label(acc_presets[i][0]);
        gtk_style_context_add_class(gtk_widget_get_style_context(ab), "hs-btn");
        g_object_set_data(G_OBJECT(ab), "accent-hex", (gpointer)acc_presets[i][1]);
        g_signal_connect(ab, "clicked", G_CALLBACK(on_accent_swatch), hs);
        gtk_box_pack_start(GTK_BOX(arow), ab, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c_acc), arow, FALSE, FALSE, 0);
    hs_add_card_sep(c_acc);

    GtkWidget *acrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(acrow), hs_make_row_text("Pick Custom Accent Color", "Changes highlights, active toggles, selections & badges system-wide"), TRUE, TRUE, 0);
    GdkRGBA init_acc = { 0.23, 0.51, 0.96, 1.0 };
    gdk_rgba_parse(&init_acc, hs->accent_color[0] ? hs->accent_color : DEFAULT_ACCENT);
    GtkWidget *acbtn = gtk_color_button_new_with_rgba(&init_acc);
    g_signal_connect(acbtn, "color-set", G_CALLBACK(on_accent_custom_set), hs);
    gtk_box_pack_end(GTK_BOX(acrow), acbtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c_acc), acrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c_acc, FALSE, FALSE, 0);

    /* 3. Wallpaper */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Wallpaper"), FALSE, FALSE, 0);
    GtkWidget *c2 = hs_make_card();
    GtkWidget *wrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->wall_path_lbl = gtk_label_new(hs->wallpaper[0] ? hs->wallpaper : DEFAULT_WALLPAPER);
    gtk_label_set_xalign(GTK_LABEL(hs->wall_path_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hs->wall_path_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->wall_path_lbl), "hs-row-sub");
    GtkWidget *wb_pick = gtk_button_new_with_label("Choose Image...");
    GtkWidget *wb_def  = gtk_button_new_with_label("Default");
    gtk_style_context_add_class(gtk_widget_get_style_context(wb_pick), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(wb_def),  "hs-btn");
    g_signal_connect(wb_pick, "clicked", G_CALLBACK(on_wall_browse),  hs);
    g_signal_connect(wb_def,  "clicked", G_CALLBACK(on_wall_default), hs);
    gtk_box_pack_start(GTK_BOX(wrow), hs->wall_path_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(wrow), wb_pick, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(wrow), wb_def,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), wrow, FALSE, FALSE, 0);
    hs_add_card_sep(c2);

    GtkWidget *wsrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(wsrow), hs_make_row_text("Wallpaper Fit Style", NULL), TRUE, TRUE, 0);
    hs->wall_style_combo = gtk_combo_box_text_new();
    const char *wstyles[5] = { "Zoom / Fill", "Scaled (Fit)", "Stretched", "Centered", "Tiled" };
    for (int i = 0; i < 5; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->wall_style_combo), wstyles[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->wall_style_combo), 0);
    g_signal_connect(hs->wall_style_combo, "changed", G_CALLBACK(on_wall_style_changed), hs);
    gtk_box_pack_end(GTK_BOX(wsrow), hs->wall_style_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), wsrow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    /* 4. Icons & Cursors Manager */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Icons & Cursors (Upload .zip Packs)"), FALSE, FALSE, 0);
    GtkWidget *nb = gtk_notebook_new();

    /* --- Tab A: Icons --- */
    GtkWidget *ico_pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(ico_pg), 10);

    GtkWidget *i_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *i_add = gtk_button_new_with_label("+ Add Icon Pack (.zip)");
    GtkWidget *i_def = gtk_button_new_with_label("Default (Tango)");
    hs->icon_del_btn = gtk_button_new_with_label("Remove Selected");
    gtk_style_context_add_class(gtk_widget_get_style_context(i_add), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(i_add), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(i_def), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_del_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_del_btn), "danger");
    gtk_widget_set_sensitive(hs->icon_del_btn, FALSE);
    g_signal_connect(i_add, "clicked", G_CALLBACK(on_icon_upload_clicked),  hs);
    g_signal_connect(i_def, "clicked", G_CALLBACK(on_icon_default_clicked), hs);
    g_signal_connect(hs->icon_del_btn, "clicked", G_CALLBACK(on_icon_del_clicked), hs);
    gtk_box_pack_start(GTK_BOX(i_bar), i_add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(i_bar), i_def, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(i_bar), hs->icon_del_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ico_pg), i_bar, FALSE, FALSE, 0);

    hs->icon_status_lbl = gtk_label_new("Active Icon Pack: Tango");
    gtk_label_set_xalign(GTK_LABEL(hs->icon_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(ico_pg), hs->icon_status_lbl, FALSE, FALSE, 0);

    GtkWidget *isc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(isc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(isc, -1, 140);
    hs->icon_list_box = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->icon_list_box), "hs-pack-list");
    g_signal_connect(hs->icon_list_box, "row-selected", G_CALLBACK(on_icon_row_selected), hs);
    gtk_container_add(GTK_CONTAINER(isc), hs->icon_list_box);
    gtk_box_pack_start(GTK_BOX(ico_pg), isc, TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), ico_pg, gtk_label_new("Icons"));

    /* --- Tab B: Cursors --- */
    GtkWidget *cur_pg = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(cur_pg), 10);

    GtkWidget *c_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *c_add = gtk_button_new_with_label("+ Add Cursor Pack (.zip)");
    GtkWidget *c_def = gtk_button_new_with_label("Default");
    hs->cursor_del_btn = gtk_button_new_with_label("Remove Selected");
    gtk_style_context_add_class(gtk_widget_get_style_context(c_add), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(c_add), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(c_def), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_del_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_del_btn), "danger");
    gtk_widget_set_sensitive(hs->cursor_del_btn, FALSE);
    g_signal_connect(c_add, "clicked", G_CALLBACK(on_cursor_upload_clicked),  hs);
    g_signal_connect(c_def, "clicked", G_CALLBACK(on_cursor_default_clicked), hs);
    g_signal_connect(hs->cursor_del_btn, "clicked", G_CALLBACK(on_cursor_del_clicked), hs);
    gtk_box_pack_start(GTK_BOX(c_bar), c_add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c_bar), c_def, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(c_bar), hs->cursor_del_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cur_pg), c_bar, FALSE, FALSE, 0);

    GtkWidget *csz_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->cursor_status_lbl = gtk_label_new("Active Cursor Pack: Adwaita (24px)");
    gtk_label_set_xalign(GTK_LABEL(hs->cursor_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_status_lbl), "hs-row-sub");
    hs->cursor_size_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->cursor_size_combo), "24 px (Normal)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->cursor_size_combo), "32 px (Medium)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->cursor_size_combo), "48 px (Large)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->cursor_size_combo),
        hs->cursor_size >= 48 ? 2 : (hs->cursor_size >= 32 ? 1 : 0));
    g_signal_connect(hs->cursor_size_combo, "changed", G_CALLBACK(on_cursor_size_changed), hs);
    gtk_box_pack_start(GTK_BOX(csz_row), hs->cursor_status_lbl, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(csz_row), hs->cursor_size_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(cur_pg), csz_row, FALSE, FALSE, 0);

    GtkWidget *csc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(csc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(csc, -1, 140);
    hs->cursor_list_box = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->cursor_list_box), "hs-pack-list");
    g_signal_connect(hs->cursor_list_box, "row-selected", G_CALLBACK(on_cursor_row_selected), hs);
    gtk_container_add(GTK_CONTAINER(csc), hs->cursor_list_box);
    gtk_box_pack_start(GTK_BOX(cur_pg), csc, TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(nb), cur_pg, gtk_label_new("Cursors"));
    gtk_box_pack_start(GTK_BOX(inner), nb, FALSE, FALSE, 0);

    /* 5. System Font */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("System Font"), FALSE, FALSE, 0);
    GtkWidget *c4 = hs_make_card();
    GtkWidget *frow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(frow), hs_make_row_text("Interface Font & Size", "Applies to menus, apps & desktop"), TRUE, TRUE, 0);
    hs->font_combo = gtk_combo_box_text_new();
    const char *fonts[6] = { "DejaVu Sans 9", "DejaVu Sans 10", "DejaVu Sans 11", "DejaVu Sans 12", "Sans 10", "Sans 11" };
    int f_active = 1;
    for (int i = 0; i < 6; i++) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->font_combo), fonts[i]);
        if (strcasecmp(hs->font_name, fonts[i]) == 0) f_active = i;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->font_combo), f_active);
    g_signal_connect(hs->font_combo, "changed", G_CALLBACK(on_font_changed), hs);
    gtk_box_pack_end(GTK_BOX(frow), hs->font_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c4), frow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c4, FALSE, FALSE, 0);

    hs_refresh_icon_and_cursor_lists(hs);
    return page;
}
