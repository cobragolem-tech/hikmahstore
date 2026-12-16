/*
 * Hikmah Settings v2.0.0 — Samsung One UI-Inspired Desktop Settings
 *
 * Key Highlights:
 *   - Clean One UI Rounded Card Groups + Colored Circular Category Badges + Top Search Bar
 *   - Smooth Slide Drill-Down Sub-Pages inside Right Pane (Connections -> Wi-Fi/BT/Hotspot,
 *     Apps -> App Info / Default Apps, Display -> Font/Timeout/Screen Saver,
 *     General Management -> Language/Date&Time/Mouse/Keyboard/Reset, About PC -> Software Info)
 *   - TRUE Whole-System Colour Palette Enforcement (fixes Thunar blue selection/borders via
 *     comprehensive GTK3/GTK4 CSS + ExoIconView/Thunar rules + live xfsettingsd theme reload!)
 *   - Native Embedded Official XFCE Modules (Accessibility, Power Manager, Display, Mouse, Keyboard)
 *     + Password Lock Gate on Window Manager & Window Manager Tweaks!
 */

#include "hikmah-settings.h"

/* ==================== CORE UTILITIES ==================== */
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
    char d1[600], d2[640], d3[640], d4[640], d5[640], d6[640];
    snprintf(d1, sizeof(d1), "%s/.config", hs->home_dir);
    snprintf(d2, sizeof(d2), "%s/.config/hikmah", hs->home_dir);
    snprintf(d3, sizeof(d3), "%s/.config/gtk-3.0", hs->home_dir);
    snprintf(d4, sizeof(d4), "%s/.config/gtk-4.0", hs->home_dir);
    snprintf(d5, sizeof(d5), "%s/.icons", hs->home_dir);
    snprintf(d6, sizeof(d6), "%s/.icons/default", hs->home_dir);
    mkdir(d1, 0700); mkdir(d2, 0700); mkdir(d3, 0700);
    mkdir(d4, 0700); mkdir(d5, 0700); mkdir(d6, 0700);
}

void hs_show_alert(HikmahSettings *hs, GtkMessageType type, const char *title, const char *msg) {
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(hs->win), GTK_DIALOG_MODAL, type, GTK_BUTTONS_OK, "%s", title);
    g_object_set(G_OBJECT(dlg), "secondary-text", msg, NULL);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

bool hs_verify_sudo_pass(const char *pass) {
    if (!pass || !pass[0]) return false;
    FILE *fp = popen("sudo -S -k -v 2>/dev/null", "w");
    if (!fp) return false;
    fprintf(fp, "%s\n", pass);
    int st = pclose(fp);
    return (st != -1 && WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

bool hs_prompt_password(HikmahSettings *hs, const char *title, const char *prompt, char *out_pw, size_t sz) {
    if (!out_pw || sz == 0) return false;
    out_pw[0] = 0;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(title, GTK_WINDOW(hs->win),
        GTK_DIALOG_MODAL, "Cancel", GTK_RESPONSE_CANCEL, "Confirm", GTK_RESPONSE_OK, NULL);
    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 14);
    GtkWidget *lbl = gtk_label_new(prompt);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    GtkWidget *ent = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(ent), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent), "Password...");
    gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), ent, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(area), box);
    gtk_widget_show_all(dlg);

    bool ok = false;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *txt = gtk_entry_get_text(GTK_ENTRY(ent));
        if (txt && txt[0]) { snprintf(out_pw, sz, "%s", txt); ok = true; }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

static GtkWidget *make_transparent_icon_slot(int px) {
    GtkWidget *sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(sp, px, px);
    gtk_widget_set_halign(sp, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(sp, GTK_ALIGN_CENTER);
    return sp;
}

static GtkIconTheme *get_adwaita_fallback_theme(void) {
    static GtkIconTheme *adw = NULL;
    if (!adw) {
        adw = gtk_icon_theme_new();
        gtk_icon_theme_set_custom_theme(adw, "Adwaita");
    }
    return adw;
}

static GtkWidget *try_load_named_icon(const char *cand, int px, bool badge_white) {
    if (!cand || !cand[0]) return NULL;

    /* 1. Try active icon family first (live dark/light recoloring via GTK3) */
    GtkIconTheme *def_th = gtk_icon_theme_get_default();
    if (def_th && gtk_icon_theme_has_icon(def_th, cand)) {
        GtkWidget *img = gtk_image_new_from_icon_name(cand, GTK_ICON_SIZE_MENU);
        gtk_image_set_pixel_size(GTK_IMAGE(img), px);
        return img;
    }

    /* 2. Fallback to official system Adwaita icon family (works even with Tango or custom .zip packs) */
    GtkIconTheme *adw = get_adwaita_fallback_theme();
    if (adw && gtk_icon_theme_has_icon(adw, cand)) {
        GtkIconInfo *info = gtk_icon_theme_lookup_icon(adw, cand, px, GTK_ICON_LOOKUP_FORCE_SIZE);
        if (info) {
            GdkPixbuf *pb = NULL;
            if (g_str_has_suffix(cand, "-symbolic")) {
                GdkRGBA fg = badge_white
                    ? (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 }
                    : (GdkRGBA){ 0.62, 0.69, 0.78, 1.0 };
                pb = gtk_icon_info_load_symbolic(info, &fg, NULL, NULL, NULL, NULL, NULL);
            } else {
                pb = gtk_icon_info_load_icon(info, NULL);
            }
            g_object_unref(info);
            if (pb) {
                GtkWidget *img = gtk_image_new_from_pixbuf(pb);
                g_object_unref(pb);
                return img;
            }
        }
    }
    return NULL;
}

static GtkWidget *hs_make_icon_internal(const char *name, int px, bool badge_white) {
    if (!name || !name[0]) return make_transparent_icon_slot(px);

    if (name[0] == '/' && access(name, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(name, px, px, TRUE, NULL);
        if (pb) {
            GtkWidget *img = gtk_image_new_from_pixbuf(pb);
            g_object_unref(pb);
            return img;
        }
    }

    GtkWidget *w = try_load_named_icon(name, px, badge_white);
    if (w) return w;

    /* Official Adwaita / Freedesktop symbolic aliases */
    if (strcmp(name, "preferences-desktop-appearance-symbolic") == 0 ||
        strcmp(name, "preferences-desktop-appearance-symbolic") == 0) {
        const char *cands[3] = { "preferences-desktop-appearance-symbolic", "applications-graphics-symbolic", "color-select-symbolic" };
        for (int i = 0; i < 3; i++) { w = try_load_named_icon(cands[i], px, badge_white); if (w) return w; }
    } else if (strcmp(name, "computer-symbolic") == 0 ||
               strcmp(name, "user-desktop-symbolic") == 0) {
        const char *cands[3] = { "computer-symbolic", "user-desktop-symbolic", "preferences-desktop-display-symbolic" };
        for (int i = 0; i < 3; i++) { w = try_load_named_icon(cands[i], px, badge_white); if (w) return w; }
    } else if (strcasestr(name, "airplane") != NULL) {
        const char *cands[2] = { "airplane-mode-symbolic", "airplane-mode" };
        for (int i = 0; i < 2; i++) { w = try_load_named_icon(cands[i], px, badge_white); if (w) return w; }
    }

    /* Non-symbolic fallback for regular installed app icons */
    size_t nlen = strlen(name);
    if (nlen > 9 && strcmp(name + nlen - 9, "-symbolic") == 0) {
        char alt[160];
        snprintf(alt, sizeof(alt), "%.*s", (int)(nlen - 9), name);
        w = try_load_named_icon(alt, px, badge_white);
        if (w) return w;
    }

    /* Truly missing icon -> clean transparent slot so text stays aligned with zero broken red-X */
    return make_transparent_icon_slot(px);
}

GtkWidget *hs_make_icon(const char *name, int px) {
    return hs_make_icon_internal(name, px, false);
}

GtkWidget *hs_make_nav_badge_icon(const char *icon_name, const char *bg_css_class) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(box, 30, 30);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    GtkStyleContext *sc = gtk_widget_get_style_context(box);
    gtk_style_context_add_class(sc, "hs-cat-dot");
    if (bg_css_class && bg_css_class[0]) gtk_style_context_add_class(sc, bg_css_class);
    GtkWidget *ic = hs_make_icon_internal(icon_name, 16, true);
    gtk_widget_set_halign(ic, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(ic, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(box), ic, TRUE, TRUE, 0);
    return box;
}

/* ==================== SMART ICON THEME AUTO-PAIRING ==================== */
static bool icon_dir_exists(HikmahSettings *hs, const char *name, char *matched_out, size_t out_sz) {
    const char *roots[2];
    char ud[640];
    snprintf(ud, sizeof(ud), "%s/.local/share/icons", hs->home_dir);
    roots[0] = ud; roots[1] = "/usr/share/icons";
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
                    closedir(d); return true;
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
        if (bl > sl && strcasecmp(base + bl - sl, sufs[i]) == 0) { base[bl - sl] = 0; return; }
    }
}

void hs_resolve_smart_icon_theme(HikmahSettings *hs) {
    if (!hs->icon_theme_pref[0]) snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);
    char base[128], cand[160], found[128];
    strip_variant_suffix(hs->icon_theme_pref, base, sizeof(base));
    if (hs->dark_theme) {
        const char *dc[3] = { "-Dark", "-dark", "Dark" };
        for (int i = 0; i < 3; i++) { snprintf(cand, sizeof(cand), "%s%s", base, dc[i]); if (icon_dir_exists(hs, cand, found, sizeof(found))) { snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found); return; } }
        if (icon_dir_exists(hs, hs->icon_theme_pref, found, sizeof(found))) { snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found); return; }
    } else {
        const char *lc[4] = { "", "-Light", "-light", "Light" };
        for (int i = 0; i < 4; i++) { snprintf(cand, sizeof(cand), "%s%s", base, lc[i]); if (icon_dir_exists(hs, cand, found, sizeof(found))) { snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found); return; } }
        if (icon_dir_exists(hs, hs->icon_theme_pref, found, sizeof(found))) { snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found); return; }
    }
    if (icon_dir_exists(hs, DEFAULT_ICON_THEME, found, sizeof(found))) snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "%.127s", found);
    else snprintf(hs->icon_theme_active, sizeof(hs->icon_theme_active), "Adwaita");
}

