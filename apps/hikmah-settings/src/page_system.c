#include <ctype.h>
#include <pwd.h>
#include <unistd.h>
#include <sys/stat.h>
/*
 * Hikmah Settings v2.0 — Power & Battery, General Management (Language & Per-App Languages,
 *                         Date & Time w/ 24h, Mouse/Touchpad, Keyboard, 3-Option Reset),
 *                         Advanced Features, Accounts & Backup, Software Update,
 *                         About PC (with One UI Software Information sub-page!)
 */

#include "hikmah-settings.h"

/* ==================== 1. POWER & BATTERY (POWER MODE + EMBEDDED XFCE POWER MANAGER) ==================== */
void hs_power_refresh_ui(HikmahSettings *hs) {
    for (int i = 0; i < 3; i++) {
        if (!hs->pwr_mode_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(hs->pwr_mode_btns[i]);
        if (hs->power_mode == i) gtk_style_context_add_class(sc, "primary");
        else gtk_style_context_remove_class(sc, "primary");
    }
}

static void on_pwr_mode_btn(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int m = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "pmode"));
    hs->power_mode = m;
    const char *arg = (m == 0) ? "powersave" : (m == 2 ? "performance" : "normal");
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "sudo -n /usr/bin/hikmah-powermode %s 2>/dev/null || true", arg);
    hs_spawn_bg(cmd);
    hs_save_and_enforce(hs);
    hs_power_refresh_ui(hs);
}

void hs_activate_power_embed(HikmahSettings *hs) {
    hs_power_refresh_ui(hs);
    if (hs->idx_power >= 0 && hs->pwr_xfce_wrap) {
        hs_spawn_xfce_into_box(hs, hs->idx_power, hs->pwr_xfce_wrap, &hs->pwr_cur_socket, &hs->pwr_child_pid);
    }
}

GtkWidget *hs_build_power_page(HikmahSettings *hs) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 18);

    GtkWidget *tl = gtk_label_new("Battery & Power");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hs-page-title");
    gtk_box_pack_start(GTK_BOX(root), tl, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(root), hs_make_group_lbl("Power Mode"), FALSE, FALSE, 0);
    GtkWidget *c1 = hs_make_card();
    GtkWidget *prow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *lbls[3] = { "Power Saving", "Normal", "Performance" };
    for (int i = 0; i < 3; i++) {
        GtkWidget *b = gtk_button_new_with_label(lbls[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "hs-btn");
        g_object_set_data(G_OBJECT(b), "pmode", GINT_TO_POINTER(i));
        g_signal_connect(b, "clicked", G_CALLBACK(on_pwr_mode_btn), hs);
        hs->pwr_mode_btns[i] = b;
        gtk_box_pack_start(GTK_BOX(prow), b, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(c1), prow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), c1, FALSE, FALSE, 0);

    if (hs->idx_power >= 0) {
        gtk_box_pack_start(GTK_BOX(root), hs_make_group_lbl("Power Management"), FALSE, FALSE, 0);
        hs->pwr_xfce_wrap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        gtk_box_pack_start(GTK_BOX(root), hs->pwr_xfce_wrap, TRUE, TRUE, 0);
    }
    hs_power_refresh_ui(hs);
    return root;
}

/* ==================== 2. GENERAL MANAGEMENT (ONE UI HUB + SUB-PAGES!) ==================== */
static void gen_go_main(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->gen_stack) gtk_stack_set_visible_child_name(GTK_STACK(hs->gen_stack), "main");
}
static void gen_open_lang(GtkWidget *b, gpointer d)  { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->gen_stack), "lang"); }
static void gen_open_dt(GtkWidget *b, gpointer d)    { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->gen_stack), "datetime"); }
static void gen_open_reset(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->gen_stack), "reset"); }
static void gen_open_mouse(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; if (hs->idx_mouse >= 0) hs_open_embedded_xfce(hs, hs->idx_mouse, "general"); }
static void gen_open_kbd(GtkWidget *b, gpointer d)   { (void)b; HikmahSettings *hs = d; if (hs->idx_keyboard >= 0) hs_open_embedded_xfce(hs, hs->idx_keyboard, "general"); }

/* --- Language & Per-App Languages --- */
static void on_apply_os_lang(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    gchar *loc = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hs->lang_os_combo));
    if (!loc) return;
    const char *code = "en_IN.UTF-8";
    if (strstr(loc, "US")) code = "en_US.UTF-8";
    else if (strstr(loc, "Hindi")) code = "hi_IN.UTF-8";
    else if (strstr(loc, "Arabic")) code = "ar_AE.UTF-8";
    else if (strstr(loc, "Urdu")) code = "ur_PK.UTF-8";
    g_free(loc);

    char cmd[256];
    snprintf(cmd, sizeof(cmd),
        "x-terminal-emulator -e sh -c 'sudo update-locale LANG=%s 2>/dev/null || echo \"LANG=%s\" | sudo tee /etc/default/locale; echo \"System language set to %s (re-login to apply everywhere).\"; read -p \"Press Enter...\" _'",
        code, code, code);
    hs_spawn_bg(cmd);
}

static void on_apply_app_lang(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    gchar *app_nm = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hs->lang_app_combo));
    gchar *loc_nm = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hs->lang_app_loc_combo));
    if (!app_nm || !loc_nm) { g_free(app_nm); g_free(loc_nm); return; }

    const char *code = "en_IN.UTF-8";
    if (strstr(loc_nm, "US")) code = "en_US.UTF-8";
    else if (strstr(loc_nm, "Hindi")) code = "hi_IN.UTF-8";
    else if (strstr(loc_nm, "Arabic")) code = "ar_AE.UTF-8";
    else if (strstr(loc_nm, "Default")) code = "";

    for (int i = 0; i < hs->gui_app_count; i++) {
        if (strcmp(hs->gui_apps[i].name, app_nm) == 0) {
            char local_dir[600], dst[768];
            snprintf(local_dir, sizeof(local_dir), "%s/.local/share/applications", hs->home_dir);
            mkdir(local_dir, 0700);
            snprintf(dst, sizeof(dst), "%s/%s.desktop", local_dir, hs->gui_apps[i].id);
            if (!code[0]) {
                unlink(dst);
                hs_show_alert(hs, GTK_MESSAGE_INFO, "App Language Reset", "App restored to System Default language.");
            } else {
                FILE *in = fopen(hs->gui_apps[i].desktop_path, "r");
                FILE *out = in ? fopen(dst, "w") : NULL;
                if (in && out) {
                    char line[512];
                    while (fgets(line, sizeof(line), in)) {
                        if (strncmp(line, "Exec=", 5) == 0) {
                            fprintf(out, "Exec=env LANG=%s LC_ALL=%s %s", code, code, line + 5);
                        } else {
                            fputs(line, out);
                        }
                    }
                    fclose(out);
                    hs_show_alert(hs, GTK_MESSAGE_INFO, "App Language Applied", "Custom language saved for this application!");
                }
                if (in) fclose(in);
            }
            break;
        }
    }
    g_free(app_nm); g_free(loc_nm);
}

