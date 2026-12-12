/*
 * Hikmah Settings (hikmah-settings / settings) — Phase 6 Complete Responsive Settings App
 *
 * Features:
 *   - Responsive Android-style layout:
 *       * Wide (>= 720px): 2-pane split (Left Settings List | Right Native/Embedded Content)
 *       * Narrow (< 720px): Android single-pane list -> click opens page with Top Bar (<- Back + Title)
 *   - Strict Theme Lock: Adwaita (Light) & Adwaita-dark (Dark) ONLY
 *   - Default Icon Pack: Tango (protected) + Smart Auto Light/Dark Icon Pairing
 *   - Native Embedding of ALL XFCE4 Settings Manager modules via GtkSocket (--socket-id=<XID>)
 *     (excluding xfce4-appearance-settings & xfce4-panel so Theme Lock & Hikmah Shell stay intact!)
 */

#include "hikmah-settings.h"

/* ==================== SHARED UTILITIES ==================== */
void hs_spawn_bg(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[4] = { (gchar *)"/bin/sh", (gchar *)"-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

void hs_run_capture(const char *cmd, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = 0;
    FILE *fp = popen(cmd, "r");
    if (!fp) return;
    size_t n = fread(out, 1, out_sz - 1, fp);
    out[n] = 0;
    pclose(fp);
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) out[--n] = 0;
}

void hs_ensure_dirs(HikmahSettings *hs) {
    char d1[600], d2[640], d3[640];
    snprintf(d1, sizeof(d1), "%s/.config", hs->home_dir);
    snprintf(d2, sizeof(d2), "%s/.config/hikmah", hs->home_dir);
    snprintf(d3, sizeof(d3), "%s/.config/gtk-3.0", hs->home_dir);
    mkdir(d1, 0700);
    mkdir(d2, 0700);
    mkdir(d3, 0700);
}

void hs_show_alert(HikmahSettings *hs, GtkMessageType type, const char *title, const char *msg) {
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(hs->win), GTK_DIALOG_MODAL, type, GTK_BUTTONS_OK, "%s", title);
    g_object_set(G_OBJECT(dlg), "secondary-text", msg, NULL);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

GtkWidget *hs_make_icon(const char *name, int px) {
    const char *fb = (name && name[0]) ? name : "preferences-system-symbolic";
    GtkWidget *img = gtk_image_new_from_icon_name(fb, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(img), px);
    return img;
}

/* ==================== SMART AUTO LIGHT/DARK ICON PAIRING ==================== */
static bool icon_dir_exists(HikmahSettings *hs, const char *name, char *matched_out, size_t out_sz) {
    const char *roots[2];
    char user_dir[640];
    snprintf(user_dir, sizeof(user_dir), "%s/.local/share/icons", hs->home_dir);
    roots[0] = user_dir;
    roots[1] = "/usr/share/icons";

    for (int r = 0; r < 2; r++) {
        DIR *d = opendir(roots[r]);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            if (strcasecmp(de->d_name, name) == 0) {
                char idx[768];
                snprintf(idx, sizeof(idx), "%s/%s/index.theme", roots[r], de->d_name);
                if (access(idx, R_OK) == 0) {
                    if (matched_out && out_sz > 0) snprintf(matched_out, out_sz, "%s", de->d_name);
                    closedir(d);
                    return true;
                }
            }
        }
        closedir(d);
    }
    return false;
}

static void strip_variant_suffix(const char *in, char *base, size_t sz) {
    snprintf(base, sz, "%s", in ? in : DEFAULT_ICON_THEME);
    const char *sufs[6] = { "-Dark", "-dark", "-Light", "-light", "Dark", "Light" };
    for (int i = 0; i < 6; i++) {
        size_t bl = strlen(base), sl = strlen(sufs[i]);
        if (bl > sl && strcasecmp(base + bl - sl, sufs[i]) == 0) {
            base[bl - sl] = 0;
            return;
        }
    }
}

void hs_resolve_smart_icon_theme(HikmahSettings *hs) {
    if (!hs->icon_theme_pref[0]) snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);

    char base[128], cand[160], found[128];
    strip_variant_suffix(hs->icon_theme_pref, base, sizeof(base));

    if (hs->dark_theme) {
        const char *dark_cands[3] = { "-Dark", "-dark", "Dark" };
        for (int i = 0; i < 3; i++) {
            snprintf(cand, sizeof(cand), "%s%s", base, dark_cands[i]);
            if (icon_dir_exists(hs, cand, found, sizeof(found))) {
                snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found);
                return;
            }
        }
        /* No dark variant -> keep user's selected pack cleanly */
        if (icon_dir_exists(hs, hs->icon_theme_pref, found, sizeof(found))) {
            snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found);
            return;
        }
    } else {
        const char *light_cands[4] = { "", "-Light", "-light", "Light" };
        for (int i = 0; i < 4; i++) {
            snprintf(cand, sizeof(cand), "%s%s", base, light_cands[i]);
            if (icon_dir_exists(hs, cand, found, sizeof(found))) {
                snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found);
                return;
            }
        }
        if (icon_dir_exists(hs, hs->icon_theme_pref, found, sizeof(found))) {
            snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found);
            return;
        }
    }

    /* Final fallback: Default Tango (or Adwaita if Tango not yet installed) */
    if (icon_dir_exists(hs, DEFAULT_ICON_THEME, found, sizeof(found))) {
        snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found);
    } else {
        snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "Adwaita");
    }
}