/* ==================== CONFIG LOAD / SAVE & TRUE WHOLE-SYSTEM COLOR PALETTE ENFORCEMENT ==================== */
void hs_load_config(HikmahSettings *hs) {
    hs->dark_theme = true;
    snprintf(hs->accent_color, sizeof(hs->accent_color), "%s", DEFAULT_ACCENT);
    hs->use_custom_color = false;
    snprintf(hs->custom_color, sizeof(hs->custom_color), "#161b22");
    hs->locked = false;
    hs->enable_hover_peek = true;
    hs->dnd_enabled = false;
    hs->power_mode = 1;
    hs->eye_comfort_on = false;
    hs->airplane_on = false;
    hs->location_on = false;
    hs->use_24h = false;
    hs->dim_wallpaper_dark = false;
    hs->screen_timeout_sec = 0;
    hs->screensaver_mode = 1;
    hs->desktop_icon_size = 48;
    hs->display_zoom_pct = 100;
    hs->brightness_pct = 100;
    snprintf(hs->hotspot_ssid, sizeof(hs->hotspot_ssid), "Hikmah-Hotspot");
    snprintf(hs->hotspot_pass, sizeof(hs->hotspot_pass), "hikmah1234");
    snprintf(hs->hotspot_sec,  sizeof(hs->hotspot_sec),  "WPA2-PSK");

    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);
    snprintf(hs->cursor_theme,    sizeof(hs->cursor_theme),    "%s", DEFAULT_CURSOR_THEME);
    hs->cursor_size = 24;
    snprintf(hs->font_family,     sizeof(hs->font_family),     "DejaVu Sans");
    hs->font_size = 10;
    snprintf(hs->font_name,       sizeof(hs->font_name),       "DejaVu Sans 10");
    snprintf(hs->wallpaper,       sizeof(hs->wallpaper),       "%s", DEFAULT_WALLPAPER);
    snprintf(hs->lock_wallpaper,  sizeof(hs->lock_wallpaper),  "%s", DEFAULT_WALLPAPER);
    hs->wallpaper_style = 5;

    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", hs->home_dir);
    FILE *f = fopen(path, "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (strncmp(line, "THEME=", 6) == 0) hs->dark_theme = (strcasecmp(line + 6, "light") != 0);
            else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#') snprintf(hs->accent_color, sizeof(hs->accent_color), "%.15s", line + 13);
            else if (strncmp(line, "USE_CUSTOM_COLOR=", 17) == 0) hs->use_custom_color = (atoi(line + 17) != 0);
            else if (strncmp(line, "CUSTOM_COLOR=", 13) == 0 && line[13] == '#') snprintf(hs->custom_color, sizeof(hs->custom_color), "%.15s", line + 13);
            else if (strncmp(line, "LOCKED=", 7) == 0) hs->locked = (atoi(line + 7) != 0);
            else if (strncmp(line, "HOVER_PEEK=", 11) == 0) hs->enable_hover_peek = (atoi(line + 11) != 0);
            else if (strncmp(line, "INTELLIGENT_AUTOHIDE=", 21) == 0) hs->intelligent_autohide = (atoi(line + 21) != 0);
            else if (strncmp(line, "DND=", 4) == 0) hs->dnd_enabled = (atoi(line + 4) != 0);
            else if (strncmp(line, "POWER_MODE=", 11) == 0) hs->power_mode = atoi(line + 11);
            else if (strncmp(line, "EYE_COMFORT=", 12) == 0) hs->eye_comfort_on = (atoi(line + 12) != 0);
            else if (strncmp(line, "AIRPLANE=", 9) == 0) hs->airplane_on = (atoi(line + 9) != 0);
            else if (strncmp(line, "USE_24H=", 8) == 0) hs->use_24h = (atoi(line + 8) != 0);
            else if (strncmp(line, "DIM_WALLPAPER=", 14) == 0) hs->dim_wallpaper_dark = (atoi(line + 14) != 0);
            else if (strncmp(line, "SCREEN_TIMEOUT=", 15) == 0) hs->screen_timeout_sec = atoi(line + 15);
            else if (strncmp(line, "SCREENSAVER_MODE=", 17) == 0) hs->screensaver_mode = atoi(line + 17);
            else if (strncmp(line, "DESKTOP_ICON_SIZE=", 18) == 0) hs->desktop_icon_size = atoi(line + 18);
            else if (strncmp(line, "DISPLAY_ZOOM=", 13) == 0) hs->display_zoom_pct = atoi(line + 13);
            else if (strncmp(line, "HOTSPOT_SSID=", 13) == 0 && line[13]) snprintf(hs->hotspot_ssid, sizeof(hs->hotspot_ssid), "%.63s", line + 13);
            else if (strncmp(line, "HOTSPOT_PASS=", 13) == 0 && line[13]) snprintf(hs->hotspot_pass, sizeof(hs->hotspot_pass), "%.63s", line + 13);
            else if (strncmp(line, "ICON_THEME=", 11) == 0 && line[11]) snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%.127s", line + 11);
            else if (strncmp(line, "CURSOR_THEME=", 13) == 0 && line[13]) snprintf(hs->cursor_theme, sizeof(hs->cursor_theme), "%.127s", line + 13);
            else if (strncmp(line, "CURSOR_SIZE=", 12) == 0) { int s = atoi(line + 12); if (s >= 16 && s <= 64) hs->cursor_size = s; }
            else if (strncmp(line, "FONT_NAME=", 10) == 0 && line[10]) {
                snprintf(hs->font_name, sizeof(hs->font_name), "%.127s", line + 10);
                char *sp = strrchr(hs->font_name, ' ');
                if (sp && isdigit((unsigned char)sp[1])) {
                    hs->font_size = atoi(sp + 1);
                    snprintf(hs->font_family, sizeof(hs->font_family), "%.*s", (int)(sp - hs->font_name), hs->font_name);
                }
            }
            else if (strncmp(line, "WALLPAPER=", 10) == 0 && line[10]) snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%.511s", line + 10);
            else if (strncmp(line, "LOCK_WALLPAPER=", 15) == 0 && line[15]) snprintf(hs->lock_wallpaper, sizeof(hs->lock_wallpaper), "%.511s", line + 15);
            else if (strncmp(line, "WALLPAPER_STYLE=", 16) == 0) hs->wallpaper_style = atoi(line + 16);
        }
        fclose(f);
    }
    hs_resolve_smart_icon_theme(hs);
}