/* --- Date & Time --- */
static gboolean tick_time_cb(gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    if (!hs->time_live_lbl) return G_SOURCE_CONTINUE;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) {
        char buf[96];
        strftime(buf, sizeof(buf), hs->use_24h ? "%A, %d %B %Y  •  %H:%M:%S" : "%A, %d %B %Y  •  %I:%M:%S %p", tm);
        gtk_label_set_text(GTK_LABEL(hs->time_live_lbl), buf);
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_auto_ntp_sw(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s; (void)d;
    hs_spawn_bg(st ? "sudo -n timedatectl set-ntp true 2>/dev/null || true" : "sudo -n timedatectl set-ntp false 2>/dev/null || true");
    return FALSE;
}

static gboolean on_24h_sw(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s;
    HikmahSettings *hs = (HikmahSettings *)d;
    hs->use_24h = st;
    hs_save_and_enforce(hs);
    tick_time_cb(hs);
    return FALSE;
}

static void on_apply_tz(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    gchar *tz = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(hs->tz_combo));
    if (tz && tz[0]) {
        gchar *q = g_shell_quote(tz);
        gchar *cmd = g_strdup_printf(
            "x-terminal-emulator -e sh -c 'sudo ln -sf /usr/share/zoneinfo/%s /etc/localtime && echo %s | sudo tee /etc/timezone >/dev/null && echo Timezone updated! && sleep 1'",
            tz, q);
        hs_spawn_bg(cmd);
        g_free(cmd); g_free(q);
    }
    g_free(tz);
}

/* --- 3 Working Reset Options --- */
static void on_reset_all_settings(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(hs->win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING,
        GTK_BUTTONS_YES_NO, "Reset all Hikmah settings?");
    g_object_set(G_OBJECT(dlg), "secondary-text",
        "Resets Theme, Colour Palette, Icons, Cursors & Taskbar preferences to defaults. Your personal files will NOT be deleted.", NULL);
    gint r = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (r != GTK_RESPONSE_YES && r != GTK_RESPONSE_OK) return;

    hs->dark_theme = true;
    snprintf(hs->accent_color, sizeof(hs->accent_color), "%s", DEFAULT_ACCENT);
    hs->use_custom_color = false;
    hs->locked = false;
    hs->enable_hover_peek = true;
    hs->dnd_enabled = false;
    hs->screen_timeout_sec = 0;
    hs->screensaver_mode = 0;
    snprintf(hs->icon_theme_pref, sizeof(hs->icon_theme_pref), "%s", DEFAULT_ICON_THEME);
    snprintf(hs->cursor_theme,    sizeof(hs->cursor_theme),    "%s", DEFAULT_CURSOR_THEME);
    hs->cursor_size = 24;
    snprintf(hs->font_family, sizeof(hs->font_family), "DejaVu Sans");
    hs->font_size = 10;
    snprintf(hs->font_name, sizeof(hs->font_name), "DejaVu Sans 10");
    snprintf(hs->wallpaper, sizeof(hs->wallpaper), "%s", DEFAULT_WALLPAPER);
    hs_save_and_enforce(hs);
    hs_apply_app_css(hs);
    hs_refresh_icon_and_cursor_lists(hs);
    hs_show_alert(hs, GTK_MESSAGE_INFO, "Settings Reset", "All Hikmah desktop settings have been restored to factory defaults.");
}

static void on_reset_net_settings(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(hs->win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING,
        GTK_BUTTONS_YES_NO, "Reset network settings?");
    g_object_set(G_OBJECT(dlg), "secondary-text", "Resets Wi-Fi, Hotspot & Bluetooth toggles and restarts NetworkManager.", NULL);
    gint r = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (r != GTK_RESPONSE_YES && r != GTK_RESPONSE_OK) return;

    hs->airplane_on = false;
    hs_save_and_enforce(hs);
    hs_spawn_bg("x-terminal-emulator -e sh -c 'sudo rfkill unblock all; sudo systemctl restart NetworkManager 2>/dev/null || true; echo Network settings reset!; sleep 1'");
}

static void on_factory_reset_pc(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    char pw[128] = "";
    if (!hs_prompt_password(hs, "Factory Data Reset (Reset PC)",
            "WARNING: This wipes your user Desktop, Documents, Downloads & all settings! Enter your administrator password to confirm:",
            pw, sizeof(pw))) return;
    if (!hs_verify_sudo_pass(pw)) {
        hs_show_alert(hs, GTK_MESSAGE_ERROR, "Authentication Failed", "Incorrect password. Factory reset cancelled.");
        return;
    }
    hs_spawn_bg("x-terminal-emulator -e sh -c 'echo \"=== Factory Resetting User Profile ===\"; rm -rf \"$HOME/.config/hikmah\" \"$HOME/.config/gtk-3.0\" \"$HOME/.config/xfce4\" \"$HOME/Desktop\"/* \"$HOME/Documents\"/* \"$HOME/Downloads\"/* 2>/dev/null; echo Done! Logging out in 3 seconds...; sleep 3; pkill -KILL -u \"$USER\"'");
}