/* ==================== CONFIG LOAD, SAVE & STRICT THEME ENFORCEMENT ==================== */
void hs_load_config(HikmahSettings *hs) {
    hs->dark_theme = true;
    hs->use_custom_color = false;
    snprintf(hs->custom_color, sizeof(hs->custom_color), "#161b22");
    hs->locked = false;
    hs->enable_hover_peek = true;
    hs->dnd_enabled = false;
    hs->power_mode = 1;
    hs->eye_comfort_on = false;
    hs->airplane_on = false;
    hs->location_on = false;
    snprintf(hs->hotspot_ssid, sizeof(hs->hotspot_ssid), "Hikmah-Hotspot");
    snprintf(hs->hotspot_pass, sizeof(hs->hotspot_pass), "hikmah1234");
    snprintf(hs->hotspot_sec,  sizeof(hs->hotspot_sec),  "WPA2-PSK");

    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);
    snprintf(hs->cursor_theme,    sizeof(hs->cursor_theme),    "%s", DEFAULT_CURSOR_THEME);
    hs->cursor_size = 24;
    snprintf(hs->font_name,       sizeof(hs->font_name),       "DejaVu Sans 10");
    snprintf(hs->wallpaper,       sizeof(hs->wallpaper),       "%s", DEFAULT_WALLPAPER);
    hs->wallpaper_style = 5;

    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", hs->home_dir);
    FILE *f = fopen(path, "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (strncmp(line, "THEME=", 6) == 0) hs->dark_theme = (strcasecmp(line + 6, "light") != 0);
            else if (strncmp(line, "USE_CUSTOM_COLOR=", 17) == 0) hs->use_custom_color = (atoi(line + 17) != 0);
            else if (strncmp(line, "CUSTOM_COLOR=", 13) == 0 && line[13] == '#') snprintf(hs->custom_color, sizeof(hs->custom_color), "%.15s", line + 13);
            else if (strncmp(line, "LOCKED=", 7) == 0) hs->locked = (atoi(line + 7) != 0);
            else if (strncmp(line, "HOVER_PEEK=", 11) == 0) hs->enable_hover_peek = (atoi(line + 11) != 0);
            else if (strncmp(line, "DND=", 4) == 0) hs->dnd_enabled = (atoi(line + 4) != 0);
            else if (strncmp(line, "POWER_MODE=", 11) == 0) hs->power_mode = atoi(line + 11);
            else if (strncmp(line, "EYE_COMFORT=", 12) == 0) hs->eye_comfort_on = (atoi(line + 12) != 0);
            else if (strncmp(line, "AIRPLANE=", 9) == 0) hs->airplane_on = (atoi(line + 9) != 0);
            else if (strncmp(line, "LOCATION=", 9) == 0) hs->location_on = (atoi(line + 9) != 0);
            else if (strncmp(line, "HOTSPOT_SSID=", 13) == 0 && line[13]) snprintf(hs->hotspot_ssid, sizeof(hs->hotspot_ssid), "%.63s", line + 13);
            else if (strncmp(line, "HOTSPOT_PASS=", 13) == 0 && line[13]) snprintf(hs->hotspot_pass, sizeof(hs->hotspot_pass), "%.63s", line + 13);
            else if (strncmp(line, "HOTSPOT_SEC=", 12) == 0 && line[12]) snprintf(hs->hotspot_sec, sizeof(hs->hotspot_sec), "%.31s", line + 12);
            else if (strncmp(line, "ICON_THEME=", 11) == 0 && line[11]) snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%.127s", line + 11);
            else if (strncmp(line, "CURSOR_THEME=", 13) == 0 && line[13]) snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%.127s", line + 13);
            else if (strncmp(line, "CURSOR_SIZE=", 12) == 0) { int s = atoi(line + 12); if (s >= 16 && s <= 64) hs->cursor_size = s; }
            else if (strncmp(line, "FONT_NAME=", 10) == 0 && line[10]) snprintf(hs->font_name, sizeof(hs->font_name), "%.127s", line + 10);
            else if (strncmp(line, "WALLPAPER=", 10) == 0 && line[10]) snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%.511s", line + 10);
            else if (strncmp(line, "WALLPAPER_STYLE=", 16) == 0) hs->wallpaper_style = atoi(line + 16);
        }
        fclose(f);
    }
    hs_resolve_smart_icon_theme(hs);
}