void hs_save_and_enforce(HikmahSettings *hs) {
    hs_ensure_dirs(hs);
    hs_resolve_smart_icon_theme(hs);

    const char *accent     = hs->accent_color[0] ? hs->accent_color : DEFAULT_ACCENT;
    const char *locked_gtk = hs->dark_theme ? "Adwaita-dark" : "Adwaita";
    const char *wm_theme   = hs->dark_theme ? "Hikmah-Dark"  : "Hikmah-Light";

    /* 1. Unified Hikmah Config */
    char path[640];
    snprintf(path, sizeof(path), "%s/.config/hikmah/taskbar.conf", hs->home_dir);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "THEME=%s\n", hs->dark_theme ? "dark" : "light");
        fprintf(f, "ACCENT_COLOR=%s\n", accent);
        fprintf(f, "USE_CUSTOM_COLOR=%d\n", hs->use_custom_color ? 1 : 0);
        fprintf(f, "CUSTOM_COLOR=%s\n", hs->custom_color);
        fprintf(f, "LOCKED=%d\n", hs->locked ? 1 : 0);
        fprintf(f, "HOVER_PEEK=%d\n", hs->enable_hover_peek ? 1 : 0);
        fprintf(f, "INTELLIGENT_AUTOHIDE=%d\n", hs->intelligent_autohide ? 1 : 0);
        fprintf(f, "DND=%d\n", hs->dnd_enabled ? 1 : 0);
        fprintf(f, "POWER_MODE=%d\n", hs->power_mode);
        fprintf(f, "EYE_COMFORT=%d\n", hs->eye_comfort_on ? 1 : 0);
        fprintf(f, "AIRPLANE=%d\n", hs->airplane_on ? 1 : 0);
        fprintf(f, "USE_24H=%d\n", hs->use_24h ? 1 : 0);
        fprintf(f, "DIM_WALLPAPER=%d\n", hs->dim_wallpaper_dark ? 1 : 0);
        fprintf(f, "SCREEN_TIMEOUT=%d\n", hs->screen_timeout_sec);
        fprintf(f, "SCREENSAVER_MODE=%d\n", hs->screensaver_mode);
        fprintf(f, "DESKTOP_ICON_SIZE=%d\n", hs->desktop_icon_size);
        fprintf(f, "DISPLAY_ZOOM=%d\n", hs->display_zoom_pct);
        fprintf(f, "HOTSPOT_SSID=%s\n", hs->hotspot_ssid);
        fprintf(f, "HOTSPOT_PASS=%s\n", hs->hotspot_pass);
        fprintf(f, "HOTSPOT_SEC=%s\n", hs->hotspot_sec);
        fprintf(f, "ICON_THEME=%s\n", hs->icon_theme_pref);
        fprintf(f, "CURSOR_THEME=%s\n", hs->cursor_theme);
        fprintf(f, "CURSOR_SIZE=%d\n", hs->cursor_size);
        fprintf(f, "FONT_NAME=%s\n", hs->font_name);
        fprintf(f, "WALLPAPER=%s\n", hs->wallpaper);
        fprintf(f, "LOCK_WALLPAPER=%s\n", hs->lock_wallpaper);
        fprintf(f, "WALLPAPER_STYLE=%d\n", hs->wallpaper_style);
        fclose(f);
    }

    /* 2. Dynamic Live GTK3 Theme Ping-Pong (Hikmah-Live-A / B) -> Flips Thunar & ALL open GTK3 apps LIVE! */
    hs->theme_ping_pong = (hs->theme_ping_pong == 0) ? 1 : 0;
    const char *live_theme = hs->theme_ping_pong ? "Hikmah-Live-A" : "Hikmah-Live-B";
    const char *base_res   = hs->dark_theme
        ? "resource:///org/gtk/libgtk/theme/Adwaita/gtk-contained-dark.css"
        : "resource:///org/gtk/libgtk/theme/Adwaita/gtk-contained.css";

    char td0[600], td1[640], td2[680], td3[720], td4[760];
    snprintf(td0, sizeof(td0), "%s/.local", hs->home_dir);
    snprintf(td1, sizeof(td1), "%s/.local/share", hs->home_dir);
    snprintf(td2, sizeof(td2), "%s/.local/share/themes", hs->home_dir);
    snprintf(td3, sizeof(td3), "%s/.local/share/themes/%s", hs->home_dir, live_theme);
    snprintf(td4, sizeof(td4), "%s/gtk-3.0", td3);
    mkdir(td0, 0700); mkdir(td1, 0700); mkdir(td2, 0700); mkdir(td3, 0755); mkdir(td4, 0755);

    const char *tfiles[2] = { "%s/gtk.css", "%s/gtk-dark.css" };
    for (int i = 0; i < 2; i++) {
        char tf[800];
        snprintf(tf, sizeof(tf), tfiles[i], td4);
        FILE *fcss = fopen(tf, "w");
        if (fcss) {
            fprintf(fcss,
                "@import url(\"%s\");\n"
                "@define-color theme_selected_bg_color %s;\n"
                "@define-color theme_selected_fg_color #ffffff;\n"
                "@define-color accent_bg_color %s;\n"
                "@define-color accent_color %s;\n"
                "selection, *:selected, *:selected:focus,\n"
                "treeview.view:selected, treeview.view:selected:focus,\n"
                "iconview:selected, iconview:selected:focus,\n"
                ".thunar .standard-view .view:selected, .thunar .sidebar .view:selected,\n"
                ".thunar treeview.view:selected, .thunar iconview:selected,\n"
                "placessidebar row:selected, placessidebar row:selected:focus,\n"
                "flowboxchild:selected, list row:selected, listbox row:selected, row:selected {\n"
                "  background-color: %s; color: #ffffff;\n"
                "}\n"
                "rubberband, .rubberband, flowbox rubberband, treeview.view rubberband, .content-view rubberband {\n"
                "  border: 1px solid %s; background-color: alpha(%s, 0.22);\n"
                "}\n"
                "entry:focus, spinbutton:focus, combobox button:focus {\n"
                "  border-color: %s; outline-color: alpha(%s, 0.45);\n"
                "}\n"
                "check:checked, radio:checked, checkbutton check:checked, radiobutton radio:checked,\n"
                "switch:checked, switch:checked slider, button.suggested-action,\n"
                "progressbar progress, scale highlight, levelbar block.filled {\n"
                "  background-color: %s; border-color: %s;\n"
                "}\n"
                "menuitem:hover, modelbutton:hover, popover modelbutton:hover {\n"
                "  background-color: %s; color: #ffffff;\n"
                "}\n"
                "notebook > header tab:checked { box-shadow: inset 0 -2px %s; }\n",
                base_res,
                accent, accent, accent,
                accent,
                accent, accent,
                accent, accent,
                accent, accent,
                accent,
                accent);
            fclose(fcss);
        }
    }
    char stale_css[680];
    snprintf(stale_css, sizeof(stale_css), "%s/.config/gtk-3.0/gtk.css", hs->home_dir);
    unlink(stale_css);

    const char *ini_paths[2] = { "%s/.config/gtk-3.0/settings.ini", "%s/.config/gtk-4.0/settings.ini" };
    for (int i = 0; i < 2; i++) {
        char gini[680];
        snprintf(gini, sizeof(gini), ini_paths[i], hs->home_dir);
        FILE *gf = fopen(gini, "w");
        if (gf) {
            fprintf(gf,
                "[Settings]\ngtk-theme-name=%s\ngtk-icon-theme-name=%s\n"
                "gtk-cursor-theme-name=%s\ngtk-cursor-theme-size=%d\n"
                "gtk-font-name=%s\ngtk-application-prefer-dark-theme=0\n",
                i == 0 ? live_theme : locked_gtk, hs->icon_theme_active, hs->cursor_theme,
                hs->cursor_size, hs->font_name);
            fclose(gf);
        }
    }

    char g2[680];
    snprintf(g2, sizeof(g2), "%s/.gtkrc-2.0", hs->home_dir);
    FILE *f2 = fopen(g2, "w");
    if (f2) {
        fprintf(f2, "gtk-theme-name=\"%s\"\ngtk-icon-theme-name=\"%s\"\ngtk-cursor-theme-name=\"%s\"\ngtk-font-name=\"%s\"\n",
                locked_gtk, hs->icon_theme_active, hs->cursor_theme, hs->font_name);
        fclose(f2);
    }

    char ic_def[680];
    snprintf(ic_def, sizeof(ic_def), "%s/.icons/default/index.theme", hs->home_dir);
    FILE *fc = fopen(ic_def, "w");
    if (fc) { fprintf(fc, "[Icon Theme]\nInherits=%s\n", hs->cursor_theme); fclose(fc); }

    gchar *q_ico = g_shell_quote(hs->icon_theme_active);
    gchar *q_cur = g_shell_quote(hs->cursor_theme);
    gchar *q_fnt = g_shell_quote(hs->font_name);
    gchar *cmd = g_strdup_printf(
        "(pgrep -u \"$USER\" -x xfsettingsd >/dev/null 2>&1 || (nohup xfsettingsd --daemon >/dev/null 2>&1 &)); "
        "xfconf-query -c xsettings -p /Net/ThemeName -n -t string -s '%s' 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Net/IconThemeName -n -t string -s %s 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Gtk/CursorThemeName -n -t string -s %s 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Gtk/CursorThemeSize -n -t int -s %d 2>/dev/null || true; "
        "xfconf-query -c xsettings -p /Gtk/FontName -n -t string -s %s 2>/dev/null || true; "
        "xfconf-query -c xfwm4 -p /general/title_font -n -t string -s %s 2>/dev/null || true; "
        "if [ -d '/usr/share/themes/%s/xfwm4' ]; then "
        "  xfconf-query -c xfwm4 -p /general/theme -n -t string -s '%s' 2>/dev/null || true; "
        "fi; "
        "if command -v gsettings >/dev/null 2>&1; then "
        "  gsettings set org.gnome.desktop.interface gtk-theme '%s' 2>/dev/null || true; "
        "  gsettings set org.gnome.desktop.interface icon-theme %s 2>/dev/null || true; "
        "  gsettings set org.gnome.desktop.interface cursor-theme %s 2>/dev/null || true; "
        "  gsettings set org.gnome.desktop.interface font-name %s 2>/dev/null || true; "
        "  gsettings set org.gnome.desktop.interface color-scheme '%s' 2>/dev/null || true; "
        "fi; "
        "pkill -USR1 hikmah-taskbar 2>/dev/null || true",
        live_theme, q_ico, q_cur, hs->cursor_size, q_fnt, q_fnt,
        wm_theme, wm_theme,
        live_theme, q_ico, q_cur, q_fnt, hs->dark_theme ? "prefer-dark" : "default");
    hs_spawn_bg(cmd);
    g_free(cmd); g_free(q_ico); g_free(q_cur); g_free(q_fnt);

    GtkSettings *gs = gtk_settings_get_default();
    if (gs) {
        g_object_set(G_OBJECT(gs),
            "gtk-theme-name", live_theme,
            "gtk-icon-theme-name", hs->icon_theme_active,
            "gtk-cursor-theme-name", hs->cursor_theme,
            "gtk-cursor-theme-size", hs->cursor_size,
            "gtk-font-name", hs->font_name,
            "gtk-application-prefer-dark-theme", FALSE,
            NULL);
    }
}