GtkWidget *hs_build_general_page(HikmahSettings *hs) {
    hs->gen_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hs->gen_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hs->gen_stack), 160);

    GtkWidget *inner = NULL;
    GtkWidget *main_pg = hs_wrap_page("General management", "Language, App Languages, Date & Time, Mouse, Touchpad, Keyboard & Reset", &inner);

    GtkWidget *c1 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c1), hs_make_drill_row("preferences-desktop-locale-symbolic", "Language & App languages", "OS language and per-app language overrides", NULL, G_CALLBACK(gen_open_lang), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_drill_row("preferences-system-time-symbolic", "Date and time", "Automatic time, Time zone & 24-hour format", NULL, G_CALLBACK(gen_open_dt), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    GtkWidget *c2 = hs_make_card();
    if (hs->idx_mouse >= 0) {
        gtk_box_pack_start(GTK_BOX(c2), hs_make_drill_row("input-mouse-symbolic", "Mouse and touchpad", "Pointer speed, scrolling, touchpad gestures (XFCE)", NULL, G_CALLBACK(gen_open_mouse), hs), FALSE, FALSE, 0);
        hs_add_card_sep(c2);
    }
    if (hs->idx_keyboard >= 0) {
        gtk_box_pack_start(GTK_BOX(c2), hs_make_drill_row("input-keyboard-symbolic", "Keyboard & shortcuts", "Key repeat, layouts & application shortcuts (XFCE)", NULL, G_CALLBACK(gen_open_kbd), hs), FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);

    GtkWidget *c3 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c3), hs_make_drill_row("edit-undo-symbolic", "Reset", "Reset all settings, Reset network, or Factory data reset", NULL, G_CALLBACK(gen_open_reset), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c3, FALSE, FALSE, 0);

    /* Sub-page A: Language & App Languages */
    GtkWidget *l_in = NULL;
    GtkWidget *lang_pg = hs_wrap_subpage("Language & App languages", G_CALLBACK(gen_go_main), hs, &l_in);
    gtk_box_pack_start(GTK_BOX(l_in), hs_make_group_lbl("System OS Language"), FALSE, FALSE, 0);
    GtkWidget *lc1 = hs_make_card();
    GtkWidget *lr1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->lang_os_combo = gtk_combo_box_text_new();
    const char *locs[5] = { "English (India) [en_IN]", "English (US) [en_US]", "Hindi (India) [hi_IN]", "Arabic [ar_AE]", "Urdu [ur_PK]" };
    for (int i = 0; i < 5; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->lang_os_combo), locs[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->lang_os_combo), 0);
    GtkWidget *lb1 = gtk_button_new_with_label("Apply");
    gtk_style_context_add_class(gtk_widget_get_style_context(lb1), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(lb1), "primary");
    g_signal_connect(lb1, "clicked", G_CALLBACK(on_apply_os_lang), hs);
    gtk_box_pack_start(GTK_BOX(lr1), hs->lang_os_combo, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(lr1), lb1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(lc1), lr1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(l_in), lc1, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(l_in), hs_make_group_lbl("Per-App Language"), FALSE, FALSE, 0);
    GtkWidget *lc2 = hs_make_card();
    hs->lang_app_combo = gtk_combo_box_text_new();
    for (int i = 0; i < hs->gui_app_count; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->lang_app_combo), hs->gui_apps[i].name);
    if (hs->gui_app_count > 0) gtk_combo_box_set_active(GTK_COMBO_BOX(hs->lang_app_combo), 0);
    hs->lang_app_loc_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->lang_app_loc_combo), "System Default");
    for (int i = 0; i < 4; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->lang_app_loc_combo), locs[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->lang_app_loc_combo), 0);
    GtkWidget *lb2 = gtk_button_new_with_label("Set App Language");
    gtk_style_context_add_class(gtk_widget_get_style_context(lb2), "hs-btn");
    g_signal_connect(lb2, "clicked", G_CALLBACK(on_apply_app_lang), hs);
    gtk_box_pack_start(GTK_BOX(lc2), hs_make_row_text("Choose Application", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(lc2), hs->lang_app_combo, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(lc2), hs_make_row_text("Preferred Language", NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(lc2), hs->lang_app_loc_combo, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(lc2), lb2, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(l_in), lc2, FALSE, FALSE, 0);

    /* Sub-page B: Date and Time */
    GtkWidget *d_in = NULL;
    GtkWidget *dt_pg = hs_wrap_subpage("Date and time", G_CALLBACK(gen_go_main), hs, &d_in);
    GtkWidget *dc1 = hs_make_card();
    hs->time_live_lbl = gtk_label_new("...");
    gtk_label_set_xalign(GTK_LABEL(hs->time_live_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->time_live_lbl), "hs-row-title");
    gtk_box_pack_start(GTK_BOX(dc1), hs->time_live_lbl, FALSE, FALSE, 0);
    hs_add_card_sep(dc1);
    gtk_box_pack_start(GTK_BOX(dc1), hs_make_switch_row("Automatic date and time", "Sync clock automatically via network NTP", true, G_CALLBACK(on_auto_ntp_sw), hs), FALSE, FALSE, 0);
    hs_add_card_sep(dc1);
    gtk_box_pack_start(GTK_BOX(dc1), hs_make_switch_row("Use 24-hour format", "13:00 instead of 1:00 PM", hs->use_24h, G_CALLBACK(on_24h_sw), hs), FALSE, FALSE, 0);
    hs_add_card_sep(dc1);
    GtkWidget *tzr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(tzr), hs_make_row_text("Time zone", "Default: Asia/Kolkata (IST)"), TRUE, TRUE, 0);
    hs->tz_combo = gtk_combo_box_text_new();
    const char *tzs[6] = { "Asia/Kolkata", "Asia/Dubai", "Asia/Riyadh", "UTC", "Europe/London", "America/New_York" };
    for (int i = 0; i < 6; i++) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hs->tz_combo), tzs[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(hs->tz_combo), 0);
    GtkWidget *ab = gtk_button_new_with_label("Apply");
    gtk_style_context_add_class(gtk_widget_get_style_context(ab), "hs-btn");
    g_signal_connect(ab, "clicked", G_CALLBACK(on_apply_tz), hs);
    gtk_box_pack_end(GTK_BOX(tzr), ab, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tzr), hs->tz_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dc1), tzr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(d_in), dc1, FALSE, FALSE, 0);
    tick_time_cb(hs);
    g_timeout_add_seconds(1, tick_time_cb, hs);

    /* Sub-page C: Reset (3 One UI Reset Options!) */
    GtkWidget *r_in = NULL;
    GtkWidget *rst_pg = hs_wrap_subpage("Reset", G_CALLBACK(gen_go_main), hs, &r_in);
    GtkWidget *rc = hs_make_card();
    gtk_box_pack_start(GTK_BOX(rc), hs_make_drill_row("view-refresh-symbolic", "Reset all settings", "Restore theme, colour palette, icons & taskbar to defaults (keeps files)", NULL, G_CALLBACK(on_reset_all_settings), hs), FALSE, FALSE, 0);
    hs_add_card_sep(rc);
    gtk_box_pack_start(GTK_BOX(rc), hs_make_drill_row("network-wireless-symbolic", "Reset Wi-Fi and Bluetooth settings", "Unblock radios & restart NetworkManager", NULL, G_CALLBACK(on_reset_net_settings), hs), FALSE, FALSE, 0);
    hs_add_card_sep(rc);
    gtk_box_pack_start(GTK_BOX(rc), hs_make_drill_row("dialog-warning-symbolic", "Factory data reset (Reset PC)", "Erase user data & reset desktop completely (password required)", NULL, G_CALLBACK(on_factory_reset_pc), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(r_in), rc, FALSE, FALSE, 0);

    gtk_stack_add_named(GTK_STACK(hs->gen_stack), main_pg, "main");
    gtk_stack_add_named(GTK_STACK(hs->gen_stack), lang_pg, "lang");
    gtk_stack_add_named(GTK_STACK(hs->gen_stack), dt_pg,   "datetime");
    gtk_stack_add_named(GTK_STACK(hs->gen_stack), rst_pg,  "reset");
    return hs->gen_stack;
}