void hs_save_and_enforce(HikmahSettings *hs) {
    hs_ensure_dirs(hs);
    hs_resolve_smart_icon_theme(hs);

    /* 1. Save unified Hikmah config */
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", hs->home_dir);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "THEME=%s\n", hs->dark_theme ? "dark" : "light");
        fprintf(f, "USE_CUSTOM_COLOR=%d\n", hs->use_custom_color ? 1 : 0);
        fprintf(f, "CUSTOM_COLOR=%s\n", hs->custom_color);
        fprintf(f, "LOCKED=%d\n", hs->locked ? 1 : 0);
        fprintf(f, "HOVER_PEEK=%d\n", hs->enable_hover_peek ? 1 : 0);
        fprintf(f, "DND=%d\n", hs->dnd_enabled ? 1 : 0);
        fprintf(f, "POWER_MODE=%d\n", hs->power_mode);
        fprintf(f, "EYE_COMFORT=%d\n", hs->eye_comfort_on ? 1 : 0);
        fprintf(f, "AIRPLANE=%d\n", hs->airplane_on ? 1 : 0);
        fprintf(f, "LOCATION=%d\n", hs->location_on ? 1 : 0);
        fprintf(f, "HOTSPOT_SSID=%s\n", hs->hotspot_ssid);
        fprintf(f, "HOTSPOT_PASS=%s\n", hs->hotspot_pass);
        fprintf(f, "HOTSPOT_SEC=%s\n", hs->hotspot_sec);
        fprintf(f, "ICON_THEME=%s\n", hs->icon_theme_pref);
        fprintf(f, "CURSOR_THEME=%s\n", hs->cursor_theme);
        fprintf(f, "CURSOR_SIZE=%d\n", hs->cursor_size);
        fprintf(f, "FONT_NAME=%s\n", hs->font_name);
        fprintf(f, "WALLPAPER=%s\n", hs->wallpaper);
        fprintf(f, "WALLPAPER_STYLE=%d\n", hs->wallpaper_style);
        fclose(f);
    }

    /* 2. STRICT THEME LOCK: Enforce Adwaita or Adwaita-dark ONLY in GTK3 + XFCE xsettings! */
    const char *locked_gtk = hs->dark_theme ? "Adwaita-dark" : "Adwaita";
    char gini[680];
    snprintf(gini, sizeof(gini), "%s/.config/gtk-3.0/settings.ini", hs->home_dir);
    FILE *gf = fopen(gini, "w");
    if (gf) {
        fprintf(gf,
            "[Settings]\n"
            "gtk-theme-name=%s\n"
            "gtk-icon-theme-name=%s\n"
            "gtk-cursor-theme-name=%s\n"
            "gtk-cursor-theme-size=%d\n"
            "gtk-font-name=%s\n"
            "gtk-application-prefer-dark-theme=%d\n",
            locked_gtk, hs->icon_theme_active, hs->cursor_theme,
            hs->cursor_size, hs->font_name, hs->dark_theme ? 1 : 0);
        fclose(gf);
    }

    gchar *q_ico = g_shell_quote(hs->icon_theme_active);
    gchar *q_cur = g_shell_quote(hs->cursor_theme);
    gchar *q_fnt = g_shell_quote(hs->font_name);
    gchar *cmd = g_strdup_printf(
        "xfconf-query -c xsettings -p /Net/ThemeName -n -t string -s '%s' 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Net/IconThemeName -n -t string -s %s 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Gtk/CursorThemeName -n -t string -s %s 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Gtk/CursorThemeSize -n -t int -s %d 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Gtk/FontName -n -t string -s %s 2>/dev/null || true; "
        "pkill -USR1 hikmah-taskbar 2>/dev/null || true",
        locked_gtk, q_ico, q_cur, hs->cursor_size, q_fnt);
    hs_spawn_bg(cmd);
    g_free(cmd); g_free(q_ico); g_free(q_cur); g_free(q_fnt);

    /* Apply live to current Settings window too */
    GtkSettings *gs = gtk_settings_get_default();
    if (gs) {
        g_object_set(G_OBJECT(gs),
            "gtk-theme-name", locked_gtk,
            "gtk-icon-theme-name", hs->icon_theme_active,
            "gtk-cursor-theme-name", hs->cursor_theme,
            "gtk-cursor-theme-size", hs->cursor_size,
            "gtk-font-name", hs->font_name,
            "gtk-application-prefer-dark-theme", hs->dark_theme ? TRUE : FALSE,
            NULL);
    }
}