/* ==================== SAMSUNG ONE UI POLISHED CSS (ROUNDED CARDS + COLOR BADGES + CHAMELEON SCROLLBARS) ==================== */
void hs_apply_app_css(HikmahSettings *hs) {
    bool dk = hs->dark_theme;
    const char *win_bg  = dk ? "#0d1117" : "#f2f5f9";
    const char *side_bg = dk ? "#12171f" : "#e9eef5";
    const char *card_bg = dk ? "#1a202c" : "#ffffff";
    const char *inp_bg  = dk ? "#161b24" : "#ffffff";
    const char *btn_bg  = dk ? "#252e3d" : "#edf2f8";
    const char *btn_hov = dk ? "#303c4f" : "#dde7f3";
    const char *bdr     = dk ? "#2a3342" : "#d0dae6";
    const char *fg      = dk ? "#eef3f9" : "#111822";
    const char *fg_sub  = dk ? "#95a4b8" : "#526277";
    const char *accent  = hs->accent_color[0] ? hs->accent_color : DEFAULT_ACCENT;
    const char *sb_th   = dk ? "rgba(255, 255, 255, 0.24)" : "rgba(20, 30, 45, 0.26)";

    gchar *css = g_strdup_printf(
        "#hikmah-settings-win { background-color: %s; color: %s; background-image: none; }\n"
        "#hikmah-settings-win button { background-image: none; text-shadow: none; -gtk-icon-shadow: none; outline: none; }\n"
        "#hs-topbar { background-color: %s; border-bottom: 1px solid %s; padding: 8px 12px; }\n"
        "#hs-back-btn, .hs-sub-back { padding: 5px 12px; border-radius: 16px; background-color: %s; border: 1px solid %s; color: %s; font-weight: 700; box-shadow: none; }\n"
        "#hs-back-btn:hover, .hs-sub-back:hover { background-color: %s; }\n"
        ".hs-top-title { font-size: 15px; font-weight: 700; color: %s; }\n"
        "#hs-sidebar-wrap { background-color: %s; border-right: 1px solid %s; padding-top: 6px; }\n"
        "#hs-search-wrap { background-color: %s; border: 1px solid %s; border-radius: 18px; padding: 2px 6px; }\n"
        "#hs-search-wrap:focus-within { border-color: %s; }\n"
        ".hs-search-icon-btn { padding: 2px 6px; min-width: 24px; min-height: 24px; border-radius: 12px; background-color: transparent; border: none; color: %s; font-weight: 700; box-shadow: none; }\n"
        ".hs-search-icon-btn:hover { background-color: %s; }\n"
        "#hs-search { background-image: none; background-color: transparent; color: %s; border: none; border-radius: 16px; padding: 5px 6px; font-size: 12.5px; box-shadow: none; }\n"
        "entry.hs-field { background-image: none; background-color: %s; color: %s; border: 1px solid %s; border-radius: 12px; padding: 7px 12px; font-size: 12.5px; box-shadow: none; }\n"
        "entry.hs-field:focus { border-color: %s; }\n"
        "#hs-nav-list { background-color: transparent; padding: 4px 8px; }\n"
        "#hs-nav-list row { border-radius: 12px; padding: 8px 10px; margin: 2px 0; color: %s; }\n"
        "#hs-nav-list row:hover { background-color: %s; }\n"
        "#hs-nav-list row:selected { background-color: %s; color: #ffffff; }\n"
        "#hs-nav-list row:selected label { color: #ffffff; }\n"
        ".hs-nav-hr { background-color: %s; min-height: 1px; margin: 8px 10px; }\n"
        ".hs-nav-title { font-size: 13px; font-weight: 600; color: %s; }\n"
        ".hs-nav-sub { font-size: 10.5px; color: %s; }\n"
        /* One UI Colored Circular Category Badges */
        ".hs-cat-dot { border-radius: 15px; color: #ffffff; background-color: %s; }\n"
        ".cat-blue { background-color: #2563eb; }\n"
        ".cat-purple { background-color: #7c3aed; }\n"
        ".cat-orange { background-color: #ea580c; }\n"
        ".cat-lime { background-color: #65a30d; }\n"
        ".cat-pink { background-color: #db2777; }\n"
        ".cat-rose { background-color: #e11d48; }\n"
        ".cat-sky { background-color: #0284c7; }\n"
        ".cat-green { background-color: #16a34a; }\n"
        ".cat-indigo { background-color: #4f46e5; }\n"
        ".cat-teal { background-color: #0d9488; }\n"
        ".cat-amber { background-color: #d97706; }\n"
        ".cat-slate { background-color: #475569; }\n"
        /* One UI Rounded Cards & Drill-Down Rows */
        ".hs-page-title { font-size: 21px; font-weight: 700; color: %s; }\n"
        ".hs-page-sub { font-size: 11.5px; color: %s; margin-bottom: 4px; }\n"
        ".hs-group-lbl { font-size: 11.5px; font-weight: 700; color: %s; margin-top: 8px; margin-bottom: 2px; padding-left: 4px; }\n"
        ".hs-card { background-color: %s; border: 1px solid %s; border-radius: 14px; padding: 6px 8px; }\n"
        ".hs-row-title { font-size: 13px; font-weight: 600; color: %s; }\n"
        ".hs-row-sub { font-size: 11px; color: %s; }\n"
        ".hs-sep { background-color: %s; min-height: 1px; margin: 2px 6px; }\n"
        ".hs-drill-btn { padding: 6px 12px; margin: 0; border-radius: 10px; background-color: transparent; border: none; box-shadow: none; color: %s; }\n"
        ".hs-drill-btn:hover { background-color: %s; }\n"
        ".hs-drill-arr { font-size: 18px; font-weight: 700; color: %s; padding-left: 8px; padding-right: 2px; }\n"
        ".hs-btn { padding: 7px 14px; border-radius: 14px; background-color: %s; border: 1px solid %s; color: %s; font-size: 12px; font-weight: 600; box-shadow: none; }\n"
        ".hs-btn:hover { background-color: %s; border-color: %s; }\n"
        ".hs-btn.primary { background-color: %s; border-color: %s; color: #ffffff; }\n"
        ".hs-btn.danger:hover { background-color: #dc2626; border-color: #dc2626; color: #ffffff; }\n"
        ".hs-btn:disabled { opacity: 0.42; }\n"
        "#hikmah-settings-win progressbar trough { min-height: 10px; border-radius: 6px; }\n"
        "#hikmah-settings-win progressbar progress { min-height: 10px; border-radius: 6px; background-color: %s; }\n"
        ".hs-theme-card { padding: 16px 14px; border-radius: 14px; background-color: %s; border: 2px solid %s; color: %s; font-size: 13.5px; font-weight: 700; box-shadow: none; }\n"
        ".hs-theme-card.selected { border-color: %s; background-color: %s; color: #ffffff; }\n"
        ".hs-pack-list { background-color: %s; border: 1px solid %s; border-radius: 10px; }\n"
        ".hs-pack-list row { padding: 7px 10px; }\n"
        ".hs-pack-list row:selected { background-color: %s; color: #ffffff; }\n"
        ".hs-pack-list row:selected label { color: #ffffff; }\n"
        ".hs-badge { font-size: 10px; font-weight: 700; padding: 2px 8px; border-radius: 10px; background-color: %s; color: #ffffff; }\n"
        ".hs-err-lbl { font-size: 11.5px; font-weight: 600; color: #ef4444; }\n"
        ".hs-ok-lbl { color: #22c55e; font-weight: 700; }\n"
        "#hs-app-bottom-bar { background-color: transparent; border: none; }\n"
        "/* hs-v218-topbar */\n"
        "#hs-topbar { padding: 8px 12px; border-bottom: 1px solid rgba(148,163,184,0.18); }\n"
        "#hs-back-btn { padding: 6px 14px; border-radius: 10px; font-weight: 700; font-size: 13px; }\n"
        "#hikmah-settings-win scrollbar { background-color: transparent; border: none; min-width: 7px; min-height: 7px; -GtkScrollbar-has-backward-stepper: 0; -GtkScrollbar-has-forward-stepper: 0; }\n"
        "#hikmah-settings-win scrollbar.vertical trough { background-color: transparent; border: none; min-width: 7px; }\n"
        "#hikmah-settings-win scrollbar.horizontal trough { background-color: transparent; border: none; min-height: 7px; }\n"
        "#hikmah-settings-win scrollbar.vertical slider { background-color: %s; border: none; border-radius: 4px; min-width: 5px; min-height: 28px; margin: 1px; }\n"
        "#hikmah-settings-win scrollbar.horizontal slider { background-color: rgba(148,163,184,0.38); border: none; border-radius: 3px; min-width: 28px; min-height: 5px; margin: 1px; }\n"
        "#hikmah-settings-win scrollbar slider:hover, #hikmah-settings-win scrollbar slider:active { background-color: %s; }\n",
        win_bg, fg,
        side_bg, bdr,
        btn_bg, bdr, fg, btn_hov,
        fg,
        side_bg, bdr,
        inp_bg, bdr, accent, fg_sub, btn_bg, fg, inp_bg, fg, bdr, accent,
        fg, btn_bg, accent,
        bdr, fg, fg_sub,
        accent,
        fg, fg_sub, accent,
        card_bg, bdr,
        fg, fg_sub,
        bdr,
        fg, btn_bg, fg_sub,
        btn_bg, bdr, fg, btn_hov, accent,
        accent, accent,
        accent,
        btn_bg, bdr, fg,
        accent, accent,
        inp_bg, bdr, accent, accent,
        sb_th, accent
    );

    if (!hs->css_provider) {
        hs->css_provider = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(hs->css_provider), GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
        }
    }
    gtk_css_provider_load_from_data(hs->css_provider, css, -1, NULL);
    g_free(css);

    hs_palette_refresh_ui(hs);
    hs_power_refresh_ui(hs);
    if (hs->disp_dark_btn && hs->disp_light_btn) {
        GtkStyleContext *dsc = gtk_widget_get_style_context(hs->disp_dark_btn);
        GtkStyleContext *lsc = gtk_widget_get_style_context(hs->disp_light_btn);
        if (hs->dark_theme) { gtk_style_context_add_class(dsc, "selected"); gtk_style_context_remove_class(lsc, "selected"); }
        else { gtk_style_context_remove_class(dsc, "selected"); gtk_style_context_add_class(lsc, "selected"); }
    }
}

/* ==================== SHARED ONE UI BUILDERS ==================== */
GtkWidget *hs_make_group_lbl(const char *text) {
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "hs-group-lbl");
    return l;
}

GtkWidget *hs_make_card(void) {
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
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

GtkWidget *hs_make_icon_switch_row(const char *icon_name, const char *title, const char *sub,
                                   bool active, GCallback cb, gpointer data) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(row), "hs-switch-row");
    gtk_widget_set_margin_start(row, 12);
    gtk_widget_set_margin_end(row, 12);
    gtk_widget_set_margin_top(row, 6);
    gtk_widget_set_margin_bottom(row, 6);
    if (icon_name && icon_name[0]) {
        gtk_box_pack_start(GTK_BOX(row), hs_make_icon(icon_name, 20), FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(row), hs_make_row_text(title, sub), TRUE, TRUE, 0);
    GtkWidget *sw = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw), active ? TRUE : FALSE);
    gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
    g_signal_connect(sw, "state-set", cb, data);
    gtk_box_pack_end(GTK_BOX(row), sw, FALSE, FALSE, 0);
    return row;
}

GtkWidget *hs_make_switch_row(const char *title, const char *sub, bool active, GCallback cb, gpointer data) {
    return hs_make_icon_switch_row(NULL, title, sub, active, cb, data);
}

GtkWidget *hs_make_drill_row(const char *icon_name, const char *title, const char *sub,
                             GtkWidget **out_sub_lbl, GCallback cb, gpointer data) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hs-drill-btn");

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    if (icon_name && icon_name[0]) gtk_box_pack_start(GTK_BOX(row), hs_make_icon(icon_name, 20), FALSE, FALSE, 0);

    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *tl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-row-title");
    gtk_box_pack_start(GTK_BOX(col), tl, FALSE, FALSE, 0);

    GtkWidget *sl = NULL;
    if (sub && sub[0]) {
        sl = gtk_label_new(sub);
        gtk_label_set_xalign(GTK_LABEL(sl), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(sl), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(sl), "hs-row-sub");
        gtk_box_pack_start(GTK_BOX(col), sl, FALSE, FALSE, 0);
    }
    if (out_sub_lbl) *out_sub_lbl = sl;

    GtkWidget *arr = gtk_label_new("›");
    gtk_style_context_add_class(gtk_widget_get_style_context(arr), "hs-drill-arr");
    gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(row), arr, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(btn), row);
    if (cb) g_signal_connect(btn, "clicked", cb, data);
    return btn;
}

GtkWidget *hs_wrap_page(const char *title, const char *subtitle, GtkWidget **out_inner) {
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sc), FALSE);
    GtkWidget *inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(inner), 20);
    gtk_widget_set_margin_top(inner, 6);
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