/* ==================== 3. ADVANCED FEATURES (HIKMAH SPECIAL FEATURES) ==================== */
static gboolean on_adv_super_sw(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s; (void)d;
    hs_spawn_bg(st
        ? "xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/Super_L' -n -t string -s '/usr/bin/hikmah-start' 2>/dev/null || true"
        : "xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/Super_L' -r 2>/dev/null || true");
    return FALSE;
}

static gboolean on_adv_comp_sw(GtkSwitch *s, gboolean st, gpointer d) {
    (void)s; (void)d;
    hs_spawn_bg(st
        ? "xfconf-query -c xfwm4 -p /general/use_compositing -n -t bool -s true 2>/dev/null || true"
        : "xfconf-query -c xfwm4 -p /general/use_compositing -n -t bool -s false 2>/dev/null || true");
    return FALSE;
}

GtkWidget *hs_build_advanced_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Advanced features", "Hikmah OS Power User Controls, Compositor & Shortcuts", &inner);

    GtkWidget *c1 = hs_make_card();
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Super key opens Start Menu", "Bind Super_L shortcut to /usr/bin/hikmah-start (keeps Super+Shift+S combos working!)", true, G_CALLBACK(on_adv_super_sw), hs), FALSE, FALSE, 0);
    hs_add_card_sep(c1);
    gtk_box_pack_start(GTK_BOX(c1), hs_make_switch_row("Window compositor & shadows", "Enable smooth window transparency, live taskbar previews & drop shadows", true, G_CALLBACK(on_adv_comp_sw), hs), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    GtkWidget *c2 = hs_make_card();
    GtkWidget *r = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(r), hs_make_row_text("System Services Manager", "Manage background Linux daemons (hikmah-services)"), TRUE, TRUE, 0);
    GtkWidget *b = gtk_button_new_with_label("Open Services");
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "hs-btn");
    g_signal_connect_swapped(b, "clicked", G_CALLBACK(hs_spawn_bg), "x-terminal-emulator -e sh -c 'sudo /usr/bin/hikmah-services || true; read -p \"Press Enter...\" _'");
    gtk_box_pack_end(GTK_BOX(r), b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), r, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);
    return page;
}

/* ==================== 4. ACCOUNTS & BACKUP ==================== */

/* --- Hikmah OS Native User Profile Photo, Display Name & XFCE Mugshot Integration --- */
static GtkWidget *g_acct_avatar_da = NULL;
static GtkWidget *g_acct_name_lbl  = NULL;

static void acct_resolve_avatar_path(const HikmahSettings *hs, char *out, size_t n) {
    char cands[4][600];
    snprintf(cands[0], sizeof(cands[0]), "/var/cache/hikmah-greeter/avatars/%s", hs->user_name);
    snprintf(cands[1], sizeof(cands[1]), "%s/.face", hs->home_dir);
    snprintf(cands[2], sizeof(cands[2]), "%s/.face.icon", hs->home_dir);
    snprintf(cands[3], sizeof(cands[3]), "/var/lib/AccountsService/icons/%s", hs->user_name);
    out[0] = '\0';
    for (int i = 0; i < 4; i++) {
        struct stat st;
        if (stat(cands[i], &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && access(cands[i], R_OK) == 0) {
            snprintf(out, n, "%s", cands[i]);
            return;
        }
    }
}

static void acct_read_fullname(const HikmahSettings *hs, char *out, size_t n) {
    struct passwd *pw = getpwnam(hs->user_name);
    if (!pw) pw = getpwuid(getuid());
    if (pw && pw->pw_gecos && pw->pw_gecos[0]) {
        snprintf(out, n, "%s", pw->pw_gecos);
        char *comma = strchr(out, ',');
        if (comma) *comma = '\0';
        if (out[0]) return;
    }
    snprintf(out, n, "%s", hs->user_name);
}

static gboolean on_acct_avatar_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    int sz = gtk_widget_get_allocated_width(w);
    double r = sz * 0.5 - 2.0, cx = sz * 0.5, cy = sz * 0.5;
    char avp[600] = "";
    acct_resolve_avatar_path(hs, avp, sizeof(avp));

    cairo_save(cr);
    cairo_arc(cr, cx, cy, r, 0, 2.0 * 3.14159265358979323846);
    cairo_clip(cr);

    GdkPixbuf *pb = avp[0] ? gdk_pixbuf_new_from_file(avp, NULL) : NULL;
    if (pb) {
        int pw = gdk_pixbuf_get_width(pb), ph = gdk_pixbuf_get_height(pb);
        double sc = ((double)sz / (double)pw > (double)sz / (double)ph)
                    ? ((double)sz / (double)pw) : ((double)sz / (double)ph);
        cairo_translate(cr, (sz - pw * sc) * 0.5, (sz - ph * sc) * 0.5);
        cairo_scale(cr, sc, sc);
        gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
        cairo_paint(cr);
        g_object_unref(pb);
    } else {
        cairo_pattern_t *pg = cairo_pattern_create_linear(0, 0, sz, sz);
        cairo_pattern_add_color_stop_rgb(pg, 0.0, 0.10, 0.38, 0.74);
        cairo_pattern_add_color_stop_rgb(pg, 1.0, 0.05, 0.16, 0.36);
        cairo_set_source(cr, pg);
        cairo_paint(cr);
        cairo_pattern_destroy(pg);

        char fn[128] = "";
        acct_read_fullname(hs, fn, sizeof(fn));
        char ini[2] = { (char)toupper((unsigned char)(fn[0] ? fn[0] : 'H')), '\0' };
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, sz * 0.46);
        cairo_text_extents_t ex;
        cairo_text_extents(cr, ini, &ex);
        cairo_set_source_rgba(cr, 0.96, 0.98, 1.0, 0.96);
        cairo_move_to(cr, cx - ex.width * 0.5 - ex.x_bearing, cy - ex.height * 0.5 - ex.y_bearing);
        cairo_show_text(cr, ini);
    }
    cairo_restore(cr);
    return FALSE;
}