/* ==================== ANDROID-STYLE CLEAN ADWAITA CSS ==================== */
void hs_apply_app_css(HikmahSettings *hs) {
    bool dk = hs->dark_theme;
    const char *win_bg  = dk ? "#161b22" : "#f4f7fb";
    const char *side_bg = dk ? "#12171e" : "#e8eef5";
    const char *card_bg = dk ? "#1d2430" : "#ffffff";
    const char *inp_bg  = dk ? "#0d1117" : "#ffffff";
    const char *btn_bg  = dk ? "#263040" : "#eef3f9";
    const char *btn_hov = dk ? "#313e52" : "#dce6f2";
    const char *bdr     = dk ? "#2e3847" : "#cad5e2";
    const char *fg      = dk ? "#e6edf3" : "#141b24";
    const char *fg_sub  = dk ? "#9aa7b8" : "#4e5d6f";
    const char *accent  = dk ? "#3b82f6" : "#1d6fd8";

    gchar *css = g_strdup_printf(
        "#hikmah-settings-win { background-color: %s; color: %s; background-image: none; }\n"
        "#hikmah-settings-win button { background-image: none; text-shadow: none; -gtk-icon-shadow: none; outline: none; }\n"
        "#hs-topbar { background-color: %s; border-bottom: 1px solid %s; padding: 6px 10px; }\n"
        "#hs-back-btn { padding: 4px 10px; border-radius: 6px; background-color: %s; border: 1px solid %s; color: %s; font-weight: 700; box-shadow: none; }\n"
        "#hs-back-btn:hover { background-color: %s; }\n"
        ".hs-top-title { font-size: 14px; font-weight: 700; color: %s; }\n"
        "#hs-sidebar-wrap { background-color: %s; border-right: 1px solid %s; }\n"
        "#hs-search { background-image: none; background-color: %s; color: %s; border: 1px solid %s; border-radius: 8px; padding: 6px 10px; font-size: 12px; box-shadow: none; }\n"
        "#hs-nav-list { background-color: transparent; padding: 4px 6px; }\n"
        "#hs-nav-list row { border-radius: 8px; padding: 7px 10px; margin: 2px 0; color: %s; }\n"
        "#hs-nav-list row:hover { background-color: %s; }\n"
        "#hs-nav-list row:selected { background-color: %s; color: #ffffff; }\n"
        "#hs-nav-list row:selected label { color: #ffffff; }\n"
        ".hs-nav-hdr { font-size: 10px; font-weight: 700; color: %s; padding: 8px 10px 2px 10px; }\n"
        ".hs-nav-title { font-size: 12.5px; font-weight: 600; color: %s; }\n"
        ".hs-nav-sub { font-size: 10px; color: %s; }\n"
        ".hs-page-title { font-size: 20px; font-weight: 700; color: %s; }\n"
        ".hs-page-sub { font-size: 11.5px; color: %s; margin-bottom: 4px; }\n"
        ".hs-group-lbl { font-size: 11.5px; font-weight: 700; color: %s; margin-top: 8px; margin-bottom: 2px; }\n"
        ".hs-card { background-color: %s; border: 1px solid %s; border-radius: 10px; padding: 12px 14px; }\n"
        ".hs-row-title { font-size: 12.5px; font-weight: 600; color: %s; }\n"
        ".hs-row-sub { font-size: 11px; color: %s; }\n"
        ".hs-sep { background-color: %s; min-height: 1px; margin: 8px 0; }\n"
        ".hs-btn { padding: 6px 12px; border-radius: 6px; background-color: %s; border: 1px solid %s; color: %s; font-size: 11.5px; font-weight: 600; box-shadow: none; }\n"
        ".hs-btn:hover { background-color: %s; border-color: %s; }\n"
        ".hs-btn.primary { background-color: %s; border-color: %s; color: #ffffff; }\n"
        ".hs-btn.danger:hover { background-color: #c93b3b; border-color: #c93b3b; color: #ffffff; }\n"
        ".hs-theme-card { padding: 12px 14px; border-radius: 8px; background-color: %s; border: 2px solid %s; color: %s; font-weight: 700; box-shadow: none; }\n"
        ".hs-theme-card.selected { border-color: %s; background-color: %s; }\n"
        ".hs-pack-list { background-color: %s; border: 1px solid %s; border-radius: 6px; }\n"
        ".hs-pack-list row { padding: 6px 10px; }\n"
        ".hs-pack-list row:selected { background-color: %s; color: #ffffff; }\n"
        ".hs-pack-list row:selected label { color: #ffffff; }\n"
        ".hs-badge { font-size: 10px; font-weight: 700; padding: 2px 7px; border-radius: 10px; background-color: %s; color: #ffffff; }\n",
        win_bg, fg,
        side_bg, bdr,
        btn_bg, bdr, fg, btn_hov,
        fg,
        side_bg, bdr,
        inp_bg, fg, bdr,
        fg, btn_bg, accent,
        fg_sub, fg, fg_sub,
        fg, fg_sub, accent,
        card_bg, bdr,
        fg, fg_sub,
        bdr,
        btn_bg, bdr, fg, btn_hov, accent,
        accent, accent,
        btn_bg, bdr, fg,
        accent, dk ? "#1e3a5f" : "#dbeafe",
        inp_bg, bdr, accent, accent
    );

    if (!hs->css_provider) {
        hs->css_provider = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(hs->css_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        }
    }
    gtk_css_provider_load_from_data(hs->css_provider, css, -1, NULL);
    g_free(css);

    if (hs->dark_card_btn && hs->light_card_btn) {
        GtkStyleContext *dsc = gtk_widget_get_style_context(hs->dark_card_btn);
        GtkStyleContext *lsc = gtk_widget_get_style_context(hs->light_card_btn);
        if (hs->dark_theme) { gtk_style_context_add_class(dsc, "selected"); gtk_style_context_remove_class(lsc, "selected"); }
        else { gtk_style_context_remove_class(dsc, "selected"); gtk_style_context_add_class(lsc, "selected"); }
    }
}

/* ==================== SHARED UI BUILDERS ==================== */
GtkWidget *hs_make_group_lbl(const char *text) {
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-group-lbl");
    return l;
}

GtkWidget *hs_make_card(void) {
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "hs-card");
    return b;
}

void hs_add_card_sep(GtkWidget *card) {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "hs-sep");
    gtk_box_pack_start(GTK_BOX(card), sep, FALSE, FALSE, 0);
}

GtkWidget *hs_make_row_text(const char *title, const char *sub) {
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *t = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(t), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(t), "hs-row-title");
    gtk_box_pack_start(GTK_BOX(col), t, FALSE, FALSE, 0);
    if (sub && sub[0]) {
        GtkWidget *s = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(s), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(s), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(s), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(col), s, FALSE, FALSE, 0);
    }
    return col;
}

GtkWidget *hs_make_switch_row(const char *title, const char *sub, bool active, GCallback cb, gpointer data) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(row), hs_make_row_text(title, sub), TRUE, TRUE, 0);
    GtkWidget *sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), active ? TRUE : FALSE);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "state-set", cb, data);
    gtk_box_pack_end(GTK_BOX(row), sw, FALSE, FALSE, 0);
    return row;
}

GtkWidget *hs_wrap_page(const char *title, const char *subtitle, GtkWidget **out_inner) {
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(inner), 18);
    gtk_container_add(GTK_CONTAINER(sc), inner);

    GtkWidget *tl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-page-title");
    gtk_box_pack_start(GTK_BOX(inner), tl, FALSE, FALSE, 0);

    if (subtitle && subtitle[0]) {
        GtkWidget *sl = gtk_label_new(subtitle);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(sl), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "hs-page-sub");
        gtk_box_pack_start(GTK_BOX(inner), sl, FALSE, FALSE, 0);
    }
    *out_inner = inner;
    return sc;
}

/* ==================== HARDWARE PROBE & XFCE PLUGGABLE MODULES SCANNER ==================== */
static void probe_hardware_presence(HikmahSettings *hs) {
    DIR *d;
    struct dirent *de;

    hs->has_wifi = false;
    d = opendir("/sys/class/net");
    if (d) {
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char wp[320];
            snprintf(wp, sizeof(wp), "/sys/class/net/%.200s/wireless", de->d_name);
            if (access(wp, F_OK) == 0) { hs->has_wifi = true; break; }
        }
        closedir(d);
    }

    hs->has_bt = false;
    d = opendir("/sys/class/bluetooth");
    if (d) {
        while ((de = readdir(d)) != NULL) {
            if (strncmp(de->d_name, "hci", 3) == 0) { hs->has_bt = true; break; }
        }
        closedir(d);
    }

    hs->has_battery = false;
    d = opendir("/sys/class/power_supply");
    if (d) {
        while ((de = readdir(d)) != NULL) {
            if (strncmp(de->d_name, "BAT", 3) == 0) { hs->has_battery = true; break; }
        }
        closedir(d);
    }

    hs->has_brightness = false;
    d = opendir("/sys/class/backlight");
    if (d) {
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] != '.') { hs->has_brightness = true; break; }
        }
        closedir(d);
    }

    hs->has_location = (access("/dev/gps0", F_OK) == 0 || access("/dev/gnss0", F_OK) == 0);
}