GtkWidget *hs_wrap_subpage(const char *title, GCallback back_cb, gpointer back_data, GtkWidget **out_inner) {
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sc), FALSE);
    GtkWidget *inner = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(inner), 20);
    gtk_widget_set_margin_top(inner, 6);
    gtk_container_add(GTK_CONTAINER(sc), inner);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *bb = gtk_button_new_with_label("← Back");
    gtk_style_context_add_class(gtk_widget_get_style_context(bb), "hs-sub-back");
    if (back_cb) g_signal_connect(bb, "clicked", back_cb, back_data);
    GtkWidget *tl = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-page-title");
    gtk_box_pack_start(GTK_BOX(hdr), bb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), tl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(inner), hdr, FALSE, FALSE, 2);

    *out_inner = inner;
    return sc;
}

/* ==================== HARDWARE PROBE & XFCE MODULES ==================== */
static void probe_hardware(HikmahSettings *hs) {
    DIR *d; struct dirent *de;
    hs->has_wifi = false;
    if ((d = opendir("/sys/class/net")) != NULL) {
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] == '.') continue;
            char wp[320]; snprintf(wp, sizeof(wp), "/sys/class/net/%.200s/wireless", de->d_name);
            if (access(wp, F_OK) == 0) { hs->has_wifi = true; break; }
        }
        closedir(d);
    }
    hs->has_bt = false;
    if ((d = opendir("/sys/class/bluetooth")) != NULL) {
        while ((de = readdir(d)) != NULL) if (strncmp(de->d_name, "hci", 3) == 0) { hs->has_bt = true; break; }
        closedir(d);
    }
    hs->has_battery = false;
    if ((d = opendir("/sys/class/power_supply")) != NULL) {
        while ((de = readdir(d)) != NULL) if (strncmp(de->d_name, "BAT", 3) == 0) { hs->has_battery = true; break; }
        closedir(d);
    }
    hs->has_brightness = false;
    hs->backlight_dir[0] = 0;
    if ((d = opendir("/sys/class/backlight")) != NULL) {
        while ((de = readdir(d)) != NULL) {
            if (de->d_name[0] != '.') {
                hs->has_brightness = true;
                snprintf(hs->backlight_dir, sizeof(hs->backlight_dir), "/sys/class/backlight/%.200s", de->d_name);
                char cur_s[32] = "", max_s[32] = "", cp[300], mp[300];
                snprintf(cp, sizeof(cp), "cat %s/brightness 2>/dev/null || true", hs->backlight_dir);
                snprintf(mp, sizeof(mp), "cat %s/max_brightness 2>/dev/null || true", hs->backlight_dir);
                hs_run_capture(cp, cur_s, sizeof(cur_s));
                hs_run_capture(mp, max_s, sizeof(max_s));
                long cv = atol(cur_s), mv = atol(max_s);
                if (mv > 0 && cv > 0) hs->brightness_pct = (int)((cv * 100L + mv / 2) / mv);
                break;
            }
        }
        closedir(d);
    }
}

static int cmp_xfce_mods(const void *a, const void *b) {
    return strcasecmp(((const XfceModule *)a)->name, ((const XfceModule *)b)->name);
}

static void scan_xfce_modules(HikmahSettings *hs) {
    hs->xfce_count = 0;
    DIR *d = opendir("/usr/share/applications");
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && hs->xfce_count < MAX_XFCE_MODS) {
        size_t nlen = strlen(de->d_name);
        if (nlen < 9 || strcmp(de->d_name + nlen - 8, ".desktop") != 0) continue;
        if (strcasestr(de->d_name, "appearance") != NULL ||
            strcasestr(de->d_name, "xfce-ui-settings") != NULL ||
            strcasestr(de->d_name, "panel") != NULL ||
            strcasestr(de->d_name, "settings-manager") != NULL ||
            strcasestr(de->d_name, "about") != NULL ||
            strcasestr(de->d_name, "settings-editor") != NULL ||
            strcasestr(de->d_name, "notifyd") != NULL ||
            strcasestr(de->d_name, "pavucontrol") != NULL ||
            strcasestr(de->d_name, "mime-settings") != NULL ||
            strcasestr(de->d_name, "default-applications") != NULL ||
            strcasestr(de->d_name, "hikmah-settings") != NULL) continue;

        char fpath[512];
        snprintf(fpath, sizeof(fpath), "/usr/share/applications/%.240s", de->d_name);
        FILE *f = fopen(fpath, "r");
        if (!f) continue;

        XfceModule m; memset(&m, 0, sizeof(m));
        snprintf(m.id, sizeof(m.id), "%.*s", (int)(nlen - 8), de->d_name);
        snprintf(m.icon, sizeof(m.icon), "preferences-system-symbolic");
        bool in_entry = false, is_xs = false;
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
            else if (strncmp(line, "Categories=", 11) == 0 && strstr(line, "X-XFCE-SettingsDialog") != NULL) is_xs = true;
        }
        fclose(f);

        if ((m.pluggable || is_xs) && m.name[0] && m.exec[0]) {
            for (char *p = m.exec; *p; p++) if (p[0] == '%' && p[1] != '\0') { p[0] = ' '; p[1] = ' '; p++; }
            m.requires_pass = (strcasestr(m.id, "wm-settings") != NULL || strcasestr(m.id, "wmtweaks") != NULL ||
                               strcasestr(m.exec, "xfwm4-settings") != NULL || strcasestr(m.exec, "xfwm4-tweaks") != NULL);
            hs->xfce_mods[hs->xfce_count++] = m;
        }
    }
    closedir(d);
    qsort(hs->xfce_mods, (size_t)hs->xfce_count, sizeof(XfceModule), cmp_xfce_mods);
}

static int find_xfce_hint(HikmahSettings *hs, const char *h1, const char *h2) {
    for (int i = 0; i < hs->xfce_count; i++) {
        if ((h1 && (strcasestr(hs->xfce_mods[i].id, h1) || strcasestr(hs->xfce_mods[i].exec, h1))) ||
            (h2 && (strcasestr(hs->xfce_mods[i].id, h2) || strcasestr(hs->xfce_mods[i].exec, h2))))
            return i;
    }
    return -1;
}

/* ==================== NATIVE EMBEDDING OF XFCE MODULES VIA GtkSocket (NEVER FLOATS!) ==================== */
void hs_stop_child_in_box(GtkWidget *wrap, GtkWidget **sock_ptr, GPid *pid_ptr) {
    if (pid_ptr && *pid_ptr > 0) {
        kill((pid_t)(*pid_ptr), SIGTERM);
        g_spawn_close_pid(*pid_ptr);
        *pid_ptr = 0;
    }
    if (wrap) {
        GList *ch = gtk_container_get_children(GTK_CONTAINER(wrap));
        for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(ch);
    }
    if (sock_ptr) *sock_ptr = NULL;
}

typedef struct { HikmahSettings *hs; int mod_idx; GtkWidget **sock_ptr; GPid *pid_ptr; } XfceEmbedCtx;

static gboolean xfce_spawn_idle(gpointer data) {
    XfceEmbedCtx *ctx = (XfceEmbedCtx *)data;
    HikmahSettings *hs = ctx->hs;
    int idx = ctx->mod_idx;
    GtkWidget *sock = ctx->sock_ptr ? *(ctx->sock_ptr) : NULL;
    GPid *pid_ptr = ctx->pid_ptr;
    g_free(ctx);

    if (!sock || idx < 0 || idx >= hs->xfce_count) return G_SOURCE_REMOVE;
    Window xid = gtk_socket_get_id(GTK_SOCKET(sock));
    if (!xid) return G_SOURCE_REMOVE;

    XfceModule *m = &hs->xfce_mods[idx];
    bool supports_sock = m->pluggable ||
                         strcasestr(m->exec, "xfce4-accessibility") != NULL ||
                         strcasestr(m->exec, "xfce4-display") != NULL ||
                         strcasestr(m->exec, "xfce4-mouse") != NULL ||
                         strcasestr(m->exec, "xfce4-keyboard") != NULL ||
                         strcasestr(m->exec, "xfce4-power-manager") != NULL;
    gchar *cmdline = supports_sock
        ? g_strdup_printf("%s --socket-id=%lu", m->exec, (unsigned long)xid)
        : g_strdup(m->exec);

    gchar **argv = NULL; gint argc = 0;
    if (g_shell_parse_argv(cmdline, &argc, &argv, NULL) && argv) {
        GPid pid = 0;
        if (g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, &pid, NULL)) {
            if (pid_ptr) *pid_ptr = pid;
        }
        g_strfreev(argv);
    }
    g_free(cmdline);
    return G_SOURCE_REMOVE;
}

void hs_spawn_xfce_into_box(HikmahSettings *hs, int mod_idx, GtkWidget *wrap, GtkWidget **out_sock, GPid *out_pid) {
    if (mod_idx < 0 || mod_idx >= hs->xfce_count || !wrap) return;
    hs_stop_child_in_box(wrap, out_sock, out_pid);
    GtkWidget *sock = gtk_socket_new();
    gtk_widget_set_hexpand(sock, TRUE);
    gtk_widget_set_vexpand(sock, TRUE);
    if (out_sock) *out_sock = sock;
    gtk_box_pack_start(GTK_BOX(wrap), sock, TRUE, TRUE, 0);
    gtk_widget_show_all(wrap);

    XfceEmbedCtx *ctx = g_new0(XfceEmbedCtx, 1);
    ctx->hs = hs; ctx->mod_idx = mod_idx; ctx->sock_ptr = out_sock; ctx->pid_ptr = out_pid;
    g_idle_add(xfce_spawn_idle, ctx);
}