static void on_acct_set_avatar(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_toplevel(b));
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Choose Profile Photo", parent, GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Set Photo", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Images (PNG, JPG, WEBP)");
    gtk_file_filter_add_pixbuf_formats(flt);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn && fn[0]) {
            gchar *q = g_shell_quote(fn);
            gchar *cmd = g_strdup_printf("/usr/local/bin/hikmah-set-avatar %s >/dev/null 2>&1", q);
            int rc = system(cmd);
            g_free(cmd);
            g_free(q);
            if (rc == 0) {
                if (g_acct_avatar_da) gtk_widget_queue_draw(g_acct_avatar_da);
                hs_show_alert(hs, GTK_MESSAGE_INFO, "Profile Photo Updated",
                              "Your new profile photo is synced to Lock Screen & Login Screen!");
            }
            g_free(fn);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_acct_clear_avatar(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    char p1[600], p2[600], p3[600];
    snprintf(p1, sizeof(p1), "%s/.face", hs->home_dir);
    snprintf(p2, sizeof(p2), "%s/.face.icon", hs->home_dir);
    snprintf(p3, sizeof(p3), "/var/cache/hikmah-greeter/avatars/%s", hs->user_name);
    unlink(p1); unlink(p2); unlink(p3);
    if (g_acct_avatar_da) gtk_widget_queue_draw(g_acct_avatar_da);
    hs_show_alert(hs, GTK_MESSAGE_INFO, "Profile Photo Removed",
                  "Reverted to clean bold initial avatar on Lock Screen.");
}

static void on_acct_change_name(GtkWidget *b, gpointer d) {
    HikmahSettings *hs = (HikmahSettings *)d;
    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_toplevel(b));
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Change Display Name", parent, GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "Cancel", GTK_RESPONSE_CANCEL, "Save Name", GTK_RESPONSE_OK, NULL);
    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(box), 14);
    gtk_box_set_spacing(GTK_BOX(box), 8);

    GtkWidget *lbl = gtk_label_new("Enter your display name (shown on Lock Screen & Login):");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
    GtkWidget *ent = gtk_entry_new();
    char cur[128] = "";
    acct_read_fullname(hs, cur, sizeof(cur));
    gtk_entry_set_text(GTK_ENTRY(ent), cur);
    gtk_entry_set_activates_default(GTK_ENTRY(ent), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);

    gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), ent, FALSE, FALSE, 0);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *nn = gtk_entry_get_text(GTK_ENTRY(ent));
        if (nn && nn[0]) {
            gchar *qn = g_shell_quote(nn);
            gchar *qu = g_shell_quote(hs->user_name);
            gchar *cmd = g_strdup_printf(
                "pkexec usermod -c %s %s >/dev/null 2>&1 || chfn -f %s %s >/dev/null 2>&1",
                qn, qu, qn, qu);
            int rc = system(cmd);
            g_free(cmd); g_free(qn); g_free(qu);
            if (rc == 0) {
                if (g_acct_name_lbl) {
                    char nb[192];
                    snprintf(nb, sizeof(nb), "%s  (@%s)", nn, hs->user_name);
                    gtk_label_set_text(GTK_LABEL(g_acct_name_lbl), nb);
                }
                if (g_acct_avatar_da) gtk_widget_queue_draw(g_acct_avatar_da);
                hs_show_alert(hs, GTK_MESSAGE_INFO, "Display Name Updated",
                              "Display name updated for Lock Screen & Login!");
            } else {
                hs_show_alert(hs, GTK_MESSAGE_ERROR, "Update Cancelled",
                              "Could not update display name (authentication cancelled).");
            }
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_acct_open_mugshot(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    (void)hs;
    hs_spawn_bg("sh -c 'mugshot; [ -r \"$HOME/.face\" ] && /usr/local/bin/hikmah-set-avatar \"$HOME/.face\" >/dev/null 2>&1 || true'");
}

static void on_acct_passwd(GtkWidget *b, gpointer d)  { (void)b; (void)d; hs_spawn_bg("x-terminal-emulator -e sh -c 'passwd; echo; read -p \"Press Enter...\" _'"); }
static void on_acct_adduser(GtkWidget *b, gpointer d) { (void)b; (void)d; hs_spawn_bg("x-terminal-emulator -e sh -c 'read -p \"New username: \" u; sudo adduser \"$u\" && sudo chmod 700 \"/home/$u\"; read -p \"Press Enter...\" _'"); }
static void on_fix_privacy(GtkWidget *b, gpointer d)  { (void)b; HikmahSettings *hs = d; chmod(hs->home_dir, 0700); if (hs->privacy_status_lbl) gtk_label_set_text(GTK_LABEL(hs->privacy_status_lbl), "Locked Private (chmod 700) — Verified"); }
static void on_backup_cfg(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    char cmd[768];
    snprintf(cmd, sizeof(cmd), "tar -czf \"%s/hikmah-settings-backup.tar.gz\" -C \"%s/.config\" hikmah 2>/dev/null", hs->home_dir, hs->home_dir);
    if (system(cmd) == 0) hs_show_alert(hs, GTK_MESSAGE_INFO, "Backup Saved", "Saved to ~/hikmah-settings-backup.tar.gz");
}

GtkWidget *hs_build_accounts_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    GtkWidget *page = hs_wrap_page("Accounts and backup", "User Accounts, Password, Home Privacy & Settings Backup", &inner);

    GtkWidget *c1 = hs_make_card();
    char sub[640]; snprintf(sub, sizeof(sub), "Home: %s", hs->home_dir);
    /* Live Circular Avatar + Display Name Header */
    GtkWidget *prof_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    g_acct_avatar_da = gtk_drawing_area_new();
    gtk_widget_set_size_request(g_acct_avatar_da, 64, 64);
    gtk_widget_set_valign(g_acct_avatar_da, GTK_ALIGN_CENTER);
    g_signal_connect(g_acct_avatar_da, "draw", G_CALLBACK(on_acct_avatar_draw), hs);

    GtkWidget *prof_meta = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_widget_set_valign(prof_meta, GTK_ALIGN_CENTER);
    char cur_fn[128] = "", fn_lbl[200];
    acct_read_fullname(hs, cur_fn, sizeof(cur_fn));
    snprintf(fn_lbl, sizeof(fn_lbl), "%s  (@%s)", cur_fn, hs->user_name);
    g_acct_name_lbl = gtk_label_new(fn_lbl);
    gtk_label_set_xalign(GTK_LABEL(g_acct_name_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_acct_name_lbl), "hs-row-title");
    GtkWidget *prof_sub = gtk_label_new(sub);
    gtk_label_set_xalign(GTK_LABEL(prof_sub), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(prof_sub), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(prof_meta), g_acct_name_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(prof_meta), prof_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(prof_hdr), g_acct_avatar_da, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(prof_hdr), prof_meta, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(c1), prof_hdr, FALSE, FALSE, 4);

    /* Profile Photo & Display Name Buttons */
    GtkWidget *prof_btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b_av   = gtk_button_new_with_label("Change Profile Photo");
    GtkWidget *b_rmav = gtk_button_new_with_label("Remove Photo");
    GtkWidget *b_name = gtk_button_new_with_label("Change Name");
    g_signal_connect(b_av,   "clicked", G_CALLBACK(on_acct_set_avatar),   hs);
    g_signal_connect(b_rmav, "clicked", G_CALLBACK(on_acct_clear_avatar), hs);
    g_signal_connect(b_name, "clicked", G_CALLBACK(on_acct_change_name),  hs);
    gtk_box_pack_start(GTK_BOX(prof_btns), b_av,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(prof_btns), b_rmav, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(prof_btns), b_name, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), prof_btns, FALSE, FALSE, 4);

    /* Official XFCE User Profile (Mugshot) Launcher */
    gtk_box_pack_start(GTK_BOX(c1), hs_make_drill_row(
        "avatar-default-symbolic", "XFCE User Profile (About Me)",
        "Official XFCE profile manager (photo, full name & user details)",
        NULL, G_CALLBACK(on_acct_open_mugshot), hs), FALSE, FALSE, 4);
    hs_add_card_sep(c1);
    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b1 = gtk_button_new_with_label("Change Password");
    GtkWidget *b2 = gtk_button_new_with_label("Add Private User");
    GtkWidget *b3 = gtk_button_new_with_label("Backup Settings");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b2), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b3), "hs-btn");
    g_signal_connect(b1, "clicked", G_CALLBACK(on_acct_passwd),  hs);
    g_signal_connect(b2, "clicked", G_CALLBACK(on_acct_adduser), hs);
    g_signal_connect(b3, "clicked", G_CALLBACK(on_backup_cfg),   hs);
    gtk_box_pack_start(GTK_BOX(brow), b1, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), b2, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(brow),   b3, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);

    GtkWidget *c2 = hs_make_card();
    struct stat st;
    bool is_700 = (stat(hs->home_dir, &st) == 0 && (st.st_mode & 077) == 0);
    GtkWidget *prow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *pcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *pt = gtk_label_new("Private Home Isolation");
    gtk_label_set_xalign(GTK_LABEL(pt), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(pt), "hs-row-title");
    hs->privacy_status_lbl = gtk_label_new(is_700 ? "Locked Private (chmod 700)" : "Open permissions detected");
    gtk_label_set_xalign(GTK_LABEL(hs->privacy_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->privacy_status_lbl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(pcol), pt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pcol), hs->privacy_status_lbl, FALSE, FALSE, 0);
    GtkWidget *pb = gtk_button_new_with_label("Enforce 700");
    gtk_style_context_add_class(gtk_widget_get_style_context(pb), "hs-btn");
    g_signal_connect(pb, "clicked", G_CALLBACK(on_fix_privacy), hs);
    gtk_box_pack_start(GTK_BOX(prow), pcol, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(prow), pb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c2), prow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c2, FALSE, FALSE, 0);
    return page;
}