static int cmp_xfce_mods(const void *a, const void *b) {
    return strcasecmp(((const XfceModule *)a)->name, ((const XfceModule *)b)->name);
}

static void scan_xfce_pluggable_modules(HikmahSettings *hs) {
    hs->xfce_count = 0;
    DIR *d = opendir("/usr/share/applications");
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && hs->xfce_count < MAX_XFCE_MODS) {
        size_t nlen = strlen(de->d_name);
        if (nlen < 9 || strcmp(de->d_name + nlen - 8, ".desktop") != 0) continue;

        /* STRICT LOCK: Never expose xfce4-appearance-settings (Theme Lock!) or xfce4-panel! */
        if (strcasestr(de->d_name, "appearance") != NULL ||
            strcasestr(de->d_name, "panel") != NULL ||
            strcasestr(de->d_name, "settings-manager") != NULL ||
            strcasestr(de->d_name, "hikmah-settings") != NULL) continue;

        char fpath[512];
        snprintf(fpath, sizeof(fpath), "/usr/share/applications/%.240s", de->d_name);
        FILE *f = fopen(fpath, "r");
        if (!f) continue;

        XfceModule m;
        memset(&m, 0, sizeof(m));
        snprintf(m.id, sizeof(m.id), "%.*s", (int)(nlen - 8), de->d_name);
        snprintf(m.icon, sizeof(m.icon), "preferences-system-symbolic");

        bool in_entry = false, is_xfce_setting = false;
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '[') { in_entry = (strcmp(line, "[Desktop Entry]") == 0); continue; }
            if (!in_entry) continue;
            if (strncmp(line, "Name=", 5) == 0 && !m.name[0]) snprintf(m.name, sizeof(m.name), "%.127s", line + 5);
            else if (strncmp(line, "Comment=", 8) == 0 && !m.comment[0]) snprintf(m.comment, sizeof(m.comment), "%.255s", line + 8);
            else if (strncmp(line, "Exec=", 5) == 0 && !m.exec[0]) snprintf(m.exec, sizeof(m.exec), "%.255s", line + 5);
            else if (strncmp(line, "Icon=", 5) == 0) snprintf(m.icon, sizeof(m.icon), "%.127s", line + 5);
            else if (strcmp(line, "X-XfcePluggable=true") == 0) m.pluggable = true;
            else if (strncmp(line, "Categories=", 11) == 0 && strstr(line, "X-XFCE-SettingsDialog") != NULL) is_xfce_setting = true;
        }
        fclose(f);

        if ((m.pluggable || is_xfce_setting) && m.name[0] && m.exec[0]) {
            /* Strip any % codes from Exec */
            for (char *p = m.exec; *p; p++) {
                if (p[0] == '%' && p[1] != '\0') { p[0] = ' '; p[1] = ' '; p++; }
            }
            hs->xfce_mods[hs->xfce_count++] = m;
        }
    }
    closedir(d);
    qsort(hs->xfce_mods, (size_t)hs->xfce_count, sizeof(XfceModule), cmp_xfce_mods);
}

/* ==================== NATIVE EMBEDDING OF XFCE SETTINGS VIA GtkSocket ==================== */
static void xfce_stop_embedded_child(HikmahSettings *hs) {
    if (hs->xfce_child_pid > 0) {
        kill((pid_t)hs->xfce_child_pid, SIGTERM);
        g_spawn_close_pid(hs->xfce_child_pid);
        hs->xfce_child_pid = 0;
    }
    if (hs->xfce_socket_wrap) {
        GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->xfce_socket_wrap));
        for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(ch);
    }
    hs->xfce_cur_socket = NULL;
}

typedef struct {
    HikmahSettings *hs;
    int mod_idx;
} XfceEmbedCtx;

static gboolean xfce_spawn_into_socket_idle(gpointer data) {
    XfceEmbedCtx *ctx = (XfceEmbedCtx *)data;
    HikmahSettings *hs = ctx->hs;
    int idx = ctx->mod_idx;
    g_free(ctx);

    if (!hs->xfce_cur_socket || idx < 0 || idx >= hs->xfce_count) return G_SOURCE_REMOVE;
    Window xid = gtk_socket_get_id(GTK_SOCKET(hs->xfce_cur_socket));
    if (!xid) return G_SOURCE_REMOVE;

    XfceModule *m = &hs->xfce_mods[idx];
    gchar *cmdline = m->pluggable
        ? g_strdup_printf("%s --socket-id=%lu", m->exec, (unsigned long)xid)
        : g_strdup(m->exec);

    gchar **argv = NULL;
    gint argc = 0;
    if (g_shell_parse_argv(cmdline, &argc, &argv, NULL) && argv) {
        GPid pid = 0;
        if (g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD,
                          NULL, NULL, &pid, NULL)) {
            hs->xfce_child_pid = pid;
        }
        g_strfreev(argv);
    }
    g_free(cmdline);
    return G_SOURCE_REMOVE;
}