static void on_xfce_back_clicked(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs_stop_child_in_box(hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
    if (hs->xfce_return_page[0]) {
        gtk_stack_set_visible_child_name(GTK_STACK(hs->page_stack), hs->xfce_return_page);
    }
}

static void on_wm_unlock_clicked(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    const char *pw = hs->xfce_pass_entry ? gtk_entry_get_text(GTK_ENTRY(hs->xfce_pass_entry)) : "";
    if (hs_verify_sudo_pass(pw)) {
        hs->wm_unlocked = true;
        gtk_entry_set_text(GTK_ENTRY(hs->xfce_pass_entry), "");
        if (hs->xfce_pass_err_lbl) gtk_label_set_text(GTK_LABEL(hs->xfce_pass_err_lbl), "");
        gtk_widget_hide(hs->xfce_lock_box);
        gtk_widget_show(hs->xfce_socket_wrap);
        if (hs->pending_locked_mod >= 0) {
            hs_spawn_xfce_into_box(hs, hs->pending_locked_mod, hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
        }
    } else {
        if (hs->xfce_pass_err_lbl) gtk_label_set_text(GTK_LABEL(hs->xfce_pass_err_lbl), "Incorrect administrator password.");
        gtk_entry_set_text(GTK_ENTRY(hs->xfce_pass_entry), "");
        gtk_widget_grab_focus(hs->xfce_pass_entry);
    }
}

static gboolean on_wm_pass_key(GtkWidget *w, GdkEventKey *ev, gpointer d) {
    (void)w;
    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) { on_wm_unlock_clicked(NULL, d); return TRUE; }
    return FALSE;
}

void hs_open_embedded_xfce(HikmahSettings *hs, int mod_idx, const char *return_page_key) {
    if (mod_idx < 0 || mod_idx >= hs->xfce_count) return;
    hs_stop_child_in_box(hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
    hs_stop_child_in_box(hs->pwr_xfce_wrap,    &hs->pwr_cur_socket,  &hs->pwr_child_pid);

    snprintf(hs->xfce_return_page, sizeof(hs->xfce_return_page), "%.63s", return_page_key ? return_page_key : "");
    if (hs->xfce_back_btn) {
        if (hs->xfce_return_page[0]) gtk_widget_show(hs->xfce_back_btn);
        else gtk_widget_hide(hs->xfce_back_btn);
    }

    XfceModule *m = &hs->xfce_mods[mod_idx];
    if (hs->xfce_hdr_lbl) gtk_label_set_text(GTK_LABEL(hs->xfce_hdr_lbl), m->name);
    gtk_stack_set_visible_child_name(GTK_STACK(hs->page_stack), "xfce-embed");

    if (m->requires_pass && !hs->wm_unlocked) {
        hs->pending_locked_mod = mod_idx;
        gtk_widget_hide(hs->xfce_socket_wrap);
        gtk_widget_show_all(hs->xfce_lock_box);
        if (hs->xfce_pass_err_lbl) gtk_label_set_text(GTK_LABEL(hs->xfce_pass_err_lbl), "");
        if (hs->xfce_pass_entry) { gtk_entry_set_text(GTK_ENTRY(hs->xfce_pass_entry), ""); gtk_widget_grab_focus(hs->xfce_pass_entry); }
        return;
    }

    gtk_widget_hide(hs->xfce_lock_box);
    gtk_widget_show(hs->xfce_socket_wrap);
    hs_spawn_xfce_into_box(hs, mod_idx, hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
}

/* ==================== RESPONSIVE 2-PANE <-> ANDROID 1-PANE ==================== */
static void update_responsive(HikmahSettings *hs) {
    if (!hs->sidebar_wrap || !hs->right_wrap || !hs->top_bar) return;
    if (hs->narrow_mode) {
        if (hs->mobile_in_detail) {
            gtk_widget_hide(hs->sidebar_wrap);
            gtk_box_set_child_packing(GTK_BOX(hs->content_split), hs->sidebar_wrap, FALSE, FALSE, 0, GTK_PACK_START);
            gtk_box_set_child_packing(GTK_BOX(hs->content_split), hs->right_wrap,   TRUE,  TRUE,  0, GTK_PACK_START);
            if (hs->back_btn)      gtk_widget_show(hs->back_btn);
            if (hs->top_title_lbl) {
                gtk_label_set_text(GTK_LABEL(hs->top_title_lbl), hs->active_title[0] ? hs->active_title : "Settings");
                gtk_widget_show(hs->top_title_lbl);
            }
            gtk_widget_show(hs->top_bar);
            gtk_widget_show(hs->right_wrap);
        } else {
            gtk_widget_hide(hs->top_bar);
            gtk_widget_hide(hs->right_wrap);
            gtk_widget_set_size_request(hs->sidebar_wrap, -1, -1);
            gtk_widget_set_hexpand(hs->sidebar_wrap, TRUE);
            gtk_widget_set_halign(hs->sidebar_wrap, GTK_ALIGN_FILL);
            gtk_box_set_child_packing(GTK_BOX(hs->content_split), hs->sidebar_wrap, TRUE,  TRUE,  0, GTK_PACK_START);
            gtk_box_set_child_packing(GTK_BOX(hs->content_split), hs->right_wrap,   FALSE, FALSE, 0, GTK_PACK_START);
            gtk_widget_show(hs->sidebar_wrap);
        }
    } else {
        gtk_widget_hide(hs->top_bar);
        gtk_widget_set_hexpand(hs->sidebar_wrap, FALSE);
        gtk_widget_set_halign(hs->sidebar_wrap, GTK_ALIGN_FILL);
        gtk_widget_set_size_request(hs->sidebar_wrap, 224, -1);
        gtk_box_set_child_packing(GTK_BOX(hs->content_split), hs->sidebar_wrap, FALSE, FALSE, 0, GTK_PACK_START);
        gtk_box_set_child_packing(GTK_BOX(hs->content_split), hs->right_wrap,   TRUE,  TRUE,  0, GTK_PACK_START);
        gtk_widget_show(hs->sidebar_wrap);
        gtk_widget_show(hs->right_wrap);
    }
}

static void on_win_alloc(GtkWidget *w, GdkRectangle *alloc, gpointer d) {
    (void)w;
    HikmahSettings *hs = (HikmahSettings *)d;
    /* 485px min content + 224px sidebar = 709px exact threshold */
    bool n = (alloc->width <= 709);
    if (n != hs->narrow_mode) {
        if (n && !hs->narrow_mode) hs->mobile_in_detail = true;
        hs->narrow_mode = n;
        update_responsive(hs);
    }
}

static void on_top_back(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->mobile_in_detail = false;
    hs_stop_child_in_box(hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
    hs_stop_child_in_box(hs->pwr_xfce_wrap,    &hs->pwr_cur_socket,  &hs->pwr_child_pid);
    update_responsive(hs);
}

static gboolean on_win_key(GtkWidget *w, GdkEventKey *ev, gpointer d) {
    (void)w;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->narrow_mode && hs->mobile_in_detail &&
        (ev->keyval == GDK_KEY_Escape || ((ev->state & GDK_MOD1_MASK) && ev->keyval == GDK_KEY_Left))) {
        on_top_back(NULL, hs);
        return TRUE;
    }
    return FALSE;
}

static void open_nav_entry(HikmahSettings *hs, int idx, bool enter_mobile) {
    if (idx < 0 || idx >= hs->nav_count) return;
    NavEntry *ne = &hs->navs[idx];
    snprintf(hs->active_key,   sizeof(hs->active_key),   "%.127s", ne->key);
    snprintf(hs->active_title, sizeof(hs->active_title), "%.127s", ne->title);

    if (ne->is_xfce) {
        hs_open_embedded_xfce(hs, ne->xfce_idx, NULL);
    } else {
        hs_stop_child_in_box(hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
        gtk_stack_set_visible_child_name(GTK_STACK(hs->page_stack), ne->key);
        if (strcmp(ne->key, "connections") == 0) hs_connections_on_enter(hs);
        else if (strcmp(ne->key, "wallpaper") == 0) hs_wallpaper_on_enter(hs);
        else if (strcmp(ne->key, "apps") == 0)   hs_apps_on_enter(hs);
        else if (strcmp(ne->key, "display") == 0 && hs->disp_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->disp_stack), "main");
        else if (strcmp(ne->key, "general") == 0 && hs->gen_stack)  gtk_stack_set_visible_child_name(GTK_STACK(hs->gen_stack), "main");
        else if (strcmp(ne->key, "about") == 0   && hs->about_stack)gtk_stack_set_visible_child_name(GTK_STACK(hs->about_stack), "main");

        if (strcmp(ne->key, "power") == 0) hs_activate_power_embed(hs);
        else hs_stop_child_in_box(hs->pwr_xfce_wrap, &hs->pwr_cur_socket, &hs->pwr_child_pid);
    }

    if (enter_mobile && hs->narrow_mode) hs->mobile_in_detail = true;
    update_responsive(hs);
}

static void on_nav_activated(GtkListBox *lb, GtkListBoxRow *r, gpointer d) { (void)lb; if (!r) return; int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(r), "nav-idx")) - 1; if (i >= 0) open_nav_entry((HikmahSettings *)d, i, true); }
static void on_nav_selected(GtkListBox *lb, GtkListBoxRow *r, gpointer d)  { (void)lb; HikmahSettings *hs = d; if (!r || hs->narrow_mode) return; int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(r), "nav-idx")) - 1; if (i >= 0) open_nav_entry(hs, i, false); }

static void on_search_changed(GtkEntry *e, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    const char *q = gtk_entry_get_text(e);
    bool empty = (!q || !q[0]);
    if (hs->search_clear_btn) {
        if (empty) gtk_widget_hide(hs->search_clear_btn);
        else gtk_widget_show(hs->search_clear_btn);
    }
    for (int i = 0; i < hs->hr_count; i++) {
        if (!hs->hr_rows[i]) continue;
        if (empty) gtk_widget_show(hs->hr_rows[i]);
        else gtk_widget_hide(hs->hr_rows[i]);
    }
    for (int i = 0; i < hs->nav_count; i++) {
        NavEntry *ne = &hs->navs[i];
        if (!ne->row) continue;
        if (empty || strcasestr(ne->title, q) || strcasestr(ne->subtitle, q) || strcasestr(ne->keywords, q))
            gtk_widget_show(ne->row);
        else
            gtk_widget_hide(ne->row);
    }
}

static void on_search_clear_clicked(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->search_entry) gtk_entry_set_text(GTK_ENTRY(hs->search_entry), "");
    if (hs->win) gtk_window_set_focus(GTK_WINDOW(hs->win), NULL);
}

static void add_sidebar_hr(HikmahSettings *hs) {
    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "hs-nav-hr");
    gtk_container_add(GTK_CONTAINER(hs->nav_list), sep);
    GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->nav_list));
    GtkWidget *lbr = GTK_WIDGET(g_list_last(ch)->data);
    g_list_free(ch);
    gtk_widget_set_sensitive(lbr, FALSE);
    if (hs->hr_count < 16) hs->hr_rows[hs->hr_count++] = lbr;
}