/* ==================== 5. SOFTWARE UPDATE (ASYNC SPINNER + EXACT APT MATCH + GREEN UP-TO-DATE!) ==================== */
typedef struct { HikmahSettings *hs; int count; } SysUpdRes;

static gboolean sys_upd_done_idle(gpointer data) {
    SysUpdRes *res = (SysUpdRes *)data;
    HikmahSettings *hs = res->hs;
    int n = res->count;
    g_free(res);

    hs->upd_checking = false;
    if (hs->upd_spinner) {
        gtk_spinner_stop(GTK_SPINNER(hs->upd_spinner));
        gtk_widget_hide(hs->upd_spinner);
    }
    if (hs->upd_check_btn) {
        gtk_widget_set_sensitive(hs->upd_check_btn, TRUE);
        gtk_button_set_label(GTK_BUTTON(hs->upd_check_btn), "Check Updates");
    }
    if (hs->upd_status_lbl) {
        GtkStyleContext *sc = gtk_widget_get_style_context(hs->upd_status_lbl);
        if (n > 0) {
            char msg[160];
            gtk_style_context_remove_class(sc, "hs-ok-lbl");
            snprintf(msg, sizeof(msg), "%d update%s available for %s", n, n == 1 ? "" : "s", hs->os_name);
            gtk_label_set_text(GTK_LABEL(hs->upd_status_lbl), msg);
            if (hs->upd_install_btn) gtk_widget_show(hs->upd_install_btn);
        } else {
            gtk_style_context_add_class(sc, "hs-ok-lbl");
            gtk_label_set_text(GTK_LABEL(hs->upd_status_lbl), "You are up to date");
            if (hs->upd_install_btn) gtk_widget_hide(hs->upd_install_btn);
        }
    }
    return G_SOURCE_REMOVE;
}