static void embed_xfce_module(HikmahSettings *hs, int mod_idx) {
    if (mod_idx < 0 || mod_idx >= hs->xfce_count) return;
    xfce_stop_embedded_child(hs);

    XfceModule *m = &hs->xfce_mods[mod_idx];
    if (hs->xfce_hdr_lbl) gtk_label_set_text(GTK_LABEL(hs->xfce_hdr_lbl), m->name);

    GtkWidget *sock = gtk_socket_new();
    gtk_widget_set_hexpand(sock, TRUE);
    gtk_widget_set_vexpand(sock, TRUE);
    hs->xfce_cur_socket = sock;
    gtk_box_pack_start(GTK_BOX(hs->xfce_socket_wrap), sock, TRUE, TRUE, 0);
    gtk_widget_show_all(hs->xfce_socket_wrap);

    XfceEmbedCtx *ctx = g_new0(XfceEmbedCtx, 1);
    ctx->hs = hs;
    ctx->mod_idx = mod_idx;
    g_idle_add(xfce_spawn_into_socket_idle, ctx);
}

/* ==================== RESPONSIVE 2-PANE <-> ANDROID 1-PANE ENGINE ==================== */
static void update_responsive_layout(HikmahSettings *hs) {
    if (!hs->sidebar_wrap || !hs->right_wrap || !hs->top_bar) return;

    if (hs->narrow_mode) {
        if (hs->mobile_in_detail) {
            /* Narrow/Small window + Setting open -> Show Top Bar (<- Back + Title) + Full Right Pane! */
            gtk_widget_hide(hs->sidebar_wrap);
            gtk_widget_show(hs->top_bar);
            gtk_widget_show(hs->right_wrap);
            if (hs->top_title_lbl) gtk_label_set_text(GTK_LABEL(hs->top_title_lbl), hs->active_title);
        } else {
            /* Narrow/Small window + Home -> Full-width Android Settings List */
            gtk_widget_hide(hs->top_bar);
            gtk_widget_hide(hs->right_wrap);
            gtk_widget_set_hexpand(hs->sidebar_wrap, TRUE);
            gtk_widget_set_size_request(hs->sidebar_wrap, -1, -1);
            gtk_widget_show(hs->sidebar_wrap);
        }
    } else {
        /* Wide Horizontal Window -> Classic 2-Pane Split (Left List | Right Native Setting) */
        gtk_widget_hide(hs->top_bar);
        gtk_widget_set_hexpand(hs->sidebar_wrap, FALSE);
        gtk_widget_set_size_request(hs->sidebar_wrap, 250, -1);
        gtk_widget_show(hs->sidebar_wrap);
        gtk_widget_show(hs->right_wrap);
    }
}

static void on_win_size_allocate(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)w;
    HikmahSettings *hs = (HikmahSettings *)data;
    bool now_narrow = (alloc->width < 720);
    if (now_narrow != hs->narrow_mode) {
        hs->narrow_mode = now_narrow;
        update_responsive_layout(hs);
    }
}

static void on_back_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)data;
    hs->mobile_in_detail = false;
    xfce_stop_embedded_child(hs);
    update_responsive_layout(hs);
}

static gboolean on_win_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (hs->narrow_mode && hs->mobile_in_detail &&
        (ev->keyval == GDK_KEY_Escape || ((ev->state & GDK_MOD1_MASK) && ev->keyval == GDK_KEY_Left))) {
        on_back_clicked(NULL, hs);
        return TRUE;
    }
    return FALSE;
}

static void open_nav_entry(HikmahSettings *hs, int nav_idx, bool enter_mobile_detail) {
    if (nav_idx < 0 || nav_idx >= hs->nav_count) return;
    NavEntry *ne = &hs->navs[nav_idx];

    snprintf(hs->active_key,   sizeof(hs->active_key),   "%.127s", ne->key);
    snprintf(hs->active_title, sizeof(hs->active_title), "%.127s", ne->title);

    if (ne->is_xfce) {
        gtk_stack_set_visible_child_name(GTK_STACK(hs->page_stack), "xfce-embed");
        embed_xfce_module(hs, ne->xfce_idx);
    } else {
        xfce_stop_embedded_child(hs);
        gtk_stack_set_visible_child_name(GTK_STACK(hs->page_stack), ne->key);
    }

    if (enter_mobile_detail && hs->narrow_mode) {
        hs->mobile_in_detail = true;
    }
    update_responsive_layout(hs);
}

static void on_nav_row_activated(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (!row) return;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "nav-idx")) - 1;
    if (idx >= 0) open_nav_entry(hs, idx, true);
}

static void on_nav_row_selected(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    HikmahSettings *hs = (HikmahSettings *)data;
    if (!row || hs->narrow_mode) return; /* In wide mode, selection immediately shows right pane */
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "nav-idx")) - 1;
    if (idx >= 0) open_nav_entry(hs, idx, false);
}

static void on_search_changed(GtkEntry *e, gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    const char *q = gtk_entry_get_text(e);
    bool empty = (!q || !q[0]);

    for (int i = 0; i < hs->nav_count; i++) {
        NavEntry *ne = &hs->navs[i];
        if (!ne->row) continue;
        if (empty ||
            strcasestr(ne->title, q) != NULL ||
            strcasestr(ne->subtitle, q) != NULL ||
            strcasestr(ne->keywords, q) != NULL) {
            gtk_widget_show(ne->row);
        } else {
            gtk_widget_hide(ne->row);
        }
    }
}

static void add_sidebar_section_header(HikmahSettings *hs, const char *title) {
    GtkWidget *lbl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "hs-nav-hdr");
    gtk_container_add(GTK_CONTAINER(hs->nav_list), lbl);
    GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->nav_list));
    GtkWidget *lbr = GTK_WIDGET(g_list_last(ch)->data);
    g_list_free(ch);
    gtk_widget_set_sensitive(lbr, FALSE);
}