static void add_nav(HikmahSettings *hs, const char *key, const char *icon_name, const char *dot_cls,
                    const char *title, const char *sub, const char *kw, bool is_xfce, int xfce_idx) {
    if (hs->nav_count >= MAX_NAV_ITEMS) return;
    int idx = hs->nav_count++;
    NavEntry *ne = &hs->navs[idx];
    memset(ne, 0, sizeof(*ne));
    snprintf(ne->key,      sizeof(ne->key),      "%.127s", key);
    snprintf(ne->title,    sizeof(ne->title),    "%.127s", title);
    snprintf(ne->subtitle, sizeof(ne->subtitle), "%.191s", sub ? sub : "");
    snprintf(ne->keywords, sizeof(ne->keywords), "%.255s", kw ? kw : "");
    ne->is_xfce = is_xfce; ne->xfce_idx = xfce_idx;

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(row), hs_make_nav_badge_icon(icon_name, dot_cls), FALSE, FALSE, 0);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    GtkWidget *tl = gtk_label_new(title);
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
    gtk_box_pack_start(GTK_BOX(row), col, TRUE, TRUE, 0);
    if (is_xfce && xfce_idx >= 0 && hs->xfce_mods[xfce_idx].requires_pass) {
        gtk_box_pack_end(GTK_BOX(row), hs_make_icon("changes-prevent-symbolic", 14), FALSE, FALSE, 0);
    }

    gtk_container_add(GTK_CONTAINER(hs->nav_list), row);
    GList *ch = gtk_container_get_children(GTK_CONTAINER(hs->nav_list));
    GtkWidget *lbr = GTK_WIDGET(g_list_last(ch)->data);
    g_list_free(ch);
    ne->row = lbr;
    g_object_set_data(G_OBJECT(lbr), "nav-idx", GINT_TO_POINTER(idx + 1));
}