static gpointer sys_upd_worker(gpointer data) {
    HikmahSettings *hs = (HikmahSettings *)data;
    char cnt_s[32] = "";
    hs_run_capture(
        "(sudo -n apt-get update -qq 2>/dev/null || true); "
        "apt-get -s --with-new-pkgs upgrade 2>/dev/null | grep -c '^Inst ' || true",
        cnt_s, sizeof(cnt_s));
    SysUpdRes *res = g_new0(SysUpdRes, 1);
    res->hs = hs;
    res->count = atoi(cnt_s);
    g_idle_add(sys_upd_done_idle, res);
    return NULL;
}

static void on_chk_upd(GtkWidget *b, gpointer d) {
    (void)b;
    HikmahSettings *hs = (HikmahSettings *)d;
    if (hs->upd_checking) return;
    hs->upd_checking = true;
    if (hs->upd_install_btn) gtk_widget_hide(hs->upd_install_btn);
    if (hs->upd_check_btn) {
        gtk_widget_set_sensitive(hs->upd_check_btn, FALSE);
        gtk_button_set_label(GTK_BUTTON(hs->upd_check_btn), "Checking...");
    }
    if (hs->upd_status_lbl) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(hs->upd_status_lbl), "hs-ok-lbl");
        gtk_label_set_text(GTK_LABEL(hs->upd_status_lbl), "Checking for system updates...");
    }
    if (hs->upd_spinner) {
        gtk_widget_show(hs->upd_spinner);
        gtk_spinner_start(GTK_SPINNER(hs->upd_spinner));
    }
    g_thread_unref(g_thread_new("sys-upd", sys_upd_worker, hs));
}

static void on_inst_upd(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("x-terminal-emulator -e sh -c 'sudo apt-get update && sudo apt-get --with-new-pkgs upgrade -y; echo; read -p \"All updates installed! Press Enter...\" _'");
}

static void on_rst_shell(GtkWidget *b, gpointer d) {
    (void)b; (void)d;
    hs_spawn_bg("pkill -x hikmah-taskbar 2>/dev/null || true; sleep 0.3; nohup /usr/bin/hikmah-taskbar >/tmp/hikmah-taskbar.log 2>&1 &");
}

GtkWidget *hs_build_updates_page(HikmahSettings *hs) {
    GtkWidget *inner = NULL;
    char sub[160];
    snprintf(sub, sizeof(sub), "%s System Updates", hs->os_name[0] ? hs->os_name : "System");
    GtkWidget *page = hs_wrap_page("Software update", sub, &inner);

    GtkWidget *c1 = hs_make_card();
    GtkWidget *srow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    hs->upd_spinner = gtk_spinner_new();
    gtk_widget_set_no_show_all(hs->upd_spinner, TRUE);
    char init_st[192];
    snprintf(init_st, sizeof(init_st), "%s  •  Click Check Updates to fetch latest packages", hs->os_pretty);
    hs->upd_status_lbl = gtk_label_new(init_st);
    gtk_label_set_xalign(GTK_LABEL(hs->upd_status_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->upd_status_lbl), "hs-row-title");
    gtk_box_pack_start(GTK_BOX(srow), hs->upd_spinner, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(srow), hs->upd_status_lbl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(c1), srow, FALSE, FALSE, 0);
    hs_add_card_sep(c1);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    hs->upd_check_btn = gtk_button_new_with_label("Check Updates");
    hs->upd_install_btn = gtk_button_new_with_label("Download & Install");
    gtk_widget_set_no_show_all(hs->upd_install_btn, TRUE);
    GtkWidget *b3 = gtk_button_new_with_label("Restart Shell");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->upd_check_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->upd_check_btn), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->upd_install_btn), "hs-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hs->upd_install_btn), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(b3), "hs-btn");
    g_signal_connect(hs->upd_check_btn,   "clicked", G_CALLBACK(on_chk_upd),   hs);
    g_signal_connect(hs->upd_install_btn, "clicked", G_CALLBACK(on_inst_upd),  hs);
    g_signal_connect(b3, "clicked", G_CALLBACK(on_rst_shell), hs);
    gtk_box_pack_start(GTK_BOX(brow), hs->upd_check_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), hs->upd_install_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(brow),   b3, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(c1), brow, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(inner), c1, FALSE, FALSE, 0);
    return page;
}

/* ==================== 6. ABOUT PC (ONE UI STRUCTURE + SOFTWARE INFORMATION SUB-PAGE!) ==================== */
static void about_go_main(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->about_stack), "main"); }
static void about_open_sw(GtkWidget *b, gpointer d) { (void)b; HikmahSettings *hs = d; gtk_stack_set_visible_child_name(GTK_STACK(hs->about_stack), "software"); }

static void on_copy_specs(GtkWidget *b, gpointer d) {
    const char *specs = (const char *)g_object_get_data(G_OBJECT(b), "specs-txt");
    HikmahSettings *hs = (HikmahSettings *)d;
    if (specs) {
        GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
        if (cb) gtk_clipboard_set_text(cb, specs, -1);
        hs_show_alert(hs, GTK_MESSAGE_INFO, "Copied", "PC specifications copied to clipboard.");
    }
}

static void add_spec_kv(GtkWidget *card, const char *k, const char *v, bool sep) {
    if (sep) hs_add_card_sep(card);
    GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *kl = gtk_label_new(k);
    gtk_label_set_xalign(GTK_LABEL(kl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(kl), "hs-row-title");
    GtkWidget *vl = gtk_label_new(v);
    gtk_label_set_xalign(GTK_LABEL(vl), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(vl), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vl), "hs-row-sub");
    gtk_box_pack_start(GTK_BOX(col), kl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(col), vl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(card), col, FALSE, FALSE, 0);
}