static void add_sidebar_item(HikmahSettings *hs, const char *key, const char *icon_name,
                             const char *title, const char *sub, const char *keywords,
                             bool is_xfce, int xfce_idx) {
    if (hs->nav_count >= MAX_NAV_ITEMS) return;
    int idx = hs->nav_count++;
    NavEntry *ne = &hs->navs[idx];
    memset(ne, 0, sizeof(*ne));
    snprintf(ne->key,      sizeof(ne->key),      "%.127s", key);
    snprintf(ne->title,    sizeof(ne->title),    "%.127s", title);
    snprintf(ne->subtitle, sizeof(ne->subtitle), "%.191s", sub ? sub : "");
    snprintf(ne->keywords, sizeof(ne->keywords), "%.255s", keywords ? keywords : "");
    ne->is_xfce = is_xfce;
    ne->xfce_idx = xfce_idx;

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *ic  = hs_make_icon(icon_name, 20);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget *tl  = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-nav-title");
    gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);
    if (sub && sub[0]) {
        GtkWidget *sl = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "hs-nav-sub");
        gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(row), ic, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);

    gtk_container_add(GTK_CONTAINER(hs->nav_list), row);
    GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->nav_list));
    GtkWidget *lbr = GTK_WIDGET(g_list_last(ch)->data);
    g_list_free(ch);
    ne->row = lbr;
    g_object_set_data(G_OBJECT(lbr), "nav-idx", GINT_TO_POINTER(idx + 1));
}