static void on_win_destroy(GtkWidget *w, gpointer d) {
    (void)w;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs_stop_child_in_box(hs->xfce_socket_wrap, &hs->xfce_cur_socket, &hs->xfce_child_pid);
    hs_stop_child_in_box(hs->pwr_xfce_wrap,    &hs->pwr_cur_socket,  &hs->pwr_child_pid);
    gtk_main_quit();
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);

    HikmahSettings hs;
    memset(&hs, 0, sizeof(hs));
    hs.pending_locked_mod = -1;
    hs.idx_display = hs.idx_power = hs.idx_access = hs.idx_mouse = hs.idx_keyboard = -1;

    const char *un = g_get_user_name();
    const char *hd = g_get_home_dir();
    snprintf(hs.user_name,  sizeof(hs.user_name),  "%s", (un && un[0]) ? un : "admin");
    snprintf(hs.home_dir,   sizeof(hs.home_dir),   "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(hs.os_id,      sizeof(hs.os_id),      "linux");
    snprintf(hs.os_name,    sizeof(hs.os_name),    "Linux");
    snprintf(hs.os_pretty,  sizeof(hs.os_pretty),  "Linux");
    snprintf(hs.os_version, sizeof(hs.os_version), "Unknown");
    snprintf(hs.os_logo,    sizeof(hs.os_logo),    "distributor-logo");
    {
        FILE *osf = fopen("/etc/os-release", "r");
        if (osf) {
            char line[256], ver_id[64] = "", codename[64] = "";
            while (fgets(line, sizeof(line), osf)) {
                line[strcspn(line, "\r\n")] = 0;
                char *eq = strchr(line, '=');
                if (!eq) continue;
                *eq = 0; char *v = eq + 1;
                if (v[0] == '"') v++;
                size_t vl = strlen(v);
                if (vl > 0 && v[vl - 1] == '"') v[vl - 1] = 0;
                if (strcmp(line, "ID") == 0) snprintf(hs.os_id, sizeof(hs.os_id), "%.63s", v);
                else if (strcmp(line, "NAME") == 0) snprintf(hs.os_name, sizeof(hs.os_name), "%.95s", v);
                else if (strcmp(line, "PRETTY_NAME") == 0) snprintf(hs.os_pretty, sizeof(hs.os_pretty), "%.127s", v);
                else if (strcmp(line, "VERSION") == 0) snprintf(hs.os_version, sizeof(hs.os_version), "%.95s", v);
                else if (strcmp(line, "VERSION_ID") == 0) snprintf(ver_id, sizeof(ver_id), "%.63s", v);
                else if (strcmp(line, "VERSION_CODENAME") == 0) snprintf(codename, sizeof(codename), "%.63s", v);
                else if (strcmp(line, "LOGO") == 0 && v[0]) snprintf(hs.os_logo, sizeof(hs.os_logo), "%.127s", v);
            }
            fclose(osf);
            if (strcmp(hs.os_version, "Unknown") == 0) {
                if (ver_id[0] && codename[0]) snprintf(hs.os_version, sizeof(hs.os_version), "%s (%s)", ver_id, codename);
                else if (ver_id[0]) snprintf(hs.os_version, sizeof(hs.os_version), "%s", ver_id);
                else if (codename[0]) snprintf(hs.os_version, sizeof(hs.os_version), "%s", codename);
            }
        }
        char dv[64] = "";
        hs_run_capture("cat /etc/debian_version 2>/dev/null || true", dv, sizeof(dv));
        if (dv[0]) snprintf(hs.debian_ver, sizeof(hs.debian_ver), "Debian %s", dv);
    }

    probe_hardware(&hs);
    hs_load_config(&hs);
    scan_xfce_modules(&hs);

    hs.idx_display  = find_xfce_hint(&hs, "display-settings", "xfce-display");
    hs.idx_power    = find_xfce_hint(&hs, "power-manager", "xfce4-power-manager");
    hs.idx_access   = find_xfce_hint(&hs, "accessibility", "xfce4-accessibility");
    hs.idx_mouse    = find_xfce_hint(&hs, "mouse-settings", "xfce-mouse");
    hs.idx_keyboard = find_xfce_hint(&hs, "keyboard-settings", "xfce-keyboard");
    if (hs.idx_display  >= 0) hs.xfce_mods[hs.idx_display].claimed  = true;
    if (hs.idx_power    >= 0) hs.xfce_mods[hs.idx_power].claimed    = true;
    if (hs.idx_access   >= 0) hs.xfce_mods[hs.idx_access].claimed   = true;
    if (hs.idx_mouse    >= 0) hs.xfce_mods[hs.idx_mouse].claimed    = true;
    if (hs.idx_keyboard >= 0) hs.xfce_mods[hs.idx_keyboard].claimed = true;

    hs.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(hs.win, "hikmah-settings-win");
    gtk_window_set_title(GTK_WINDOW(hs.win), "Settings");
    gtk_window_set_default_size(GTK_WINDOW(hs.win), 940, 620);
    gtk_window_set_resizable(GTK_WINDOW(hs.win), TRUE);
    { GdkGeometry _g = {0}; _g.min_width = 485; _g.min_height = 420;
      gtk_window_set_geometry_hints(GTK_WINDOW(hs.win), NULL, &_g, GDK_HINT_MIN_SIZE); }
    gtk_window_set_icon_name(GTK_WINDOW(hs.win), "preferences-system");
    g_signal_connect(hs.win, "destroy",         G_CALLBACK(on_win_destroy), &hs);
    g_signal_connect(hs.win, "size-allocate",   G_CALLBACK(on_win_alloc),   &hs);
    g_signal_connect(hs.win, "key-press-event", G_CALLBACK(on_win_key),     &hs);

    hs.root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(hs.win), hs.root_box);

    /* Narrow Android Mode Top Bar */
    hs.top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_name(hs.top_bar, "hs-topbar");
    gtk_widget_set_no_show_all(hs.top_bar, TRUE);
    hs.back_btn = gtk_button_new_with_label("← Back");
    gtk_widget_set_name(hs.back_btn, "hs-back-btn");
    g_signal_connect(hs.back_btn, "clicked", G_CALLBACK(on_top_back), &hs);
    hs.top_title_lbl = gtk_label_new("Settings");
    gtk_label_set_xalign(GTK_LABEL(hs.top_title_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.top_title_lbl), "hs-top-title");
    gtk_box_pack_start(GTK_BOX(hs.top_bar), hs.back_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hs.top_bar), hs.top_title_lbl, TRUE, TRUE, 0);
    gtk_widget_set_no_show_all(hs.top_bar, FALSE);
    gtk_widget_show_all(hs.top_bar);
    gtk_widget_set_no_show_all(hs.top_bar, TRUE);
    gtk_widget_hide(hs.top_bar);
    gtk_box_pack_start(GTK_BOX(hs.root_box), hs.top_bar, FALSE, FALSE, 0);

    hs.content_split = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(hs.root_box), hs.content_split, TRUE, TRUE, 0);

    /* LEFT SIDEBAR WITH TOP SEARCH */
    hs.sidebar_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_name(hs.sidebar_wrap, "hs-sidebar-wrap");
    gtk_widget_set_size_request(hs.sidebar_wrap, 224, -1);

    GtkWidget *sbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(sbox), 10);
    GtkWidget *spill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_set_name(spill, "hs-search-wrap");
    hs.search_entry = gtk_entry_new();
    gtk_widget_set_name(hs.search_entry, "hs-search");
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs.search_entry), "Search settings...");
    g_signal_connect(hs.search_entry, "changed", G_CALLBACK(on_search_changed), &hs);

    hs.search_clear_btn = gtk_button_new_with_label("×");
    gtk_button_set_relief(GTK_BUTTON(hs.search_clear_btn), GTK_RELIEF_NONE);
    gtk_widget_set_tooltip_text(hs.search_clear_btn, "Clear search");
    gtk_widget_set_no_show_all(hs.search_clear_btn, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.search_clear_btn), "hs-search-icon-btn");
    g_signal_connect(hs.search_clear_btn, "clicked", G_CALLBACK(on_search_clear_clicked), &hs);

    GtkWidget *s_ic = hs_make_icon("edit-find-symbolic", 15);
    gtk_widget_set_margin_end(s_ic, 6);
    gtk_widget_set_margin_start(s_ic, 2);

    gtk_box_pack_start(GTK_BOX(spill), hs.search_entry,     TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(spill), hs.search_clear_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(spill),   s_ic,                FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sbox),  spill, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.sidebar_wrap), sbox, FALSE, FALSE, 0);

    GtkWidget *nsc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(nsc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(nsc), FALSE);
    hs.nav_list = gtk_list_box_new();
    gtk_widget_set_name(hs.nav_list, "hs-nav-list");
    gtk_widget_set_hexpand(hs.nav_list, TRUE);
    gtk_widget_set_halign(hs.nav_list, GTK_ALIGN_FILL);
    g_signal_connect(hs.nav_list, "row-selected",  G_CALLBACK(on_nav_selected),  &hs);
    g_signal_connect(hs.nav_list, "row-activated", G_CALLBACK(on_nav_activated), &hs);
    gtk_container_add(GTK_CONTAINER(nsc), hs.nav_list);
    gtk_box_pack_start(GTK_BOX(hs.sidebar_wrap), nsc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.content_split), hs.sidebar_wrap, FALSE, FALSE, 0);

    /* RIGHT CONTENT PANE */
    hs.right_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    hs.page_stack = gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(hs.page_stack), FALSE);
    gtk_stack_set_vhomogeneous(GTK_STACK(hs.page_stack), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(hs.page_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(hs.page_stack), 120);
    gtk_box_pack_start(GTK_BOX(hs.right_wrap), hs.page_stack, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.content_split), hs.right_wrap, TRUE, TRUE, 0);

    /* ONE UI SIDEBAR GROUPS */
    add_nav(&hs, "connections",   "network-wireless-symbolic",              "cat-blue",   "Connections",         "Wi-Fi, Bluetooth, Hotspot, Flight mode", "connections wifi bluetooth hotspot ethernet flight airplane", false, -1);
    add_nav(&hs, "sound",         "audio-volume-high-symbolic",             "cat-purple", "Sounds",              "Volume, Microphone & Mixer",             "sound audio volume mic mixer speaker", false, -1);
    add_nav(&hs, "notifications", "preferences-system-notifications-symbolic","cat-orange","Notifications",      "Do Not Disturb & Floating Toasts",       "notifications dnd toast badge", false, -1);
    add_sidebar_hr(&hs);
    add_nav(&hs, "display",       "video-display-symbolic",                 "cat-lime",   "Display",             "Light/Dark, Brightness, Font, Timeout",  "display dark light brightness eye comfort font zoom timeout never screensaver", false, -1);
    add_nav(&hs, "power",         "battery-good-symbolic",                  "cat-green",  "Battery & Power",     "Power Mode & Power Management",          "battery power saving performance sleep", false, -1);
    add_nav(&hs, "wallpaper",     "preferences-desktop-wallpaper-symbolic", "cat-pink",   "Wallpaper and style", "Home/Lock Wallpapers & Colour Palette",  "wallpaper style color colour palette accent thunar dim", false, -1);
    add_nav(&hs, "themes",        "preferences-desktop-appearance-symbolic",     "cat-rose",   "Themes",              "Icons & Cursors (.zip Packs)",           "themes icons cursors tango zip", false, -1);
    add_nav(&hs, "desktop",       "computer-symbolic",           "cat-sky",    "Desktop & Taskbar",   "Desktop Icons, Dock & Shell Tint",       "desktop home screen taskbar start menu tint color lock peek", false, -1);
    add_sidebar_hr(&hs);
    add_nav(&hs, "apps",          "system-software-install-symbolic",       "cat-indigo", "Apps",                "Installed Apps, Default Apps & Updates", "apps applications uninstall update default open", false, -1);
    add_nav(&hs, "general",       "preferences-other-symbolic",             "cat-slate",  "General management",  "Language, Date & Time, Mouse, Reset",    "general language locale date time 24h mouse touchpad keyboard reset factory", false, -1);
    if (hs.idx_access >= 0) {
        add_nav(&hs, "accessibility", "preferences-desktop-accessibility-symbolic", "cat-green", "Accessibility", "Vision, Keyboard & Mouse Assist (XFCE)", "accessibility vision assist", true, hs.idx_access);
    }
    add_nav(&hs, "advanced",      "preferences-system-symbolic",            "cat-amber",  "Advanced features",   "Super Shortcut, Compositor & Services",  "advanced features super shortcut compositor services", false, -1);
    add_sidebar_hr(&hs);
    add_nav(&hs, "accounts",      "system-users-symbolic",                  "cat-teal",   "Accounts and backup", "User, Password, Privacy & Backup",       "accounts user password privacy chmod 700 backup", false, -1);
    add_nav(&hs, "updates",       "software-update-available-symbolic",     "cat-blue",   "Software update",     "System Updates & Shell Restart",         "software update upgrade restart shell", false, -1);
    add_nav(&hs, "about",         "help-about-symbolic",                    "cat-slate",  "About PC",            "Status, Storage & Software Information", "about pc specs debian kernel software information", false, -1);

    /* Build Pages (build Apps before General so Per-App Languages combo gets populated!) */
    GtkWidget *pg_apps = hs_build_apps_page(&hs);
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_connections_page(&hs),   "connections");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_sound_page(&hs),         "sound");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_notifications_page(&hs), "notifications");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_display_page(&hs),       "display");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_power_page(&hs),         "power");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_wallpaper_page(&hs),     "wallpaper");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_themes_page(&hs),        "themes");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_desktop_page(&hs),       "desktop");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), pg_apps,                          "apps");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_general_page(&hs),       "general");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_advanced_page(&hs),      "advanced");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_accounts_page(&hs),      "accounts");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_updates_page(&hs),       "updates");
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs_build_about_page(&hs),         "about");

    /* Embedded XFCE Settings Host + Password Gate for Window Manager */
    hs.xfce_page_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(hs.xfce_page_box), 18);
    gtk_widget_set_margin_top(hs.xfce_page_box, 6);
    GtkWidget *xhdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    hs.xfce_back_btn = gtk_button_new_with_label("← Back");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.xfce_back_btn), "hs-sub-back");
    gtk_widget_set_no_show_all(hs.xfce_back_btn, TRUE);
    g_signal_connect(hs.xfce_back_btn, "clicked", G_CALLBACK(on_xfce_back_clicked), &hs);
    hs.xfce_hdr_lbl = gtk_label_new("System Setting");
    gtk_label_set_xalign(GTK_LABEL(hs.xfce_hdr_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.xfce_hdr_lbl), "hs-page-title");
    gtk_box_pack_start(GTK_BOX(xhdr), hs.xfce_back_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(xhdr), hs.xfce_hdr_lbl,  TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hs.xfce_page_box), xhdr, FALSE, FALSE, 2);

    hs.xfce_lock_box = hs_make_card();
    gtk_widget_set_no_show_all(hs.xfce_lock_box, TRUE);
    gtk_box_pack_start(GTK_BOX(hs.xfce_lock_box),
        hs_make_row_text("Administrator Authentication Required",
                         "Window Manager settings are password protected to preserve desktop border styling."),
        FALSE, FALSE, 4);
    GtkWidget *pw_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs.xfce_pass_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.xfce_pass_entry), "hs-field");
    gtk_entry_set_visibility(GTK_ENTRY(hs.xfce_pass_entry), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(hs.xfce_pass_entry), "Enter administrator password...");
    g_signal_connect(hs.xfce_pass_entry, "key-press-event", G_CALLBACK(on_wm_pass_key), &hs);
    GtkWidget *ubtn = gtk_button_new_with_label("Unlock");
    gtk_style_context_add_class(gtk_widget_get_style_context(ubtn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(ubtn), "primary");
    g_signal_connect(ubtn, "clicked", G_CALLBACK(on_wm_unlock_clicked), &hs);
    gtk_box_pack_start(GTK_BOX(pw_row), hs.xfce_pass_entry, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(pw_row), ubtn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hs.xfce_lock_box), pw_row, FALSE, FALSE, 4);
    hs.xfce_pass_err_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hs.xfce_pass_err_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs.xfce_pass_err_lbl), "hs-err-lbl");
    gtk_box_pack_start(GTK_BOX(hs.xfce_lock_box), hs.xfce_pass_err_lbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(hs.xfce_page_box), hs.xfce_lock_box, FALSE, FALSE, 8);

    hs.xfce_socket_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(hs.xfce_page_box), hs.xfce_socket_wrap, TRUE, TRUE, 0);
    gtk_stack_add_named(GTK_STACK(hs.page_stack), hs.xfce_page_box, "xfce-embed");

    /* Remaining unclaimed XFCE Modules cleanly below a single <hr> */
    int extra = 0;
    for (int i = 0; i < hs.xfce_count; i++) if (!hs.xfce_mods[i].claimed) extra++;
    if (extra > 0) {
        add_sidebar_hr(&hs);
        for (int i = 0; i < hs.xfce_count; i++) {
            if (hs.xfce_mods[i].claimed) continue;
            char xk[160]; snprintf(xk, sizeof(xk), "xfce:%s", hs.xfce_mods[i].id);
            add_nav(&hs, xk, hs.xfce_mods[i].icon, "cat-slate", hs.xfce_mods[i].name, hs.xfce_mods[i].comment, hs.xfce_mods[i].id, true, i);
        }
    }

    hs_apply_app_css(&hs);

    /* Deep-link CLI routing (supports old & new slugs seamlessly!) */
    int target = 0;
    if (argc > 1 && argv[1][0]) {
        const char *arg = argv[1];
        if (strcasecmp(arg, "appearance") == 0) arg = "wallpaper";
        else if (strcasecmp(arg, "taskbar") == 0) arg = "desktop";
        else if (strcasecmp(arg, "network") == 0) arg = "connections";
        for (int i = 0; i < hs.nav_count; i++) {
            if (strcasecmp(hs.navs[i].key, arg) == 0) { target = i; break; }
        }
    }

    gtk_widget_show_all(hs.win);
    gtk_widget_hide(hs.top_bar);
    gtk_widget_hide(hs.xfce_lock_box);
    gtk_widget_hide(hs.xfce_back_btn);
    gtk_widget_hide(hs.search_clear_btn);
    if (hs.upd_install_btn) gtk_widget_hide(hs.upd_install_btn);
    if (hs.upd_spinner) gtk_widget_hide(hs.upd_spinner);
    if (hs.apps_spinner) gtk_widget_hide(hs.apps_spinner);
    if (target < hs.nav_count && hs.navs[target].row) {
        gtk_list_box_select_row(GTK_LIST_BOX(hs.nav_list), GTK_LIST_BOX_ROW(hs.navs[target].row));
        open_nav_entry(&hs, target, false);
    }

    gtk_main();
    return 0;
}