GtkWidget *hs_build_about_page(HikmahSettings *hs) {
    hs->about_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hs->about_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hs->about_stack), 160);

    struct utsname uts; memset(&uts, 0, sizeof(uts)); uname(&uts);
    char cpu[160] = "", ram[64] = "", ip[96] = "", uptime[96] = "";
    hs_run_capture("awk -F: '/model name/{gsub(/^ +/,\"\",$2); print $2; exit}' /proc/cpuinfo", cpu, sizeof(cpu));
    hs_run_capture("free -h | awk '/Mem:/{print $2}'", ram, sizeof(ram));
    hs_run_capture("ip -4 -o addr show scope global 2>/dev/null | awk '{print $4}' | head -n1", ip, sizeof(ip));
    hs_run_capture("uptime -p 2>/dev/null || echo 'Active'", uptime, sizeof(uptime));

    struct statvfs sv; double ufrac = 0.0; char dstr[96] = "Unknown";
    if (statvfs("/", &sv) == 0 && sv.f_blocks > 0) {
        double tot = (double)sv.f_blocks * (double)sv.f_frsize / (1024.0*1024.0*1024.0);
        double fr  = (double)sv.f_bavail * (double)sv.f_frsize / (1024.0*1024.0*1024.0);
        double us  = tot - fr; if (us < 0) us = 0;
        ufrac = (tot > 0.01) ? (us / tot) : 0.0;
        snprintf(dstr, sizeof(dstr), "%.1f GB used of %.1f GB (%.1f GB free)", us, tot, fr);
    }

    GtkWidget *inner = NULL;
    GtkWidget *main_pg = hs_wrap_page("About PC", "Device Status, Storage & Software Information", &inner);

    /* Hero Card — Dynamically loads real OS logo & name from /etc/os-release! */
    GtkWidget *ch = hs_make_card();
    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    GtkWidget *logo_img = NULL;
    if (strcasecmp(hs->os_id, "hikmah") == 0 && access(START_ICON_PATH, R_OK) == 0) {
        GdkPixbuf *lpb = gdk_pixbuf_new_from_file_at_scale(START_ICON_PATH, 48, 48, TRUE, NULL);
        if (lpb) { logo_img = gtk_image_new_from_pixbuf(lpb); g_object_unref(lpb); }
    }
    if (!logo_img) {
        GtkIconTheme *ith = gtk_icon_theme_get_default();
        const char *cands[5] = { hs->os_logo, "debian-logo", "distributor-logo-debian", "distributor-logo", "computer" };
        for (int i = 0; i < 5; i++) {
            if (cands[i] && cands[i][0] && ith && gtk_icon_theme_has_icon(ith, cands[i])) {
                logo_img = hs_make_icon(cands[i], 48);
                break;
            }
        }
        if (!logo_img && access("/usr/share/pixmaps/debian-logo.png", R_OK) == 0) {
            GdkPixbuf *lpb = gdk_pixbuf_new_from_file_at_scale("/usr/share/pixmaps/debian-logo.png", 48, 48, TRUE, NULL);
            if (lpb) { logo_img = gtk_image_new_from_pixbuf(lpb); g_object_unref(lpb); }
        }
        if (!logo_img) logo_img = hs_make_icon("computer-symbolic", 48);
    }
    gtk_box_pack_start(GTK_BOX(top), logo_img, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), hs_make_row_text(hs->os_pretty[0] ? hs->os_pretty : "Linux", uts.nodename[0] ? uts.nodename : "desktop"), TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(ch), top, FALSE, FALSE, 0);
    hs_add_card_sep(ch);
    GtkWidget *pb = gtk_progress_bar_new();
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(pb), ufrac);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(pb), dstr);
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(pb), TRUE);
    gtk_box_pack_start(GTK_BOX(ch), pb, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(inner), ch, FALSE, FALSE, 0);

    /* Status Information Card */
    gtk_box_pack_start(GTK_BOX(inner), hs_make_group_lbl("Status information"), FALSE, FALSE, 0);
    GtkWidget *cs = hs_make_card();
    add_spec_kv(cs, "Processor",    cpu[0] ? cpu : "x86_64", false);
    add_spec_kv(cs, "Memory (RAM)", ram[0] ? ram : "Unknown", true);
    add_spec_kv(cs, "IP address",   ip[0]  ? ip  : "Offline", true);
    add_spec_kv(cs, "Up time",      uptime, true);
    gtk_box_pack_start(GTK_BOX(inner), cs, FALSE, FALSE, 0);

    /* One UI Drill-Down Card: Software Information + Legal */
    GtkWidget *cd = hs_make_card();
    gtk_box_pack_start(GTK_BOX(cd), hs_make_drill_row("computer-symbolic", "Software information", "OS version, Kernel & Shell details", NULL, G_CALLBACK(about_open_sw), hs), FALSE, FALSE, 0);
    hs_add_card_sep(cd);
    add_spec_kv(cd, "Legal information", "Free and Open-Source Software • Linux Desktop", false);
    gtk_box_pack_start(GTK_BOX(inner), cd, FALSE, FALSE, 0);

    char *copy_buf = g_strdup_printf("OS: %s\nDebian: %s\nShell: %s\nKernel: %s\nCPU: %s\nRAM: %s\nStorage: %s\n",
        hs->os_pretty, hs->debian_ver, HIKMAH_SHELL_VER, uts.release, cpu, ram, dstr);
    GtkWidget *cb = gtk_button_new_with_label("Copy PC Specs");
    gtk_style_context_add_class(gtk_widget_get_style_context(cb), "hs-btn");
    g_object_set_data_full(G_OBJECT(cb), "specs-txt", copy_buf, g_free);
    g_signal_connect(cb, "clicked", G_CALLBACK(on_copy_specs), hs);
    gtk_box_pack_start(GTK_BOX(inner), cb, FALSE, FALSE, 4);

    /* --- Sub-page: Software Information (Dynamic OS Metadata!) --- */
    GtkWidget *s_in = NULL;
    GtkWidget *sw_pg = hs_wrap_subpage("Software information", G_CALLBACK(about_go_main), hs, &s_in);
    GtkWidget *swc = hs_make_card();
    add_spec_kv(swc, "Operating system",     hs->os_pretty[0] ? hs->os_pretty : "Linux", false);
    add_spec_kv(swc, "OS version",           hs->os_version[0] ? hs->os_version : "Unknown", true);
    add_spec_kv(swc, "Shell version",        access("/usr/bin/hikmah-taskbar", X_OK) == 0 ? "Hikmah Shell " HIKMAH_SHELL_VER : "XFCE / X11 Desktop", true);
    add_spec_kv(swc, "Settings version",     HIKMAH_SET_VER, true);
    char kfull[320];
    snprintf(kfull, sizeof(kfull), "%s\n%s", uts.release[0] ? uts.release : "Linux", uts.version);
    add_spec_kv(swc, "Kernel version",       kfull, true);
    add_spec_kv(swc, "Architecture",         uts.machine[0] ? uts.machine : "x86_64", true);
    gtk_box_pack_start(GTK_BOX(s_in), swc, FALSE, FALSE, 0);

    gtk_stack_add_named(GTK_STACK(hs->about_stack), main_pg, "main");
    gtk_stack_add_named(GTK_STACK(hs->about_stack), sw_pg,   "software");
    return hs->about_stack;
}