static void on_win_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    xfce_stop_embedded_child((HikmahSettings *)data);
    gtk_main_quit();
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    HikmahSettings hs;
    memset(&hs, 0, sizeof(hs));
    const char *un = g_get_user_name();
    const char *hd = g_get_home_dir();
    snprintf(hs.user_name, sizeof(hs.user_name), "%s", (un && un[0]) ? un : "admin");
    snprintf(hs.home_dir,  sizeof(hs.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(hs.os_pretty, sizeof(hs.os_pretty), "Hikmah OS 2.0 (Zahida)");
    {
        FILE *osf = fopen("/etc/os-release", "r");
        if (osf) {
            char line[256];
            while (fgets(line, sizeof(line), osf)) {
                if (strncmp(line, "PRETTY_NAME=", 12) == 0) {
                    char *v = line + 12;
                    v[strcspn(v, "\r\n")] = 0;
                    if (v[0] == '"') v++;
                    size_t l = strlen(v);
                    if (l > 0 && v[l - 1] == '"') v[l - 1] = 0;
                    if (v[0]) snprintf(hs.os_pretty, sizeof(hs.os_pretty), "%.95s", v);
                    break;
                }
            }
            fclose(osf);
        }
    }

    probe_hardware_presence(&hs);
    hs_load_config(&hs);
    scan_xfce_pluggable_modules(&hs);

    /* Main Window — Official Name: "Settings" */
    hs.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(hs.win, "hikmah-settings-win");
    gtk_window_set_title(GTK_WINDOW(hs.win), "Settings");
    gtk_window_set_default_size(GTK_WINDOW(hs.win), 880, 580);
    gtk_window_set_icon_name(GTK_WINDOW(hs.win), "preferences-system");
    g_signal_connect(hs.win, "destroy",         G_CALLBACK(on_win_destroy),       &hs);
    g_signal_connect(hs.win, "size-allocate",   G_CALLBACK(on_win_size_allocate), &hs);
    g_signal_connect(hs.win, "key-press-event", G_CALLBACK(on_win_key_press),     &hs);

    hs.root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(hs.win), hs.root_box);

    /* Narrow/Android Mode Top Bar (<- Back + Setting Title; auto-hidden on wide desktop!) */
    hs.top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(hs.top_bar, "hs-topbar");
    gtk_widget_set_no_show_all(hs.top_bar, TRUE);
    hs.back_btn = gtk_button_new_with_label("← Back");
    gtk_widget_set_name(hs.back_btn, "hs-back-btn");
    g_signal_connect(hs.back_btn, "clicked", G_CALLBACK(on_back_clicked), &hs);
    hs.top_title_lbl = gtk_label_new("Settings");
    gtk_label_set_xalign(GTK_LABEL(hs.top_title_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.top_title_lbl), "hs-top-title");
    gtk_box_pack_start(GTK_BOX(hs.top_bar), hs.back_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hs.top_bar), hs.top_title_lbl, TRUE, TRUE, 0);
    gtk_widget_show_all(hs.top_bar);
    gtk_widget_hide(hs.top_bar);
    gtk_box_pack_start(GTK_BOX(hs.root_box), hs.top_bar, FALSE, FALSE, 0);

    /* Main Responsive Horizontal Split */
    hs.content_split = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(hs.root_box), hs.content_split, TRUE, TRUE, 0);

    /* ---- LEFT PANE: Search + Complete Settings List ---- */
    hs.sidebar_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(hs.sidebar_wrap, "hs-sidebar-wrap");
    gtk_widget_set_size_request(hs.sidebar_wrap, 250, -1);

    GtkWidget *sbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(sbox), 8);
    hs.search_entry = gtk_entry_new();
    gtk_widget_set_name(hs.search_entry, "hs-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs.search_entry), "Search settings...");
    g_signal_connect(hs.search_entry, "changed", G_CALLBACK(on_search_changed), &hs);
    gtk_box_pack_start(GTK_BOX(sbox), hs.search_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.sidebar_wrap), sbox, FALSE, FALSE, 0);

    GtkWidget *nsc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(nsc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    hs.nav_list = gtk_list_box_new();
    gtk_widget_set_name(hs.nav_list, "hs-nav-list");
    g_signal_connect(hs.nav_list, "row-selected",  G_CALLBACK(on_nav_row_selected),  &hs);
    g_signal_connect(hs.nav_list, "row-activated", G_CALLBACK(on_nav_row_activated), &hs);
    gtk_container_add(GTK_CONTAINER(nsc), hs.nav_list);
    gtk_box_pack_start(GTK_BOX(hs.sidebar_wrap), nsc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.content_split), hs.sidebar_wrap, FALSE, FALSE, 0);

    /* ---- RIGHT PANE: Native Pages Stack + Embedded XFCE GtkSocket Host ---- */
    hs.right_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    hs.page_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hs.page_stack), GTK_STACK_TRANSITION_TYPE_NONE);
    gtk_box_pack_start(GTK_BOX(hs.right_wrap), hs.page_stack, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.content_split), hs.right_wrap, TRUE, TRUE, 0);

    /* Register Group 1: Hikmah Native Core Settings */
    add_sidebar_section_header(&hs, "SETTINGS");
    add_sidebar_item(&hs, "appearance", "preferences-desktop-theme-symbolic", "Appearance",
                     "Light/Dark, Wallpaper, Icons, Cursors", "theme dark light wallpaper icons cursors tango font", false, -1);
    add_sidebar_item(&hs, "taskbar", "preferences-desktop-symbolic", "Taskbar & Start Menu",
                     "Dock, Notifications, Shell Color", "taskbar dock start menu tint color lock peek dnd", false, -1);
    add_sidebar_item(&hs, "network", "network-wired-symbolic", "Network & Internet",
                     "Ethernet, Wi-Fi, Hotspot, Airplane", "network internet wifi ethernet ip dhcp hotspot airplane", false, -1);
    if (hs.has_bt) {
        add_sidebar_item(&hs, "bluetooth", "bluetooth-active-symbolic", "Bluetooth",
                         "Audio, Devices, Pairing", "bluetooth pair headphones speaker wireless", false, -1);
    }
    add_sidebar_item(&hs, "display", "video-display-symbolic", "Display & Sound",
                     "Resolution, Eye Comfort, Volume", "display screen resolution brightness eye comfort night light sound volume audio", false, -1);
    add_sidebar_item(&hs, "power", "battery-good-symbolic", "Power & Battery",
                     "Power Mode, Screen Timeout", "power battery saving performance sleep timeout", false, -1);
    add_sidebar_item(&hs, "accessibility", "preferences-desktop-accessibility-symbolic", "Accessibility",
                     "Large Text, Large Cursor", "accessibility vision text font size cursor zoom", false, -1);
    add_sidebar_item(&hs, "accounts", "system-users-symbolic", "Accounts & Privacy",
                     "Users, Password, chmod 700", "accounts user password privacy chmod 700 security", false, -1);
    add_sidebar_item(&hs, "time", "preferences-system-time-symbolic", "Time & Language",
                     "Clock, Time Zone, Region", "time date clock timezone ist language region", false, -1);
    add_sidebar_item(&hs, "updates", "software-update-available-symbolic", "Updates & Backup",
                     "Store Updates, Backup, Restart", "updates backup restore shell restart", false, -1);
    add_sidebar_item(&hs, "about", "help-about-symbolic", "About Device",
                     "Specs, Storage, Hikmah OS", "about specs storage disk cpu ram kernel version", false, -1);

    /* Add Native Pages to Stack */
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_appearance_page(&hs),    "appearance");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_taskbar_page(&hs),       "taskbar");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_network_page(&hs),       "network");
    if (hs.has_bt) gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_bluetooth_page(&hs), "bluetooth");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_display_sound_page(&hs), "display");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_power_page(&hs),         "power");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_accessibility_page(&hs), "accessibility");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_accounts_page(&hs),      "accounts");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_time_page(&hs),          "time");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_updates_page(&hs),       "updates");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_about_page(&hs),         "about");

    /* Embedded XFCE Settings Host Page (Single shared GtkSocket page!) */
    hs.xfce_page_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(hs.xfce_page_box), 12);
    hs.xfce_hdr_lbl = gtk_label_new("System Module");
    gtk_label_set_xalign(GTK_LABEL(hs.xfce_hdr_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.xfce_hdr_lbl), "hs-page-title");
    hs.xfce_socket_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(hs.xfce_page_box), hs.xfce_hdr_lbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(hs.xfce_page_box), hs.xfce_socket_wrap, TRUE, TRUE, 0);
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs.xfce_page_box, "xfce-embed");

    /* Register Group 2: ALL Native XFCE4 Settings Manager Modules (Embedded Inside Right Pane!) */
    if (hs.xfce_count > 0) {
        add_sidebar_section_header(&hs, "SYSTEM MODULES (XFCE)");
        for (int i = 0; i < hs.xfce_count; i++) {
            char xkey[160];
            snprintf(xkey, sizeof(xkey), "xfce:%s", hs.xfce_mods[i].id);
            add_sidebar_item(&hs, xkey, hs.xfce_mods[i].icon,
                             hs.xfce_mods[i].name, hs.xfce_mods[i].comment,
                             hs.xfce_mods[i].id, true, i);
        }
    }

    hs_apply_app_css(&hs);

    /* Deep-link CLI routing: hikmah-settings [appearance|taskbar|network|accounts|display|about] */
    int target_idx = 0;
    if (argc > 1 && argv[1][0]) {
        for (int i = 0; i < hs.nav_count; i++) {
            if (strcasecmp(hs.navs[i].key, argv[1]) == 0) { target_idx = i; break; }
        }
    }

    gtk_widget_show_all(hs.win);
    gtk_widget_hide(hs.top_bar);
    if (target_idx < hs.nav_count && hs.navs[target_idx].row) {
        gtk_list_box_select_row(GTK_LIST_BOX(hs.nav_list), GTK_LIST_BOX_ROW(hs.navs[target_idx].row));
        open_nav_entry(&hs, target_idx, false);
    }

    gtk_main();
    return 0;
}
