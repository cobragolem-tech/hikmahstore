#include "hikmah-gallery.h"

#define SIDEBAR_W 252

static void ui_apply_css(GalApp *app);
static void ui_set_drawer_open(GalApp *app, bool open);
static void ui_navigate(GalApp *app, NavSection sec);
static void ui_render_browse(GalApp *app);
static void ui_open_viewer(GalApp *app, int filtered_pos);
static void ui_close_viewer(GalApp *app);
static void ui_update_sel_header(GalApp *app);
static void ui_sync_tile_visual(GalApp *app, int fpos);
static void ui_sync_all_tiles_visual(GalApp *app);
static void ui_show_info_popover(GalApp *app, const MediaItem *it, GtkWidget *anchor);
static void ui_stop_slideshow(GalApp *app);

static void on_sigusr1(int sig) { (void)sig; g_hg_reload_sys = 1; }

/* ==================== THEME & FIXED-SIZE NATIVE CSS ==================== */
static void ui_apply_css(GalApp *app) {
    bool dk = app->sys_dark;
    const char *bg      = dk ? "#121316" : "#f5f6f8";
    const char *panel   = dk ? "#1a1c21" : "#ffffff";
    const char *card    = dk ? "#20232a" : "#ffffff";
    const char *card_hv = dk ? "#2a2e38" : "#edf0f5";
    const char *fg      = dk ? "#f3f4f6" : "#15171c";
    const char *sub     = dk ? "#989eab" : "#646975";
    const char *bdr     = dk ? "#303440" : "#d8dce4";
    const char *menu_bg = dk ? "#23262e" : "#ffffff";
    const char *accent  = app->accent_hex[0] ? app->accent_hex : HG_DEFAULT_ACCENT;

    gchar *css = g_strdup_printf(
        "#hg-win { background-color: %s; color: %s; }\n"
        ".hg-sidebar { background-color: %s; border-right: 1px solid %s; padding: 14px 10px; }\n"
        ".hg-ed-panel { background-color: rgba(24,27,34,0.98); border-left: 1px solid rgba(128,128,128,0.22); padding: 12px 12px; }\n"
        ".hg-ed-panel-bottom { background-color: rgba(24,27,34,0.98); border-top: 1px solid rgba(128,128,128,0.24); padding: 10px 12px; }\n"
        ".hg-ed-zoombar { background-color: rgba(18,20,26,0.88); border: 1px solid rgba(255,255,255,0.14); border-radius: 999px; padding: 4px 8px; }\n"
        "#hg-win scale:focus, #hg-win scale *:focus, #hg-win combobox *:focus { outline: none; outline-width: 0; }\n"
        "button.hg-ed-tab { padding: 0 9px; font-size: 11.5px; min-height: 30px; }\n"
        "button.hg-dots-btn { font-size: 19px; font-weight: 800; padding: 0; min-width: 34px; min-height: 34px; }\n"
        "#hg-win button:focus, #hg-win entry:focus, #hg-win combobox button:focus { outline: none; }\n"
        ".hg-scrim { background-color: rgba(0,0,0,0.48); }\n"
        ".hg-title { font-size: 18px; font-weight: 700; color: %s; }\n"
        ".hg-sub { font-size: 12px; color: %s; }\n"
        ".hg-day-hdr { font-size: 14px; font-weight: 700; color: %s; margin: 12px 0 6px 2px; }\n"
        "button.hg-nav-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 10px; padding: 9px 12px; font-size: 13.5px; font-weight: 600; }\n"
        "button.hg-nav-btn:hover { background-color: %s; }\n"
        "button.hg-nav-active { background-color: %s; color: #ffffff; }\n"
        "button.hg-nav-active:hover { background-color: %s; color: #ffffff; }\n"
        "button.hg-icon-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 999px; min-width: 34px; min-height: 34px; padding: 0; margin: 0; }\n"
        "button.hg-icon-btn:hover { background-color: rgba(128,128,128,0.22); }\n"
        ".hg-hdr-bar { min-height: 60px; padding: 0 14px; border-bottom: 1px solid rgba(128,128,128,0.12); }\n"
        "button.hg-pill-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 999px; min-height: 32px; padding: 0 14px; font-size: 12px; font-weight: 600; }\n"
        "button.hg-pill-btn:hover { background-color: %s; color: #ffffff; border-color: %s; }\n"
        "button.hg-pill-btn:disabled { opacity: 0.40; }\n"
        "button.hg-pill-active { background-color: %s; background-image: none; color: #ffffff; border: 1px solid %s; border-radius: 999px; min-height: 32px; padding: 0 14px; font-size: 12px; font-weight: 600; }\n"
        "button.hg-pill-active:hover { opacity: 0.90; }\n"
        "button.hg-pill-active:disabled { opacity: 0.40; }\n"
        "button.hg-danger-btn { background-color: rgba(229,57,53,0.16); background-image: none; color: #ff5c63; border: 1px solid rgba(229,57,53,0.45); border-radius: 999px; min-height: 32px; padding: 0 14px; font-size: 12px; font-weight: 700; }\n"
        "button.hg-danger-btn:hover { background-color: #e53935; color: #ffffff; }\n"
        ".hg-sel-pill { background-color: rgba(33,118,255,0.18); color: #63a4ff; border: 1px solid rgba(33,118,255,0.45); border-radius: 999px; min-height: 32px; padding: 0 12px; font-size: 12px; font-weight: 700; }\n"
        ".hg-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; min-height: 32px; padding: 0 12px; }\n"
        ".hg-fav-on { color: #f5b400; }\n"
        ".hg-info-circle { border: 1.6px solid currentColor; border-radius: 999px; min-width: 18px; min-height: 18px; font-family: serif; font-weight: 800; font-size: 12px; }\n"
        "scrollbar { background-color: transparent; border: none; }\n"
        "scrollbar trough { background-color: transparent; border: none; min-width: 8px; min-height: 8px; }\n"
        "scrollbar slider { background-color: rgba(140,148,165,0.30); border-radius: 999px; min-width: 6px; min-height: 36px; margin: 2px; border: none; }\n"
        "scrollbar slider:hover { background-color: rgba(140,148,165,0.55); }\n"
        "scrollbar slider:active { background-color: rgba(140,148,165,0.75); }\n"
        ".hg-tile { background-color: %s; border: 2px solid %s; border-radius: 0px; padding: 2px; transition: background-color 110ms ease, border-color 110ms ease; }\n"
        ".hg-tile:hover { background-color: %s; border-color: rgba(160,170,190,0.68); }\n"
        ".hg-tile-sel { background-color: #2176ff; border: 2px solid #6bb0ff; }\n"
        ".hg-tile-sel:hover { background-color: #2c82ff; border-color: #8cc4ff; }\n"
        ".hg-sel-wash { background-color: rgba(33,118,255,0.34); border-radius: 0px; }\n"
        ".hg-album-card { background-color: %s; border: 1.5px solid %s; border-radius: 4px; padding: 6px; }\n"
        ".hg-album-card:hover { background-color: %s; border-color: %s; }\n"
        ".hg-badge { background-color: rgba(0,0,0,0.72); color: #ffffff; border-radius: 6px; padding: 2px 6px; font-size: 10.5px; font-weight: 700; }\n"
        ".hg-check-on { background-color: #2176ff; color: #ffffff; border: 1.5px solid #ffffff; border-radius: 999px; min-width: 22px; min-height: 22px; font-size: 12px; font-weight: 800; }\n"
        ".hg-check-off { background-color: rgba(0,0,0,0.48); color: #ffffff; border: 1.5px solid rgba(255,255,255,0.78); border-radius: 999px; min-width: 22px; min-height: 22px; }\n"
        ".hg-viewer-bar { background-color: rgba(16,18,22,0.94); border-bottom: 1px solid %s; padding: 8px 12px; }\n"
        ".hg-filmstrip { background-color: rgba(16,18,22,0.94); border-top: 1px solid %s; padding: 8px 10px; }\n"
        ".hg-film-cur { border: 2px solid #2176ff; border-radius: 7px; }\n"
        "button.hg-nav-arrow { background-color: rgba(0,0,0,0.50); background-image: none; color: #ffffff; border: none; border-radius: 999px; min-width: 44px; min-height: 44px; font-size: 20px; font-weight: 700; }\n"
        "button.hg-nav-arrow:hover { background-color: rgba(0,0,0,0.80); }\n"
        ".hg-vid-dock { background-color: #16181e; border-top: 1px solid %s; padding: 8px 16px 12px 16px; }\n"
        ".hg-fs-topbar { background-color: rgba(18,20,26,0.94); border-bottom: 1px solid rgba(255,255,255,0.10); padding: 6px 12px; min-height: 40px; }\n"
        "button.hg-pop-item { background-color: transparent; background-image: none; border: none; border-radius: 7px; padding: 7px 12px; font-size: 13px; }\n"
        "button.hg-pop-item:hover { background-color: rgba(128,128,128,0.22); }\n"
        "button.hg-zoom-btn { min-width: 30px; min-height: 28px; padding: 0; border-radius: 999px; font-size: 15px; font-weight: 800; }\n"
        "button.hg-vid-play-btn { background-color: %s; background-image: none; color: #ffffff; border: none; border-radius: 999px; min-width: 40px; min-height: 40px; padding: 0; box-shadow: 0 3px 10px rgba(0,0,0,0.35); }\n"
        "button.hg-vid-play-btn:hover { background-color: #2b88ff; }\n"
        "scale.hg-vid-seek { padding: 4px 0; }\n"
        "scale.hg-vid-seek trough { min-height: 5px; border-radius: 999px; background-color: #2e3340; }\n"
        "scale.hg-vid-seek highlight { min-height: 5px; border-radius: 999px; background-color: %s; }\n"
        "scale.hg-vid-seek slider { min-width: 14px; min-height: 14px; margin: -4.5px 0; border-radius: 999px; background-color: #ffffff; border: 1.5px solid %s; box-shadow: 0 1px 4px rgba(0,0,0,0.45); }\n"
        "popover { background-color: %s; color: %s; border: 1px solid %s; border-radius: 12px; padding: 12px; }\n"
        "menu { background-color: %s; color: %s; border: 1px solid %s; border-radius: 8px; padding: 6px 0; min-width: 195px; }\n"
        "menu > menuitem { padding: 7px 18px; color: %s; font-size: 13px; }\n"
        "menu > menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "menu > separator { background-color: %s; min-height: 1px; margin: 4px 0; }\n",
        bg, fg,
        panel, bdr,
        fg, sub, fg,
        fg, card_hv, accent, accent,
        fg,
        card, fg, bdr, accent, accent,
        accent, accent,
        card, fg, bdr,
        card, bdr, card_hv,
        card, bdr, card_hv, accent,
        bdr, bdr,
        bdr, accent, accent, accent,
        menu_bg, fg, bdr,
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

/* ==================== SELECTION HELPERS ==================== */
static int count_selected(const GalApp *app) {
    int c = 0;
    for (int i = 0; i < app->filtered_count; i++) {
        if (app->items[app->filtered[i]].selected) c++;
    }
    return c;
}

static void clear_selection(GalApp *app) {
    for (int i = 0; i < app->item_count; i++) app->items[i].selected = false;
    app->select_mode = false;
    app->last_clicked_fpos = -1;
}

static int collect_selected_paths(GalApp *app, char ***out_paths) {
    int n = count_selected(app);
    if (n <= 0) return 0;
    char **arr = (char **)calloc((size_t)n, sizeof(char *));
    int k = 0;
    for (int i = 0; i < app->filtered_count; i++) {
        MediaItem *it = &app->items[app->filtered[i]];
        if (it->selected) arr[k++] = strdup(it->fullpath);
    }
    *out_paths = arr;
    return k;
}

static int collect_target_paths(GalApp *app, int fpos, char ***out_paths) {
    if (fpos < 0 || fpos >= app->filtered_count) return 0;
    int scnt = count_selected(app);
    if (scnt > 0 && app->items[app->filtered[fpos]].selected) {
        return collect_selected_paths(app, out_paths);
    }
    char **arr = (char **)calloc(1, sizeof(char *));
    arr[0] = strdup(app->items[app->filtered[fpos]].fullpath);
    *out_paths = arr;
    return 1;
}

static void free_path_list(char **arr, int n) {
    if (!arr) return;
    for (int i = 0; i < n; i++) free(arr[i]);
    free(arr);
}

/* ==================== ZERO-REBUILD LIVE TILE VISUAL SYNC ==================== */
static void ui_sync_tile_visual(GalApp *app, int fpos) {
    if (fpos < 0 || fpos >= app->rendered_count || fpos >= app->filtered_count) return;
    MediaItem *it = &app->items[app->filtered[fpos]];
    bool show_chk = (app->select_mode || it->selected);

    if (app->tile_frames[fpos]) {
        GtkStyleContext *sc = gtk_widget_get_style_context(app->tile_frames[fpos]);
        if (it->selected) gtk_style_context_add_class(sc, "hg-tile-sel");
        else              gtk_style_context_remove_class(sc, "hg-tile-sel");
    }
    if (app->tile_washes[fpos]) {
        if (it->selected) gtk_widget_show(app->tile_washes[fpos]);
        else              gtk_widget_hide(app->tile_washes[fpos]);
    }
    if (app->tile_checks[fpos]) {
        GtkStyleContext *csc = gtk_widget_get_style_context(app->tile_checks[fpos]);
        if (show_chk) {
            gtk_label_set_text(GTK_LABEL(app->tile_checks[fpos]), it->selected ? "✓" : "");
            if (it->selected) {
                gtk_style_context_add_class(csc, "hg-check-on");
                gtk_style_context_remove_class(csc, "hg-check-off");
            } else {
                gtk_style_context_add_class(csc, "hg-check-off");
                gtk_style_context_remove_class(csc, "hg-check-on");
            }
            gtk_widget_show(app->tile_checks[fpos]);
        } else {
            gtk_widget_hide(app->tile_checks[fpos]);
        }
    }
}

static void ui_sync_all_tiles_visual(GalApp *app) {
    for (int f = 0; f < app->rendered_count; f++) ui_sync_tile_visual(app, f);
}

/* ==================== ALBUM & VAULT DIALOGS ==================== */
static bool ask_create_album_dialog(GalApp *app, char *out_dir, size_t n) {
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Create New Album", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL, "Create", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 360, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);
    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(en), "Album name (created in ~/Pictures)");
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);
    gtk_box_pack_start(GTK_BOX(vb), gtk_label_new("New album folder inside ~/Pictures:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);
    gtk_widget_grab_focus(en);

    bool ok = false;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *nm = gtk_entry_get_text(GTK_ENTRY(en));
        if (nm && nm[0]) ok = hg_create_album(app, nm, out_dir, n);
    }
    gtk_widget_destroy(dlg);
    return ok;
}

static bool pick_album_dir_dialog(GalApp *app, const char *title, char *out_dir, size_t n) {
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        title, GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "New Album...", 10,
        "Cancel", GTK_RESPONSE_CANCEL,
        "Confirm", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 400, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *combo = gtk_combo_box_text_new();
    char dirs[HG_MAX_ALBUMS + 4][768];
    int dcnt = 0;

    snprintf(dirs[dcnt], sizeof(dirs[dcnt]), "%s", app->pic_dir);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Pictures (~/Pictures)");
    dcnt++;

    for (int i = 0; i < app->album_count && dcnt < HG_MAX_ALBUMS + 2; i++) {
        if (strcmp(app->albums[i].dirpath, app->pic_dir) == 0) continue;
        snprintf(dirs[dcnt], sizeof(dirs[dcnt]), "%s", app->albums[i].dirpath);
        char lbl[320];
        snprintf(lbl, sizeof(lbl), "%s  (%d)", app->albums[i].name, app->albums[i].count);
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), lbl);
        dcnt++;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);

    gtk_box_pack_start(GTK_BOX(vb), gtk_label_new("Choose destination album:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    bool ok = false;
    if (resp == 10) {
        gtk_widget_destroy(dlg);
        return ask_create_album_dialog(app, out_dir, n);
    } else if (resp == GTK_RESPONSE_ACCEPT) {
        int sel = gtk_combo_box_get_active(GTK_COMBO_BOX(combo));
        if (sel >= 0 && sel < dcnt) {
            snprintf(out_dir, n, "%s", dirs[sel]);
            ok = true;
        }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

static bool unlock_or_set_vault_pin(GalApp *app, bool force_change) {
    bool creating = (!app->vault_pin[0] || force_change);
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        creating ? "Set Private Vault PIN" : "Unlock Private Vault",
        GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL,
        creating ? "Save PIN" : "Unlock", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 340, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(en), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(en), "Enter 4+ digit PIN");
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);

    gtk_box_pack_start(GTK_BOX(vb),
        gtk_label_new(creating ? "Create a PIN to protect hidden photos:" : "Enter PIN to access Private Vault:"),
        FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);
    gtk_widget_grab_focus(en);

    bool ok = false;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *pin = gtk_entry_get_text(GTK_ENTRY(en));
        if (creating) {
            if (pin && strlen(pin) >= 4) {
                snprintf(app->vault_pin, sizeof(app->vault_pin), "%.31s", pin);
                hg_save_prefs(app);
                app->private_unlocked = true;
                ok = true;
            } else {
                GtkWidget *er = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
                    GTK_MESSAGE_WARNING, GTK_BUTTONS_OK, "PIN must be at least 4 characters.");
                gtk_dialog_run(GTK_DIALOG(er));
                gtk_widget_destroy(er);
            }
        } else {
            if (pin && strcmp(pin, app->vault_pin) == 0) {
                app->private_unlocked = true;
                ok = true;
            } else {
                GtkWidget *er = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
                    GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "Incorrect PIN!");
                gtk_dialog_run(GTK_DIALOG(er));
                gtk_widget_destroy(er);
            }
        }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

static void on_lock_vault_btn(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    app->private_unlocked = false;
    ui_navigate(app, NAV_PICTURES);
}

/* ==================== DUPLICATES & SETTINGS ==================== */
static void ui_run_duplicates_tool(GalApp *app) {
    hg_scan_all(app);
    DupEntry *dups = (DupEntry *)calloc(HG_MAX_ITEMS, sizeof(DupEntry));
    int cnt = hg_find_duplicates(app, dups, HG_MAX_ITEMS);

    if (cnt == 0) {
        free(dups);
        GtkWidget *inf = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
            GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "No duplicate photos or videos found!");
        gtk_dialog_run(GTK_DIALOG(inf));
        gtk_widget_destroy(inf);
        return;
    }

    off_t total_bytes = 0;
    for (int i = 0; i < cnt; i++) total_bytes += app->items[dups[i].item_idx].size;
    char szs[32];
    hg_fmt_size(total_bytes, szs, sizeof(szs));

    GtkWidget *cf = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO,
        "Found %d duplicate file%s (%s reclaimable).\n\nMove all extra duplicate copies to Recycle Bin? (Originals stay safe)",
        cnt, cnt == 1 ? "" : "s", szs);
    gint r = gtk_dialog_run(GTK_DIALOG(cf));
    gtk_widget_destroy(cf);

    if (r == GTK_RESPONSE_YES) {
        for (int i = 0; i < cnt; i++) hg_move_to_trash(app, app->items[dups[i].item_idx].fullpath);
        ui_navigate(app, app->nav);
    }
    free(dups);
}

static void on_change_pin_btn(GtkButton *b, gpointer data) { (void)b; unlock_or_set_vault_pin((GalApp *)data, true); }
static void on_dups_btn(GtkButton *b, gpointer data)       { (void)b; ui_run_duplicates_tool((GalApp *)data); }

static void on_open_vault_from_settings(GtkButton *b, gpointer data) {
    GtkWidget *dlg = GTK_WIDGET(g_object_get_data(G_OBJECT(b), "settings-dlg"));
    if (dlg) gtk_dialog_response(GTK_DIALOG(dlg), 99);
    (void)data;
}

static void on_lock_vault_from_settings(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    app->private_unlocked = false;
    GtkWidget *dlg = GTK_WIDGET(g_object_get_data(G_OBJECT(b), "settings-dlg"));
    if (dlg) gtk_dialog_response(GTK_DIALOG(dlg), 98);
}

static void on_settings_clicked(GtkWidget *w, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Gallery Settings", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Close", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 420, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *btn_open_v = gtk_button_new_with_label("Open Private Vault (Hidden Photos)");
    g_object_set_data(G_OBJECT(btn_open_v), "settings-dlg", dlg);
    g_signal_connect(btn_open_v, "clicked", G_CALLBACK(on_open_vault_from_settings), app);

    GtkWidget *btn_pin = gtk_button_new_with_label(app->vault_pin[0] ? "Change Private Vault PIN" : "Set Private Vault PIN");
    g_signal_connect(btn_pin, "clicked", G_CALLBACK(on_change_pin_btn), app);

    GtkWidget *btn_dup = gtk_button_new_with_label("Scan & Delete Duplicate Media");
    g_signal_connect(btn_dup, "clicked", G_CALLBACK(on_dups_btn), app);

    char pinfo[512];
    snprintf(pinfo, sizeof(pinfo),
        "Permissions: Media Folder Access Granted\n"
        "Primary Folders: ~/Pictures, ~/Pictures/Screenshots, ~/Videos\n"
        "Private Vault: Hidden inside Settings (PIN-protected, Gallery-only)");
    GtkWidget *l_perm = gtk_label_new(pinfo);
    gtk_label_set_xalign(GTK_LABEL(l_perm), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(l_perm), TRUE);

    GtkWidget *l_priv = gtk_label_new(
        "Privacy Policy: 100% offline on Hikmah OS. No photos, videos or metadata ever leave your device.");
    gtk_label_set_xalign(GTK_LABEL(l_priv), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(l_priv), TRUE);

    GtkWidget *l_ab = gtk_label_new(
        "About Gallery v" HG_VER " — Hikmah OS 2.0 (Zahida)\n"
        "Cobra Golem Tech  |  Contact: linux@cobragolem.in");
    gtk_label_set_xalign(GTK_LABEL(l_ab), 0.0f);

    gtk_box_pack_start(GTK_BOX(vb), btn_open_v, FALSE, FALSE, 0);
    if (app->private_unlocked) {
        GtkWidget *btn_lk = gtk_button_new_with_label("Lock Private Vault Now");
        g_object_set_data(G_OBJECT(btn_lk), "settings-dlg", dlg);
        g_signal_connect(btn_lk, "clicked", G_CALLBACK(on_lock_vault_from_settings), app);
        gtk_box_pack_start(GTK_BOX(vb), btn_lk, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(vb), btn_pin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), btn_dup, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vb), l_perm, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), l_priv, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vb), l_ab, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (resp == 99) ui_navigate(app, NAV_PRIVATE);
    else if (resp == 98 && app->nav == NAV_PRIVATE) ui_navigate(app, NAV_PICTURES);
}

static bool ask_first_time_permission(GalApp *app) {
    if (app->perm_granted) return true;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
        "Allow Gallery to access photos and videos on this PC?");
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg),
        "Gallery needs permission to scan ~/Pictures, ~/Pictures/Screenshots, ~/Videos and your home media folders to organize albums.");
    gtk_dialog_add_buttons(GTK_DIALOG(dlg), "Deny", GTK_RESPONSE_REJECT, "Allow", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);

    gint r = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (r == GTK_RESPONSE_ACCEPT) {
        app->perm_granted = true;
        hg_save_prefs(app);
        return true;
    }
    return false;
}

/* ==================== BULK SELECTION ACTION HANDLERS ==================== */
static void bulk_copy_cut(GalApp *app, bool is_cut) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    if (n > 0) { hg_clipboard_set_files(app, paths, n, is_cut); free_path_list(paths, n); }
}

static void bulk_copy_to_album(GalApp *app) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    if (n <= 0) return;
    char dst[768];
    if (pick_album_dir_dialog(app, "Copy Selected to Album", dst, sizeof(dst))) {
        for (int i = 0; i < n; i++) hg_copy_to_album(app, paths[i], dst);
        ui_navigate(app, app->nav);
    }
    free_path_list(paths, n);
}

static void bulk_move_to_album(GalApp *app) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    if (n <= 0) return;
    char dst[768];
    if (pick_album_dir_dialog(app, "Move Selected to Album", dst, sizeof(dst))) {
        for (int i = 0; i < n; i++) hg_move_to_album(app, paths[i], dst);
        ui_navigate(app, app->nav);
    }
    free_path_list(paths, n);
}

static void bulk_fav_toggle(GalApp *app) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    for (int i = 0; i < n; i++) hg_fav_toggle(app, paths[i]);
    free_path_list(paths, n);
    ui_render_browse(app);
    ui_update_sel_header(app);
}

static void bulk_vault(GalApp *app) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    if (n <= 0) return;
    if (app->nav == NAV_PRIVATE) {
        for (int i = 0; i < n; i++) hg_restore_from_vault(app, paths[i]);
    } else {
        if (!app->vault_pin[0] && !unlock_or_set_vault_pin(app, true)) { free_path_list(paths, n); return; }
        for (int i = 0; i < n; i++) hg_move_to_vault(app, paths[i]);
    }
    free_path_list(paths, n);
    ui_navigate(app, app->nav);
}

static void bulk_restore_trash(GalApp *app) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    for (int i = 0; i < n; i++) hg_restore_from_trash(app, paths[i]);
    free_path_list(paths, n);
    ui_navigate(app, NAV_TRASH);
}

static void bulk_delete(GalApp *app) {
    char **paths = NULL;
    int n = collect_selected_paths(app, &paths);
    if (n <= 0) return;
    for (int i = 0; i < n; i++) {
        if (app->nav == NAV_TRASH) {
            char mp[1080];
            snprintf(mp, sizeof(mp), "%s.meta", paths[i]);
            unlink(mp);
            unlink(paths[i]);
        } else {
            hg_move_to_trash(app, paths[i]);
        }
    }
    free_path_list(paths, n);
    ui_navigate(app, app->nav);
}

static void on_bulk_cp_alb_mi(GtkMenuItem *m, gpointer d) { (void)m; bulk_copy_to_album((GalApp *)d); }
static void on_bulk_mv_alb_mi(GtkMenuItem *m, gpointer d) { (void)m; bulk_move_to_album((GalApp *)d); }
static void on_bulk_fav_mi(GtkMenuItem *m, gpointer d)    { (void)m; bulk_fav_toggle((GalApp *)d); }
static void on_bulk_vault_mi(GtkMenuItem *m, gpointer d)  { (void)m; bulk_vault((GalApp *)d); }
static void on_bulk_rest_mi(GtkMenuItem *m, gpointer d)   { (void)m; bulk_restore_trash((GalApp *)d); }
static void on_bulk_del_mi(GtkMenuItem *m, gpointer d)    { (void)m; bulk_delete((GalApp *)d); }

static void on_bulk_sel_all_mi(GtkMenuItem *m, gpointer d)   { (void)m; GalApp *a = (GalApp *)d; a->select_mode = true; for (int i = 0; i < a->filtered_count; i++) a->items[a->filtered[i]].selected = true; ui_sync_all_tiles_visual(a); ui_update_sel_header(a); }
static void on_bulk_desel_mi(GtkMenuItem *m, gpointer d)     { (void)m; GalApp *a = (GalApp *)d; for (int i = 0; i < a->item_count; i++) a->items[i].selected = false; a->last_clicked_fpos = -1; ui_sync_all_tiles_visual(a); ui_update_sel_header(a); }
static void on_bulk_copy_mi(GtkMenuItem *m, gpointer d)      { (void)m; bulk_copy_cut((GalApp *)d, false); }
static void on_bulk_cut_mi(GtkMenuItem *m, gpointer d)       { (void)m; bulk_copy_cut((GalApp *)d, true);  }

static void on_sel_compact_more_btn(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    int scnt = count_selected(app);
    char lbl[96];
    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);

    GtkWidget *msa = gtk_menu_item_new_with_label("Select All");
    g_signal_connect(msa, "activate", G_CALLBACK(on_bulk_sel_all_mi), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), msa);

    GtkWidget *mds = gtk_menu_item_new_with_label("Deselect All");
    gtk_widget_set_sensitive(mds, scnt > 0);
    g_signal_connect(mds, "activate", G_CALLBACK(on_bulk_desel_mi), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m), mds);

    if (scnt > 0) {
        gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());
        if (app->nav == NAV_TRASH) {
            snprintf(lbl, sizeof(lbl), "Restore Selected (%d)", scnt);
            GtkWidget *mr = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mr, "activate", G_CALLBACK(on_bulk_rest_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mr);

            snprintf(lbl, sizeof(lbl), "Delete Permanently (%d)", scnt);
            GtkWidget *md = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(md, "activate", G_CALLBACK(on_bulk_del_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), md);
        } else {
            snprintf(lbl, sizeof(lbl), "Copy (%d)", scnt);
            GtkWidget *mcp = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mcp, "activate", G_CALLBACK(on_bulk_copy_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mcp);

            snprintf(lbl, sizeof(lbl), "Cut (%d)", scnt);
            GtkWidget *mct = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mct, "activate", G_CALLBACK(on_bulk_cut_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mct);

            snprintf(lbl, sizeof(lbl), "Move to Album... (%d)", scnt);
            GtkWidget *mm = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mm, "activate", G_CALLBACK(on_bulk_mv_alb_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mm);

            snprintf(lbl, sizeof(lbl), "Copy to Album... (%d)", scnt);
            GtkWidget *mc = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mc, "activate", G_CALLBACK(on_bulk_cp_alb_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mc);

            gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());

            snprintf(lbl, sizeof(lbl), "Toggle Favorites (%d)", scnt);
            GtkWidget *mf = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mf, "activate", G_CALLBACK(on_bulk_fav_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mf);

            snprintf(lbl, sizeof(lbl), "%s (%d)",
                     app->nav == NAV_PRIVATE ? "Unhide from Vault" : "Move to Private Vault", scnt);
            GtkWidget *mv = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(mv, "activate", G_CALLBACK(on_bulk_vault_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), mv);

            gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());

            snprintf(lbl, sizeof(lbl), "Move to Recycle Bin (%d)", scnt);
            GtkWidget *md = gtk_menu_item_new_with_label(lbl);
            g_signal_connect(md, "activate", G_CALLBACK(on_bulk_del_mi), app);
            gtk_menu_shell_append(GTK_MENU_SHELL(m), md);
        }
    }
    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), GTK_WIDGET(b), GDK_GRAVITY_SOUTH_EAST, GDK_GRAVITY_NORTH_EAST, NULL);
}

static void on_sel_actions_dropdown(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    int scnt = count_selected(app);
    if (scnt <= 0) return;

    char lbl[96];
    GtkWidget *m = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m), FALSE);

    if (app->nav == NAV_TRASH) {
        snprintf(lbl, sizeof(lbl), "Restore Selected (%d)", scnt);
        GtkWidget *mr = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(mr, "activate", G_CALLBACK(on_bulk_rest_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mr);

        snprintf(lbl, sizeof(lbl), "Delete Permanently (%d)", scnt);
        GtkWidget *md = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(md, "activate", G_CALLBACK(on_bulk_del_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), md);
    } else {
        snprintf(lbl, sizeof(lbl), "Move to Album... (%d)", scnt);
        GtkWidget *mm = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(mm, "activate", G_CALLBACK(on_bulk_mv_alb_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mm);

        snprintf(lbl, sizeof(lbl), "Copy to Album... (%d)", scnt);
        GtkWidget *mc = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(mc, "activate", G_CALLBACK(on_bulk_cp_alb_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mc);

        gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());

        snprintf(lbl, sizeof(lbl), "Toggle Favorites (%d)", scnt);
        GtkWidget *mf = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(mf, "activate", G_CALLBACK(on_bulk_fav_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mf);

        snprintf(lbl, sizeof(lbl), "%s (%d)",
                 app->nav == NAV_PRIVATE ? "Unhide from Vault" : "Move to Private Vault", scnt);
        GtkWidget *mv = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(mv, "activate", G_CALLBACK(on_bulk_vault_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mv);

        gtk_menu_shell_append(GTK_MENU_SHELL(m), gtk_separator_menu_item_new());

        snprintf(lbl, sizeof(lbl), "Move to Recycle Bin (%d)", scnt);
        GtkWidget *md = gtk_menu_item_new_with_label(lbl);
        g_signal_connect(md, "activate", G_CALLBACK(on_bulk_del_mi), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(m), md);
    }

    gtk_widget_show_all(m);
    gtk_menu_popup_at_widget(GTK_MENU(m), GTK_WIDGET(b), GDK_GRAVITY_SOUTH_EAST, GDK_GRAVITY_NORTH_EAST, NULL);
}

/* ==================== CONTEXT MENU (RIGHT CLICK ON TILE) ==================== */
static void on_ctx_edit_photo(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    if (fpos < 0 || fpos >= app->filtered_count) return;
    if (app->items[app->filtered[fpos]].kind == MEDIA_IMAGE) {
        app->view_filtered_pos = fpos;
        hg_editor_open(app, app->items[app->filtered[fpos]].fullpath);
    }
}
static void on_ctx_ocr_photo(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    if (fpos < 0 || fpos >= app->filtered_count) return;
    if (app->items[app->filtered[fpos]].kind == MEDIA_IMAGE) {
        hg_ocr_show_dialog(app, app->items[app->filtered[fpos]].fullpath);
    }
}
static void on_ctx_open(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    ui_open_viewer(app, fpos);
}
static void on_ctx_copy_clip(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    if (n > 0) { hg_clipboard_set_files(app, paths, n, false); free_path_list(paths, n); }
}
static void on_ctx_cut_clip(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    if (n > 0) { hg_clipboard_set_files(app, paths, n, true); free_path_list(paths, n); }
}
static void on_ctx_move_album(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    if (n <= 0) return;
    char dst[768];
    if (pick_album_dir_dialog(app, "Move to Album", dst, sizeof(dst))) {
        for (int i = 0; i < n; i++) hg_move_to_album(app, paths[i], dst);
        ui_navigate(app, app->nav);
    }
    free_path_list(paths, n);
}
static void on_ctx_copy_album(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    if (n <= 0) return;
    char dst[768];
    if (pick_album_dir_dialog(app, "Copy to Album", dst, sizeof(dst))) {
        for (int i = 0; i < n; i++) hg_copy_to_album(app, paths[i], dst);
        ui_navigate(app, app->nav);
    }
    free_path_list(paths, n);
}
static void on_ctx_fav(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    for (int i = 0; i < n; i++) hg_fav_toggle(app, paths[i]);
    free_path_list(paths, n);
    ui_render_browse(app);
}
static void on_ctx_vault(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    if (n <= 0) return;
    if (app->nav == NAV_PRIVATE) {
        for (int i = 0; i < n; i++) hg_restore_from_vault(app, paths[i]);
    } else {
        if (!app->vault_pin[0] && !unlock_or_set_vault_pin(app, true)) { free_path_list(paths, n); return; }
        for (int i = 0; i < n; i++) hg_move_to_vault(app, paths[i]);
    }
    free_path_list(paths, n);
    ui_navigate(app, app->nav);
}
static void on_ctx_open_dir(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    if (fpos < 0 || fpos >= app->filtered_count) return;
    hg_open_in_folder(app, app->items[app->filtered[fpos]].fullpath);
}
static void on_ctx_info(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    if (fpos < 0 || fpos >= app->filtered_count) return;
    GtkWidget *anchor = (fpos >= 0 && fpos < app->rendered_count && app->tile_evbs[fpos]) ? app->tile_evbs[fpos] : app->lbl_header;
    ui_show_info_popover(app, &app->items[app->filtered[fpos]], anchor);
}
static void on_ctx_restore_trash(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    for (int i = 0; i < n; i++) hg_restore_from_trash(app, paths[i]);
    free_path_list(paths, n);
    ui_navigate(app, NAV_TRASH);
}
static void on_ctx_delete(GtkMenuItem *mi, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "fpos"));
    char **paths = NULL;
    int n = collect_target_paths(app, fpos, &paths);
    if (n <= 0) return;
    for (int i = 0; i < n; i++) {
        if (app->nav == NAV_TRASH) {
            char mp[1080];
            snprintf(mp, sizeof(mp), "%s.meta", paths[i]);
            unlink(mp);
            unlink(paths[i]);
        } else {
            hg_move_to_trash(app, paths[i]);
        }
    }
    free_path_list(paths, n);
    ui_navigate(app, app->nav);
}

static GtkWidget *add_mi(GtkWidget *menu, const char *lbl, int fpos, GCallback cb, GalApp *app) {
    GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
    g_object_set_data(G_OBJECT(mi), "fpos", GINT_TO_POINTER(fpos));
    g_signal_connect(mi, "activate", cb, app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static void show_tile_context_menu(GalApp *app, int fpos, GdkEventButton *ev) {
    MediaItem *it = &app->items[app->filtered[fpos]];
    int scnt = count_selected(app);
    bool bulk = (scnt > 1 && it->selected);
    char tag[32] = "";
    if (bulk) snprintf(tag, sizeof(tag), " (%d)", scnt);

    char lbl[96];
    GtkWidget *menu = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(menu), FALSE);

    if (app->nav == NAV_TRASH) {
        snprintf(lbl, sizeof(lbl), "Restore%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_restore_trash), app);
        snprintf(lbl, sizeof(lbl), "Delete Permanently%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_delete), app);
    } else {
        if (!bulk) {
            add_mi(menu, it->kind == MEDIA_VIDEO ? "Play Video" : "Open", fpos, G_CALLBACK(on_ctx_open), app);
            if (it->kind == MEDIA_IMAGE) {
                add_mi(menu, "Edit Photo...", fpos, G_CALLBACK(on_ctx_edit_photo), app);
                add_mi(menu, "Extract Text (OCR)...", fpos, G_CALLBACK(on_ctx_ocr_photo), app);
            }
            gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        }
        snprintf(lbl, sizeof(lbl), "Copy%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_copy_clip), app);
        snprintf(lbl, sizeof(lbl), "Cut%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_cut_clip), app);
        snprintf(lbl, sizeof(lbl), "Copy to Album...%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_copy_album), app);
        snprintf(lbl, sizeof(lbl), "Move to Album...%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_move_album), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        snprintf(lbl, sizeof(lbl), "%s%s", it->is_fav ? "Remove Favorite" : "Add to Favorites", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_fav), app);
        snprintf(lbl, sizeof(lbl), "%s%s", app->nav == NAV_PRIVATE ? "Unhide from Vault" : "Move to Private Vault", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_vault), app);
        if (!bulk && app->nav != NAV_PRIVATE) add_mi(menu, "Open in Folder", fpos, G_CALLBACK(on_ctx_open_dir), app);
        if (!bulk) add_mi(menu, "Details (Info)", fpos, G_CALLBACK(on_ctx_info), app);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        snprintf(lbl, sizeof(lbl), "Move to Recycle Bin%s", tag);
        add_mi(menu, lbl, fpos, G_CALLBACK(on_ctx_delete), app);
    }
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)ev);
}

/* ==================== TOP HEADER SWAP (SEARCHBAR <-> SELECTION ACTIONS) ==================== */
static void ui_update_sel_header(GalApp *app) {
    int n = count_selected(app);
    bool active = (app->select_mode || n > 0);

    if (active) {
        char buf[48];
        snprintf(buf, sizeof(buf), app->is_compact_hdr ? "%d sel" : "%d selected", n);
        gtk_label_set_text(GTK_LABEL(app->lbl_sel_pill), buf);
        gtk_widget_set_sensitive(app->btn_sel_deselect, n > 0);
        gtk_widget_set_sensitive(app->btn_sel_copy,     n > 0);
        gtk_widget_set_sensitive(app->btn_sel_cut,      n > 0);
        gtk_widget_set_sensitive(app->btn_sel_actions,  n > 0);
        gtk_button_set_label(GTK_BUTTON(app->btn_sel_done), n > 0 ? "Discard" : "Cancel");

        if (app->is_compact_hdr) {
            gtk_widget_hide(app->btn_sel_all);
            gtk_widget_hide(app->btn_sel_deselect);
            gtk_widget_hide(app->btn_sel_copy);
            gtk_widget_hide(app->btn_sel_cut);
            gtk_widget_hide(app->btn_sel_actions);
            gtk_widget_show(app->btn_sel_compact_more);
        } else {
            gtk_widget_show(app->btn_sel_all);
            gtk_widget_show(app->btn_sel_deselect);
            gtk_widget_show(app->btn_sel_copy);
            gtk_widget_show(app->btn_sel_cut);
            gtk_widget_show(app->btn_sel_actions);
            gtk_widget_hide(app->btn_sel_compact_more);
        }
        gtk_widget_hide(app->hdr_normal_box);
        gtk_widget_show(app->hdr_sel_box);
    } else {
        gtk_widget_hide(app->hdr_sel_box);
        gtk_widget_hide(app->btn_sel_compact_more);
        gtk_widget_show(app->hdr_normal_box);
        if (app->is_narrow_normal) gtk_widget_hide(app->search_entry);
        else                       gtk_widget_show(app->search_entry);
        if (app->nav == NAV_PRIVATE) gtk_widget_show(app->btn_lock_vault);
        else                         gtk_widget_hide(app->btn_lock_vault);
    }
}

/* ==================== TILE CLICK & 60FPS LIVE RUBBERBAND DRAG ==================== */
static gboolean on_tile_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    GalApp *app = (GalApp *)data;
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "fpos"));
    if (fpos < 0 || fpos >= app->filtered_count) return FALSE;

    if (ev->button == 3) {
        show_tile_context_menu(app, fpos, ev);
        return TRUE;
    }
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
    if (ev->button == 1 && ev->type == GDK_BUTTON_PRESS) {
        bool shift = ((ev->state & GDK_SHIFT_MASK) != 0);
        bool ctrl  = ((ev->state & GDK_CONTROL_MASK) != 0);
        int scnt   = count_selected(app);

        if (shift) {
            app->select_mode = true;
            int anchor = (app->last_clicked_fpos >= 0 && app->last_clicked_fpos < app->filtered_count)
                         ? app->last_clicked_fpos : fpos;
            int lo = (anchor < fpos) ? anchor : fpos;
            int hi = (anchor > fpos) ? anchor : fpos;
            for (int k = lo; k <= hi; k++) app->items[app->filtered[k]].selected = true;
            app->last_clicked_fpos = fpos;
            ui_sync_all_tiles_visual(app);
            ui_update_sel_header(app);
            return TRUE;
        }

        if (ctrl || app->select_mode || scnt > 0) {
            app->select_mode = true;
            MediaItem *it = &app->items[app->filtered[fpos]];
            it->selected = !it->selected;
            app->last_clicked_fpos = fpos;
            ui_sync_all_tiles_visual(app);
            ui_update_sel_header(app);
            return TRUE;
        }

        app->last_clicked_fpos = fpos;
        ui_open_viewer(app, fpos);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_rubber_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    if (!app->drag_selecting || !app->drag_active_rect) return FALSE;
    double x = fmin(app->drag_x0, app->drag_x1);
    double y = fmin(app->drag_y0, app->drag_y1);
    double rw = fabs(app->drag_x1 - app->drag_x0);
    double rh = fabs(app->drag_y1 - app->drag_y0);

    cairo_set_source_rgba(cr, 0.13, 0.46, 1.0, 0.20);
    cairo_rectangle(cr, x, y, rw, rh);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.25, 0.62, 1.0, 0.92);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
    return FALSE;
}

static void update_live_rubber_selection(GalApp *app) {
    double rx = fmin(app->drag_x0, app->drag_x1);
    double ry = fmin(app->drag_y0, app->drag_y1);
    double rw = fabs(app->drag_x1 - app->drag_x0);
    double rh = fabs(app->drag_y1 - app->drag_y0);
    if (rw < 8.0 && rh < 8.0) return;

    app->drag_active_rect = true;
    GdkRectangle sr = { (int)rx, (int)ry, (int)rw, (int)rh };
    bool any_changed = false;

    for (int f = 0; f < app->rendered_count && f < app->filtered_count; f++) {
        GtkWidget *tile = app->tile_evbs[f];
        if (!tile) continue;
        int cx = 0, cy = 0;
        if (!gtk_widget_translate_coordinates(tile, app->browse_event, 0, 0, &cx, &cy)) continue;
        GdkRectangle tr = { cx, cy, gtk_widget_get_allocated_width(tile), gtk_widget_get_allocated_height(tile) };
        bool hit = gdk_rectangle_intersect(&sr, &tr, NULL);
        bool want = app->drag_pre_sel[f] || hit;
        MediaItem *it = &app->items[app->filtered[f]];
        if (it->selected != want) {
            it->selected = want;
            if (want) {
                app->select_mode = true;
                app->last_clicked_fpos = f;
            }
            ui_sync_tile_visual(app, f);
            any_changed = true;
        }
    }
    if (any_changed) {
        ui_sync_all_tiles_visual(app);
        ui_update_sel_header(app);
    }
}

static gboolean on_browse_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
    if (ev->button == 1 && app->nav != NAV_ALBUMS) {
        app->drag_selecting = true;
        app->drag_active_rect = false;
        app->drag_x0 = app->drag_x1 = ev->x;
        app->drag_y0 = app->drag_y1 = ev->y;
        for (int f = 0; f < app->rendered_count && f < app->filtered_count; f++) {
            app->drag_pre_sel[f] = app->items[app->filtered[f]].selected;
        }
    }
    return FALSE;
}

static gboolean on_browse_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    if (!app->drag_selecting) return FALSE;
    app->drag_x1 = ev->x;
    app->drag_y1 = ev->y;
    update_live_rubber_selection(app);
    gtk_widget_queue_draw(app->browse_event);
    return FALSE;
}

static gboolean on_browse_release(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w; (void)ev;
    GalApp *app = (GalApp *)data;
    if (!app->drag_selecting) return FALSE;
    if (app->drag_active_rect) update_live_rubber_selection(app);
    app->drag_selecting = false;
    app->drag_active_rect = false;
    gtk_widget_queue_draw(app->browse_event);
    return FALSE;
}

/* ==================== BROWSE GRID RENDERERS (FIXED-SIZE CARDS, ZERO JUMP) ==================== */
static void on_album_card_clicked(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    int ai = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "album-idx"));
    if (ai < 0 || ai >= app->album_count) return;
    snprintf(app->active_album_dir,  sizeof(app->active_album_dir),  "%s", app->albums[ai].dirpath);
    snprintf(app->active_album_name, sizeof(app->active_album_name), "%s", app->albums[ai].name);
    ui_navigate(app, NAV_ALBUM_IN);
}

static GtkWidget *make_media_tile(GalApp *app, int fpos) {
    MediaItem *it = &app->items[app->filtered[fpos]];

    GtkWidget *evb = gtk_event_box_new();
    gtk_event_box_set_above_child(GTK_EVENT_BOX(evb), TRUE);
    gtk_widget_set_halign(evb, GTK_ALIGN_START);
    gtk_widget_set_valign(evb, GTK_ALIGN_START);
    gtk_widget_add_events(evb, GDK_BUTTON_PRESS_MASK);
    g_object_set_data(G_OBJECT(evb), "is-tile", GINT_TO_POINTER(1));
    g_object_set_data(G_OBJECT(evb), "fpos", GINT_TO_POINTER(fpos));
    g_signal_connect(evb, "button-press-event", G_CALLBACK(on_tile_press), app);

    GtkWidget *frame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
    gtk_widget_set_size_request(frame, tsz + 8, tsz + 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(frame), "hg-tile");
    if (it->selected) gtk_style_context_add_class(gtk_widget_get_style_context(frame), "hg-tile-sel");

    GtkWidget *ov = gtk_overlay_new();
    gtk_widget_set_size_request(ov, tsz, tsz);

    GdkPixbuf *pb = hg_get_thumb(app, it, tsz);
    GtkWidget *img;
    if (pb) {
        img = gtk_image_new_from_pixbuf(pb);
        g_object_unref(pb);
    } else {
        img = gtk_image_new_from_icon_name(it->kind == MEDIA_VIDEO ? "video-x-generic" : "image-x-generic", GTK_ICON_SIZE_DIALOG);
    }
    gtk_widget_set_size_request(img, tsz, tsz);
    gtk_container_add(GTK_CONTAINER(ov), img);

    GtkWidget *wash = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_halign(wash, GTK_ALIGN_FILL);
    gtk_widget_set_valign(wash, GTK_ALIGN_FILL);
    gtk_widget_set_no_show_all(wash, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(wash), "hg-sel-wash");
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), wash);

    if (it->kind == MEDIA_VIDEO) {
        GtkWidget *vb = gtk_label_new("▶ VIDEO");
        gtk_widget_set_halign(vb, GTK_ALIGN_END);
        gtk_widget_set_valign(vb, GTK_ALIGN_END);
        gtk_widget_set_margin_end(vb, 6);
        gtk_widget_set_margin_bottom(vb, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(vb), "hg-badge");
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), vb);
    }

    if (it->is_fav) {
        GtkWidget *fv = gtk_label_new("★");
        gtk_widget_set_halign(fv, GTK_ALIGN_END);
        gtk_widget_set_valign(fv, GTK_ALIGN_START);
        gtk_widget_set_margin_end(fv, 6);
        gtk_widget_set_margin_top(fv, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(fv), "hg-badge");
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), fv);
    }

    GtkWidget *ck = gtk_label_new("");
    gtk_widget_set_size_request(ck, 22, 22);
    gtk_widget_set_halign(ck, GTK_ALIGN_START);
    gtk_widget_set_valign(ck, GTK_ALIGN_START);
    gtk_widget_set_margin_start(ck, 6);
    gtk_widget_set_margin_top(ck, 6);
    gtk_widget_set_no_show_all(ck, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(ck), "hg-check-off");
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), ck);

    gtk_box_pack_start(GTK_BOX(frame), ov, TRUE, TRUE, 0);
    gtk_widget_set_tooltip_text(evb, it->filename);
    gtk_container_add(GTK_CONTAINER(evb), frame);

    if (fpos >= 0 && fpos < HG_MAX_RENDER) {
        app->tile_evbs[fpos]   = evb;
        app->tile_frames[fpos] = frame;
        app->tile_washes[fpos] = wash;
        app->tile_checks[fpos] = ck;
    }
    return evb;
}

static int calc_grid_cols(GalApp *app, int card_w, int gap) {
    int aw = app->browse_scroll ? gtk_widget_get_allocated_width(app->browse_scroll) : 0;
    if (aw < 260 && app->win) {
        int ww = gtk_widget_get_allocated_width(app->win);
        aw = app->is_wide ? (ww - SIDEBAR_W) : ww;
    }
    if (aw < 260) aw = 780;
    int usable = aw - 36;
    int cols = (usable + gap) / (card_w + gap);
    if (cols < 1) cols = 1;
    return cols;
}

static void ui_grid_zoom_delta(GalApp *app, int step) {
    int cur = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
    int nv  = (step == 0) ? 156 : (cur + step * 20);
    if (nv < 96)  nv = 96;
    if (nv > 280) nv = 280;
    if (nv == cur && step != 0) return;
    app->grid_thumb_sz = nv;
    if (app->lbl_zoom_pct) {
        char zb[24];
        snprintf(zb, sizeof(zb), "%d%%", (nv * 100 + 78) / 156);
        gtk_label_set_text(GTK_LABEL(app->lbl_zoom_pct), zb);
    }
    if (!app->in_viewer) ui_render_browse(app);
}

static void ui_render_browse(GalApp *app) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->content_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    app->rendered_count = 0;
    memset(app->tile_evbs,   0, sizeof(app->tile_evbs));
    memset(app->tile_frames, 0, sizeof(app->tile_frames));
    memset(app->tile_washes, 0, sizeof(app->tile_washes));
    memset(app->tile_checks, 0, sizeof(app->tile_checks));

    int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;

    if (app->nav == NAV_ALBUMS) {
        char sc[64];
        snprintf(sc, sizeof(sc), "%d album%s", app->album_count, app->album_count == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(app->lbl_subcount), sc);

        int cols = calc_grid_cols(app, tsz + 20, 10);
        app->last_grid_cols = cols;

        GtkWidget *grid = gtk_grid_new();
        gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
        gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
        gtk_widget_set_halign(grid, GTK_ALIGN_START);

        const char *q = gtk_entry_get_text(GTK_ENTRY(app->search_entry));
        int shown = 0;

        for (int i = 0; i < app->album_count; i++) {
            if (q && q[0] && strcasestr(app->albums[i].name, q) == NULL) continue;

            GtkWidget *btn = gtk_button_new();
            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
            gtk_widget_set_can_focus(btn, FALSE);
            gtk_widget_set_halign(btn, GTK_ALIGN_START);
            gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hg-album-card");
            g_object_set_data(G_OBJECT(btn), "album-idx", GINT_TO_POINTER(i));
            g_signal_connect(btn, "clicked", G_CALLBACK(on_album_card_clicked), app);

            GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
            MediaItem fake;
            memset(&fake, 0, sizeof(fake));
            snprintf(fake.fullpath, sizeof(fake.fullpath), "%s", app->albums[i].cover_path);
            fake.kind  = app->albums[i].cover_kind;
            fake.mtime = app->albums[i].latest_mtime;
            fake.size  = app->albums[i].cover_size;
            GdkPixbuf *pb = hg_get_thumb(app, &fake, tsz);
            GtkWidget *img = pb ? gtk_image_new_from_pixbuf(pb) : gtk_image_new_from_icon_name("folder-pictures", GTK_ICON_SIZE_DIALOG);
            if (pb) g_object_unref(pb);
            gtk_widget_set_size_request(img, tsz, tsz);

            GtkWidget *ln = gtk_label_new(app->albums[i].name);
            gtk_label_set_xalign(GTK_LABEL(ln), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(ln), 16);

            char cstr[64];
            snprintf(cstr, sizeof(cstr), "%d item%s", app->albums[i].count, app->albums[i].count == 1 ? "" : "s");
            GtkWidget *lc = gtk_label_new(cstr);
            gtk_label_set_xalign(GTK_LABEL(lc), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(lc), "hg-sub");

            gtk_box_pack_start(GTK_BOX(vb), img, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(vb), ln, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(vb), lc, FALSE, FALSE, 0);
            gtk_container_add(GTK_CONTAINER(btn), vb);
            gtk_grid_attach(GTK_GRID(grid), btn, shown % cols, shown / cols, 1, 1);
            shown++;
        }

        if (shown == 0) {
            GtkWidget *emp = gtk_label_new("No albums found yet.\nAdd images/videos or tap + Album.");
            gtk_label_set_justify(GTK_LABEL(emp), GTK_JUSTIFY_CENTER);
            gtk_style_context_add_class(gtk_widget_get_style_context(emp), "hg-sub");
            gtk_box_pack_start(GTK_BOX(app->content_box), emp, TRUE, TRUE, 40);
        } else {
            gtk_box_pack_start(GTK_BOX(app->content_box), grid, FALSE, FALSE, 0);
        }
        gtk_widget_show_all(app->content_box);
        return;
    }

    char sc[64];
    snprintf(sc, sizeof(sc), "%d item%s", app->filtered_count, app->filtered_count == 1 ? "" : "s");
    gtk_label_set_text(GTK_LABEL(app->lbl_subcount), sc);

    if (app->filtered_count == 0) {
        const char *msg = (app->nav == NAV_TRASH) ? "Recycle Bin is empty."
                        : (app->nav == NAV_PRIVATE) ? "Private Vault is empty.\nRight-click any photo -> Move to Private Vault."
                        : "No photos or videos here yet.";
        GtkWidget *emp = gtk_label_new(msg);
        gtk_label_set_justify(GTK_LABEL(emp), GTK_JUSTIFY_CENTER);
        gtk_style_context_add_class(gtk_widget_get_style_context(emp), "hg-sub");
        gtk_box_pack_start(GTK_BOX(app->content_box), emp, TRUE, TRUE, 50);
        gtk_widget_show_all(app->content_box);
        return;
    }

    int cols = calc_grid_cols(app, tsz + 12, 8);
    app->last_grid_cols = cols;

    char cur_day[64] = "";
    GtkWidget *cur_grid = NULL;
    int day_idx = 0;
    int cap = app->filtered_count > HG_MAX_RENDER ? HG_MAX_RENDER : app->filtered_count;
    app->rendered_count = cap;

    for (int f = 0; f < cap; f++) {
        MediaItem *it = &app->items[app->filtered[f]];
        char day[64];
        hg_day_label(it->mtime, day, sizeof(day));
        if (strcmp(day, cur_day) != 0) {
            snprintf(cur_day, sizeof(cur_day), "%s", day);
            GtkWidget *dl = gtk_label_new(cur_day);
            gtk_label_set_xalign(GTK_LABEL(dl), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(dl), "hg-day-hdr");
            gtk_box_pack_start(GTK_BOX(app->content_box), dl, FALSE, FALSE, 0);

            cur_grid = gtk_grid_new();
            gtk_grid_set_row_spacing(GTK_GRID(cur_grid), 8);
            gtk_grid_set_column_spacing(GTK_GRID(cur_grid), 8);
            gtk_widget_set_halign(cur_grid, GTK_ALIGN_START);
            gtk_box_pack_start(GTK_BOX(app->content_box), cur_grid, FALSE, FALSE, 0);
            day_idx = 0;
        }
        GtkWidget *tile = make_media_tile(app, f);
        gtk_grid_attach(GTK_GRID(cur_grid), tile, day_idx % cols, day_idx / cols, 1, 1);
        day_idx++;
    }

    gtk_widget_show_all(app->content_box);
    ui_sync_all_tiles_visual(app);
}

/* ==================== NAVIGATION ==================== */
static void ui_navigate(GalApp *app, NavSection sec) {
    ui_stop_slideshow(app);
    if (app->in_viewer) ui_close_viewer(app);

    if (sec == NAV_PRIVATE && !app->private_unlocked) {
        if (!unlock_or_set_vault_pin(app, false)) return;
    }

    clear_selection(app);
    app->nav = sec;

    if (sec == NAV_TRASH)        hg_scan_special_dir(app, app->trash_dir, true);
    else if (sec == NAV_PRIVATE) hg_scan_special_dir(app, app->vault_dir, false);
    else                         hg_scan_all(app);

    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";
    hg_build_filtered(app, q);

    if (sec == NAV_ALBUM_IN) {
        gtk_label_set_text(GTK_LABEL(app->lbl_header), app->active_album_name);
        gtk_widget_show(app->btn_back_album);
    } else {
        gtk_widget_hide(app->btn_back_album);
        const char *titles[8] = {
            "Pictures", "Albums", "Album", "Videos",
            "Favorites", "Recent", "Private Vault", "Recycle Bin"
        };
        gtk_label_set_text(GTK_LABEL(app->lbl_header), titles[sec]);
    }

    for (int i = 0; i < 8; i++) {
        if (!app->nav_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(app->nav_btns[i]);
        bool active = (i == (int)sec) || (sec == NAV_ALBUM_IN && i == NAV_ALBUMS);
        if (active) gtk_style_context_add_class(sc, "hg-nav-active");
        else        gtk_style_context_remove_class(sc, "hg-nav-active");
    }

    if (!app->is_wide) ui_set_drawer_open(app, false);
    ui_render_browse(app);
    ui_update_sel_header(app);
}

/* ==================== FULL VIEWER (PHOTO + EMBEDDED VLC-STYLE VIDEO) ==================== */
static void ui_show_info_popover(GalApp *app, const MediaItem *it, GtkWidget *anchor) {
    MediaMeta meta;
    hg_read_metadata(it, &meta);
    char szs[32], durs[32] = "", dims[48];
    hg_fmt_size(it->size, szs, sizeof(szs));
    if (meta.width > 0 && meta.height > 0) snprintf(dims, sizeof(dims), "%d x %d px", meta.width, meta.height);
    else snprintf(dims, sizeof(dims), "Unknown");
    if (it->kind == MEDIA_VIDEO && meta.duration_sec > 0.1) hg_fmt_dur(meta.duration_sec, durs, sizeof(durs));

    char body[1600];
    snprintf(body, sizeof(body),
        "Name:  %s\n"
        "Format:  %s%s%s\n"
        "Dimensions:  %s\n"
        "Size:  %s%s%s\n"
        "Date:  %s\n"
        "%s%s%s"
        "Location:  %s",
        it->filename,
        meta.format, meta.video_codec[0] ? " / " : "", meta.video_codec,
        dims,
        szs, durs[0] ? "   |   Duration: " : "", durs,
        meta.date_taken,
        meta.camera[0] ? "Camera:  " : "", meta.camera, meta.camera[0] ? "\n" : "",
        it->orig_path[0] ? it->orig_path : it->fullpath);

    GtkPositionType pos = app->in_viewer ? GTK_POS_BOTTOM : GTK_POS_RIGHT;
    if (!app->info_popover) {
        app->info_popover = gtk_popover_new(anchor);
        gtk_popover_set_position(GTK_POPOVER(app->info_popover), pos);
        app->lbl_info_body = gtk_label_new("");
        gtk_widget_set_can_focus(app->lbl_info_body, FALSE);
        gtk_label_set_xalign(GTK_LABEL(app->lbl_info_body), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(app->lbl_info_body), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(app->lbl_info_body), 44);
        gtk_container_add(GTK_CONTAINER(app->info_popover), app->lbl_info_body);
        gtk_widget_show(app->lbl_info_body);
    } else {
        gtk_popover_set_relative_to(GTK_POPOVER(app->info_popover), anchor);
        gtk_popover_set_position(GTK_POPOVER(app->info_popover), pos);
    }
    gtk_label_set_text(GTK_LABEL(app->lbl_info_body), body);
    gtk_popover_popup(GTK_POPOVER(app->info_popover));
}

static gboolean on_view_canvas_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    GalApp *app = (GalApp *)data;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);

    cairo_set_source_rgb(cr, 0.055, 0.058, 0.068);
    cairo_rectangle(cr, 0, 0, aw, ah);
    cairo_fill(cr);

    if (!app->view_pixbuf) return FALSE;

    int pw = gdk_pixbuf_get_width(app->view_pixbuf);
    int ph = gdk_pixbuf_get_height(app->view_pixbuf);
    if (pw <= 0 || ph <= 0) return FALSE;

    double fit_s = fmin((double)(aw - 24) / (double)pw, (double)(ah - 24) / (double)ph);
    if (fit_s > 1.0 && app->view_zoom <= 1.001) fit_s = fmin(fit_s, 1.5);
    double s = fit_s * app->view_zoom;

    cairo_save(cr);
    cairo_translate(cr, aw * 0.5, ah * 0.5);
    if (app->view_rot != 0) cairo_rotate(cr, app->view_rot * M_PI / 180.0);
    cairo_scale(cr, s, s);
    gdk_cairo_set_source_pixbuf(cr, app->view_pixbuf, -pw * 0.5, -ph * 0.5);
    cairo_paint(cr);
    cairo_restore(cr);
    return FALSE;
}

static gboolean on_view_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    if (ev->direction == GDK_SCROLL_UP || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y < 0)) {
        app->view_zoom *= 1.15;
        if (app->view_zoom > 8.0) app->view_zoom = 8.0;
        gtk_widget_queue_draw(app->view_image_area);
        return TRUE;
    }
    if (ev->direction == GDK_SCROLL_DOWN || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y > 0)) {
        app->view_zoom /= 1.15;
        if (app->view_zoom < 0.25) app->view_zoom = 0.25;
        gtk_widget_queue_draw(app->view_image_area);
        return TRUE;
    }
    return FALSE;
}

static void on_film_clicked(GtkButton *b, gpointer data) {
    int fpos = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "fpos"));
    ui_open_viewer((GalApp *)data, fpos);
}

static void ui_rebuild_filmstrip(GalApp *app) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->filmstrip_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    int start = app->view_filtered_pos - 7;
    if (start < 0) start = 0;
    int end = start + 15;
    if (end > app->filtered_count) end = app->filtered_count;

    for (int f = start; f < end; f++) {
        MediaItem *it = &app->items[app->filtered[f]];
        GtkWidget *btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(btn, FALSE);
        g_object_set_data(G_OBJECT(btn), "fpos", GINT_TO_POINTER(f));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_film_clicked), app);
        if (f == app->view_filtered_pos) {
            gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hg-film-cur");
        }
        GdkPixbuf *pb = hg_get_thumb(app, it, 48);
        GtkWidget *im = pb ? gtk_image_new_from_pixbuf(pb) : gtk_image_new_from_icon_name("image-x-generic", GTK_ICON_SIZE_LARGE_TOOLBAR);
        if (pb) g_object_unref(pb);
        gtk_container_add(GTK_CONTAINER(btn), im);
        gtk_box_pack_start(GTK_BOX(app->filmstrip_box), btn, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(app->filmstrip_box);
}

static void ui_open_viewer(GalApp *app, int fpos) {
    if (fpos < 0 || fpos >= app->filtered_count) return;
    if (app->items[app->filtered[fpos]].kind != MEDIA_VIDEO) hg_video_stop(app);

    app->view_filtered_pos = fpos;
    app->in_viewer = true;
    app->view_zoom = 1.0;
    app->view_rot  = 0;

    MediaItem *it = &app->items[app->filtered[fpos]];
    gtk_label_set_text(GTK_LABEL(app->lbl_view_title), it->filename);
    gtk_image_set_from_icon_name(GTK_IMAGE(app->img_view_fav), it->is_fav ? "starred-symbolic" : "non-starred-symbolic", GTK_ICON_SIZE_BUTTON);
    if (it->is_fav) gtk_style_context_add_class(gtk_widget_get_style_context(app->btn_view_fav), "hg-fav-on");
    else            gtk_style_context_remove_class(gtk_widget_get_style_context(app->btn_view_fav), "hg-fav-on");

    gtk_widget_hide(app->left_spacer);
    gtk_widget_hide(app->sidebar_revealer);
    gtk_widget_hide(app->drawer_scrim);
    gtk_stack_set_visible_child_name(GTK_STACK(app->right_stack), "viewer");
    ui_rebuild_filmstrip(app);

    if (it->kind == MEDIA_VIDEO) {
        gtk_widget_hide(app->btn_view_rot);
        if (app->btn_view_edit) gtk_widget_hide(app->btn_view_edit);
        if (app->btn_view_ocr)  gtk_widget_hide(app->btn_view_ocr);
        gtk_stack_set_visible_child_name(GTK_STACK(app->viewer_mode_stack), "video");
        hg_video_play(app, it->fullpath);
    } else {
        gtk_widget_show(app->btn_view_rot);
        if (app->btn_view_edit) gtk_widget_show(app->btn_view_edit);
        if (app->btn_view_ocr)  gtk_widget_show(app->btn_view_ocr);
        if (app->view_pixbuf) { g_object_unref(app->view_pixbuf); app->view_pixbuf = NULL; }
        GdkPixbuf *raw = gdk_pixbuf_new_from_file(it->fullpath, NULL);
        if (raw) {
            app->view_pixbuf = gdk_pixbuf_apply_embedded_orientation(raw);
            g_object_unref(raw);
        }
        gtk_stack_set_visible_child_name(GTK_STACK(app->viewer_mode_stack), "photo");
        gtk_widget_queue_draw(app->view_image_area);
    }
}

static void ui_close_viewer(GalApp *app) {
    ui_stop_slideshow(app);
    hg_video_stop(app);
    app->in_viewer = false;
    if (app->view_pixbuf) { g_object_unref(app->view_pixbuf); app->view_pixbuf = NULL; }
    gtk_stack_set_visible_child_name(GTK_STACK(app->right_stack), "browse");
    if (app->is_wide) {
        gtk_widget_show(app->left_spacer);
        ui_set_drawer_open(app, true);
    }
}

static void on_back_viewer_btn(GtkButton *b, gpointer d) { (void)b; ui_close_viewer((GalApp *)d); }

static gboolean on_slideshow_tick(gpointer data) {
    GalApp *app = (GalApp *)data;
    if (!app->slideshow_on || !app->in_viewer || app->filtered_count <= 1) {
        app->slideshow_on = false;
        app->slideshow_tid = 0;
        return G_SOURCE_REMOVE;
    }
    int next = (app->view_filtered_pos + 1) % app->filtered_count;
    ui_open_viewer(app, next);
    return G_SOURCE_CONTINUE;
}

static void ui_stop_slideshow(GalApp *app) {
    app->slideshow_on = false;
    if (app->slideshow_tid > 0) { g_source_remove(app->slideshow_tid); app->slideshow_tid = 0; }
}

static void ui_start_slideshow(GalApp *app) {
    if (app->filtered_count == 0) return;
    if (!app->in_viewer) ui_open_viewer(app, 0);
    ui_stop_slideshow(app);
    app->slideshow_on = true;
    app->slideshow_tid = g_timeout_add(3000, on_slideshow_tick, app);
}

/* ==================== HEADER BUTTON CALLBACKS ==================== */
static void on_sel_all_btn(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    app->select_mode = true;
    for (int i = 0; i < app->filtered_count; i++) app->items[app->filtered[i]].selected = true;
    ui_sync_all_tiles_visual(app);
    ui_update_sel_header(app);
}

static void on_sel_deselect_btn(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    for (int i = 0; i < app->item_count; i++) app->items[i].selected = false;
    app->last_clicked_fpos = -1;
    ui_sync_all_tiles_visual(app);
    ui_update_sel_header(app);
}

static void on_sel_done_btn(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    clear_selection(app);
    ui_sync_all_tiles_visual(app);
    ui_update_sel_header(app);
}

static void on_sel_copy_btn(GtkButton *b, gpointer d) { (void)b; bulk_copy_cut((GalApp *)d, false); }
static void on_sel_cut_btn(GtkButton *b, gpointer d)  { (void)b; bulk_copy_cut((GalApp *)d, true);  }


static void on_toggle_select_mode(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    app->select_mode = true;
    ui_sync_all_tiles_visual(app);
    ui_update_sel_header(app);
}

static void on_create_album_btn(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    char dir[768];
    if (ask_create_album_dialog(app, dir, sizeof(dir))) ui_navigate(app, NAV_ALBUMS);
}

static void on_pop_zoom_minus(GtkButton *b, gpointer d) { (void)b; ui_grid_zoom_delta((GalApp *)d, -1); }
static void on_pop_zoom_plus(GtkButton *b, gpointer d)  { (void)b; ui_grid_zoom_delta((GalApp *)d,  1); }
static void on_pop_zoom_reset(GtkButton *b, gpointer d) { (void)b; ui_grid_zoom_delta((GalApp *)d,  0); }

static void close_more_pop(GalApp *app) {
    if (app->more_popover) gtk_popover_popdown(GTK_POPOVER(app->more_popover));
}
static void on_pop_sel_all(GtkButton *b, gpointer d)    { (void)b; GalApp *a = (GalApp *)d; close_more_pop(a); on_sel_all_btn(NULL, a); }
static void on_pop_slide(GtkButton *b, gpointer d)      { (void)b; GalApp *a = (GalApp *)d; close_more_pop(a); ui_start_slideshow(a); }
static void on_pop_dups(GtkButton *b, gpointer d)       { (void)b; GalApp *a = (GalApp *)d; close_more_pop(a); ui_run_duplicates_tool(a); }
static void on_pop_refresh(GtkButton *b, gpointer d)    { (void)b; GalApp *a = (GalApp *)d; close_more_pop(a); ui_navigate(a, a->nav); }
static void on_pop_trash(GtkButton *b, gpointer d)      { (void)b; GalApp *a = (GalApp *)d; close_more_pop(a); hg_empty_trash(a); ui_navigate(a, NAV_TRASH); }
static void on_pop_settings(GtkButton *b, gpointer d)   { (void)b; GalApp *a = (GalApp *)d; close_more_pop(a); on_settings_clicked(NULL, a); }

static GtkWidget *make_pop_row(const char *txt, GCallback cb, GalApp *app) {
    GtkWidget *btn = gtk_button_new_with_label(txt);
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn, FALSE);
    GtkWidget *ch = gtk_bin_get_child(GTK_BIN(btn));
    if (GTK_IS_LABEL(ch)) gtk_label_set_xalign(GTK_LABEL(ch), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hg-pop-item");
    g_signal_connect(btn, "clicked", cb, app);
    return btn;
}

static void on_more_menu_btn(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    if (app->more_popover) { gtk_widget_destroy(app->more_popover); app->more_popover = NULL; app->lbl_zoom_pct = NULL; }

    app->more_popover = gtk_popover_new(GTK_WIDGET(b));
    gtk_popover_set_position(GTK_POPOVER(app->more_popover), GTK_POS_BOTTOM);

    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(vb, 224, -1);

    GtkWidget *zrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *zlbl = gtk_label_new("Zoom");
    gtk_label_set_xalign(GTK_LABEL(zlbl), 0.0f);
    gtk_box_pack_start(GTK_BOX(zrow), zlbl, TRUE, TRUE, 4);

    GtkWidget *zm = gtk_button_new_with_label("-");
    gtk_widget_set_can_focus(zm, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(zm), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(zm), "hg-zoom-btn");
    g_signal_connect(zm, "clicked", G_CALLBACK(on_pop_zoom_minus), app);

    int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
    char zbuf[24];
    snprintf(zbuf, sizeof(zbuf), "%d%%", (tsz * 100 + 78) / 156);
    GtkWidget *zreset = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(zreset), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(zreset, FALSE);
    gtk_widget_set_tooltip_text(zreset, "Reset Zoom (100%)");
    app->lbl_zoom_pct = gtk_label_new(zbuf);
    gtk_widget_set_size_request(app->lbl_zoom_pct, 42, -1);
    gtk_container_add(GTK_CONTAINER(zreset), app->lbl_zoom_pct);
    g_signal_connect(zreset, "clicked", G_CALLBACK(on_pop_zoom_reset), app);

    GtkWidget *zp = gtk_button_new_with_label("+");
    gtk_widget_set_can_focus(zp, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(zp), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(zp), "hg-zoom-btn");
    g_signal_connect(zp, "clicked", G_CALLBACK(on_pop_zoom_plus), app);

    gtk_box_pack_end(GTK_BOX(zrow), zp, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(zrow), zreset, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(zrow), zm, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(vb), zrow, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vb), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 3);
    gtk_box_pack_start(GTK_BOX(vb), make_pop_row("Select All",               G_CALLBACK(on_pop_sel_all),  app), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), make_pop_row("Start Slideshow",          G_CALLBACK(on_pop_slide),    app), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), make_pop_row("Delete Duplicates...",     G_CALLBACK(on_pop_dups),     app), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), make_pop_row("Refresh Library",          G_CALLBACK(on_pop_refresh),  app), FALSE, FALSE, 0);
    if (app->nav == NAV_TRASH) {
        gtk_box_pack_start(GTK_BOX(vb), make_pop_row("Empty Recycle Bin",    G_CALLBACK(on_pop_trash),    app), FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(vb), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 3);
    gtk_box_pack_start(GTK_BOX(vb), make_pop_row("Settings & Private Vault", G_CALLBACK(on_pop_settings), app), FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(app->more_popover), vb);
    gtk_widget_show_all(vb);
    gtk_popover_popup(GTK_POPOVER(app->more_popover));
}

static void on_view_prev(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos > 0) ui_open_viewer(app, app->view_filtered_pos - 1);
}
static void on_view_next(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos + 1 < app->filtered_count) ui_open_viewer(app, app->view_filtered_pos + 1);
}
static void on_view_info_btn(GtkButton *b, gpointer d) {
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos >= 0 && app->view_filtered_pos < app->filtered_count)
        ui_show_info_popover(app, &app->items[app->filtered[app->view_filtered_pos]], GTK_WIDGET(b));
}
static void on_view_fav_btn(GtkButton *b, gpointer d) {
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos < 0 || app->view_filtered_pos >= app->filtered_count) return;
    bool nf = hg_fav_toggle(app, app->items[app->filtered[app->view_filtered_pos]].fullpath);
    (void)b;
    gtk_image_set_from_icon_name(GTK_IMAGE(app->img_view_fav), nf ? "starred-symbolic" : "non-starred-symbolic", GTK_ICON_SIZE_BUTTON);
    if (nf) gtk_style_context_add_class(gtk_widget_get_style_context(app->btn_view_fav), "hg-fav-on");
    else    gtk_style_context_remove_class(gtk_widget_get_style_context(app->btn_view_fav), "hg-fav-on");
}
static void on_view_edit_btn(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos < 0 || app->view_filtered_pos >= app->filtered_count) return;
    MediaItem *it = &app->items[app->filtered[app->view_filtered_pos]];
    if (it->kind == MEDIA_IMAGE) hg_editor_open(app, it->fullpath);
}

static void on_view_ocr_btn(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos < 0 || app->view_filtered_pos >= app->filtered_count) return;
    MediaItem *it = &app->items[app->filtered[app->view_filtered_pos]];
    if (it->kind == MEDIA_IMAGE) hg_ocr_show_dialog(app, it->fullpath);
}

void hg_ui_on_editor_closed(GalApp *app, bool saved, const char *saved_path) {
    if (saved) {
        ui_navigate(app, app->nav);
        if (saved_path && saved_path[0]) {
            for (int f = 0; f < app->filtered_count; f++) {
                if (strcmp(app->items[app->filtered[f]].fullpath, saved_path) == 0) {
                    ui_open_viewer(app, f);
                    return;
                }
            }
        }
        return;
    }
    if (app->in_viewer) {
        gtk_stack_set_visible_child_name(GTK_STACK(app->right_stack), "viewer");
    } else {
        gtk_stack_set_visible_child_name(GTK_STACK(app->right_stack), "browse");
        if (app->is_wide) {
            gtk_widget_show(app->left_spacer);
            ui_set_drawer_open(app, true);
        }
    }
}

static void on_view_rot_btn(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    app->view_rot = (app->view_rot + 90) % 360;
    gtk_widget_queue_draw(app->view_image_area);
}
static void on_view_copy_btn(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos < 0 || app->view_filtered_pos >= app->filtered_count) return;
    char *arr[1] = { app->items[app->filtered[app->view_filtered_pos]].fullpath };
    hg_clipboard_set_files(app, arr, 1, false);
}
static void on_view_folder_btn(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos < 0 || app->view_filtered_pos >= app->filtered_count) return;
    hg_open_in_folder(app, app->items[app->filtered[app->view_filtered_pos]].fullpath);
}
static void on_view_del_btn(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    if (app->view_filtered_pos < 0 || app->view_filtered_pos >= app->filtered_count) return;
    int pos = app->view_filtered_pos;
    hg_video_stop(app);
    hg_move_to_trash(app, app->items[app->filtered[pos]].fullpath);
    ui_close_viewer(app);
    ui_navigate(app, app->nav);
    if (app->filtered_count > 0) ui_open_viewer(app, pos < app->filtered_count ? pos : app->filtered_count - 1);
}

static void ui_switch_video_step(GalApp *app, int dir) {
    if (app->filtered_count <= 1) return;
    int pos = app->view_filtered_pos;
    for (int step = 1; step < app->filtered_count; step++) {
        int cand = pos + dir * step;
        if (cand < 0 || cand >= app->filtered_count) break;
        if (app->items[app->filtered[cand]].kind == MEDIA_VIDEO) {
            ui_open_viewer(app, cand);
            return;
        }
    }
    int adj = pos + dir;
    if (adj >= 0 && adj < app->filtered_count) ui_open_viewer(app, adj);
}

static gboolean on_space_hold_2x(gpointer data) {
    GalApp *app = (GalApp *)data;
    app->space_hold_tid = 0;
    if (app->space_held && app->in_viewer && app->vp.active) {
        hg_video_set_boost_2x(app, true);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_space_real_release(gpointer data) {
    GalApp *app = (GalApp *)data;
    app->space_rel_tid = 0;
    app->space_held = false;
    if (app->space_hold_tid > 0) {
        g_source_remove(app->space_hold_tid);
        app->space_hold_tid = 0;
        if (app->in_viewer && app->vp.active) hg_video_toggle_pause(app);
    } else if (app->vp.boost_2x) {
        hg_video_set_boost_2x(app, false);
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_key_release(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    if (app->in_viewer && app->vp.active && ev->keyval == GDK_KEY_space) {
        if (app->space_rel_tid > 0) g_source_remove(app->space_rel_tid);
        app->space_rel_tid = g_timeout_add(40, on_space_real_release, app);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_browse_scroll_zoom(GtkWidget *w, GdkEventScroll *ev, gpointer data) {
    (void)w;
    if (!(ev->state & GDK_CONTROL_MASK)) return FALSE;
    GalApp *app = (GalApp *)data;
    if (app->in_viewer) return FALSE;
    if (ev->direction == GDK_SCROLL_UP || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y < 0)) {
        ui_grid_zoom_delta(app, 1);
        return TRUE;
    }
    if (ev->direction == GDK_SCROLL_DOWN || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y > 0)) {
        ui_grid_zoom_delta(app, -1);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    if (app->in_editor) {
        if (ev->keyval == GDK_KEY_Escape) { hg_editor_close(app, false, NULL); return TRUE; }
        return FALSE;
    }
    if (app->in_viewer) {
        bool in_vid = (app->vp.active);
        if (ev->keyval == GDK_KEY_Escape) {
            if (app->vp.is_fs) { hg_video_toggle_fullscreen(app); return TRUE; }
            ui_close_viewer(app);
            return TRUE;
        }
        if (in_vid) {
            if (ev->keyval == GDK_KEY_space) {
                if (app->space_rel_tid > 0) {
                    g_source_remove(app->space_rel_tid);
                    app->space_rel_tid = 0;
                    return TRUE;
                }
                if (!app->space_held) {
                    app->space_held = true;
                    app->space_hold_tid = g_timeout_add(240, on_space_hold_2x, app);
                }
                return TRUE;
            }
            if (ev->keyval == GDK_KEY_Left)      { hg_video_seek_rel(app, -10.0); return TRUE; }
            if (ev->keyval == GDK_KEY_Right)     { hg_video_seek_rel(app,  10.0); return TRUE; }
            if (ev->keyval == GDK_KEY_Up)        { hg_video_volume_delta(app,  5.0); return TRUE; }
            if (ev->keyval == GDK_KEY_Down)      { hg_video_volume_delta(app, -5.0); return TRUE; }
            if (ev->keyval == GDK_KEY_Page_Up)   { ui_switch_video_step(app, -1); return TRUE; }
            if (ev->keyval == GDK_KEY_Page_Down) { ui_switch_video_step(app,  1); return TRUE; }
            if (ev->keyval == GDK_KEY_f || ev->keyval == GDK_KEY_F) { hg_video_toggle_fullscreen(app); return TRUE; }
        } else {
            if (ev->keyval == GDK_KEY_Left || ev->keyval == GDK_KEY_Page_Up)    { on_view_prev(NULL, app); return TRUE; }
            if (ev->keyval == GDK_KEY_Right || ev->keyval == GDK_KEY_Page_Down) { on_view_next(NULL, app); return TRUE; }
            if (ev->keyval == GDK_KEY_Delete) { on_view_del_btn(NULL, app); return TRUE; }
            if (ev->keyval == GDK_KEY_plus || ev->keyval == GDK_KEY_equal) { app->view_zoom *= 1.2; gtk_widget_queue_draw(app->view_image_area); return TRUE; }
            if (ev->keyval == GDK_KEY_minus)  { app->view_zoom /= 1.2; if (app->view_zoom < 0.25) app->view_zoom = 0.25; gtk_widget_queue_draw(app->view_image_area); return TRUE; }
            if (ev->keyval == GDK_KEY_0)      { app->view_zoom = 1.0; gtk_widget_queue_draw(app->view_image_area); return TRUE; }
        }
    } else if (ev->keyval == GDK_KEY_Escape && (app->select_mode || count_selected(app) > 0)) {
        on_sel_done_btn(NULL, app);
        return TRUE;
    } else if (ev->state & GDK_CONTROL_MASK) {
        if (ev->keyval == GDK_KEY_plus || ev->keyval == GDK_KEY_equal || ev->keyval == GDK_KEY_KP_Add) { ui_grid_zoom_delta(app, 1); return TRUE; }
        if (ev->keyval == GDK_KEY_minus || ev->keyval == GDK_KEY_KP_Subtract)                          { ui_grid_zoom_delta(app, -1); return TRUE; }
        if (ev->keyval == GDK_KEY_0 || ev->keyval == GDK_KEY_KP_0)                                     { ui_grid_zoom_delta(app, 0); return TRUE; }
        if (ev->keyval == GDK_KEY_a || ev->keyval == GDK_KEY_A) { on_sel_all_btn(NULL, app); return TRUE; }
        if (ev->keyval == GDK_KEY_c || ev->keyval == GDK_KEY_C) { bulk_copy_cut(app, false); return TRUE; }
        if (ev->keyval == GDK_KEY_x || ev->keyval == GDK_KEY_X) { bulk_copy_cut(app, true); return TRUE; }
    }
    return FALSE;
}

static gboolean on_win_delete(GtkWidget *w, GdkEvent *ev, gpointer data) {
    (void)w; (void)ev;
    hg_video_stop((GalApp *)data);
    gtk_main_quit();
    return FALSE;
}

/* ==================== RESPONSIVE OVERLAY DRAWER ==================== */
static void ui_set_drawer_open(GalApp *app, bool open) {
    if (app->in_viewer || app->in_editor) return;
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

static void on_menu_btn_clicked(GtkButton *b, gpointer d) {
    (void)b;
    GalApp *app = (GalApp *)d;
    bool cur = gtk_revealer_get_reveal_child(GTK_REVEALER(app->sidebar_revealer));
    ui_set_drawer_open(app, !cur);
}

static void on_drawer_close_btn(GtkButton *b, gpointer d) { (void)b; ui_set_drawer_open((GalApp *)d, false); }

static void on_revealer_done(GObject *obj, GParamSpec *ps, gpointer data) {
    (void)ps;
    GalApp *app = (GalApp *)data;
    if (!app->is_wide && !gtk_revealer_get_reveal_child(GTK_REVEALER(obj)) &&
        !gtk_revealer_get_child_revealed(GTK_REVEALER(obj))) {
        gtk_widget_hide(app->sidebar_revealer);
    }
}

static gboolean on_scrim_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w; (void)ev;
    ui_set_drawer_open((GalApp *)data, false);
    return TRUE;
}

static void update_responsive(GalApp *app, int w) {
    if (w <= 0) return;
    bool wide = (w >= 780);
    int content_w = wide ? (w - SIDEBAR_W) : w;
    bool compact_sel = (content_w < 680);
    bool narrow_norm = (content_w < 510);

    bool changed_wide = (wide != app->is_wide);
    bool changed_hdr  = (compact_sel != app->is_compact_hdr) || (narrow_norm != app->is_narrow_normal);
    app->is_wide = wide;
    app->is_compact_hdr = compact_sel;
    app->is_narrow_normal = narrow_norm;

    if (app->in_viewer || app->in_editor) return;

    if (changed_wide) {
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
    if (changed_hdr || changed_wide) {
        ui_update_sel_header(app);
    }
}

static gboolean on_deferred_relayout(gpointer data) {
    GalApp *app = (GalApp *)data;
    app->relayout_tid = 0;
    if (!app->in_viewer && (app->filtered_count > 0 || app->nav == NAV_ALBUMS)) {
        int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
        int nc = (app->nav == NAV_ALBUMS) ? calc_grid_cols(app, tsz + 16, 10) : calc_grid_cols(app, tsz + 8, 8);
        if (nc != app->last_grid_cols) ui_render_browse(app);
    }
    return G_SOURCE_REMOVE;
}

static void on_win_alloc(GtkWidget *w, GtkAllocation *a, gpointer d) {
    (void)w;
    GalApp *app = (GalApp *)d;
    if (!a || a->width <= 0) return;
    update_responsive(app, a->width);
    if (!app->in_viewer && (app->filtered_count > 0 || app->nav == NAV_ALBUMS)) {
        int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
        int nc = (app->nav == NAV_ALBUMS) ? calc_grid_cols(app, tsz + 16, 10) : calc_grid_cols(app, tsz + 8, 8);
        if (nc != app->last_grid_cols && app->relayout_tid == 0) {
            app->relayout_tid = g_timeout_add(45, on_deferred_relayout, app);
        }
    }
}
static gboolean on_deferred_resp_check(gpointer data) {
    GalApp *app = (GalApp *)data;
    app->resp_tid = 0;
    if (app->win) {
        int ww = 0, wh = 0;
        gtk_window_get_size(GTK_WINDOW(app->win), &ww, &wh);
        if (ww > 0) {
            update_responsive(app, ww);
            if (app->in_editor) hg_editor_update_layout(app, ww);
            if (!app->in_viewer && !app->in_editor && (app->filtered_count > 0 || app->nav == NAV_ALBUMS)) {
                int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
                int nc = (app->nav == NAV_ALBUMS) ? calc_grid_cols(app, tsz + 16, 10) : calc_grid_cols(app, tsz + 8, 8);
                if (nc != app->last_grid_cols) ui_render_browse(app);
            }
        }
    }
    return G_SOURCE_REMOVE;
}

static gboolean on_win_configure(GtkWidget *w, GdkEventConfigure *ev, gpointer d) {
    (void)w;
    GalApp *app = (GalApp *)d;
    if (ev && ev->width > 0) {
        update_responsive(app, ev->width);
        if (app->in_editor) hg_editor_update_layout(app, ev->width);
        if (!app->in_viewer && !app->in_editor && (app->filtered_count > 0 || app->nav == NAV_ALBUMS)) {
            int tsz = (app->grid_thumb_sz >= 80) ? app->grid_thumb_sz : 156;
            int nc = (app->nav == NAV_ALBUMS) ? calc_grid_cols(app, tsz + 16, 10) : calc_grid_cols(app, tsz + 8, 8);
            if (nc != app->last_grid_cols && app->relayout_tid == 0) {
                app->relayout_tid = g_timeout_add(45, on_deferred_relayout, app);
            }
        }
    }
    return FALSE;
}

static gboolean on_win_state(GtkWidget *w, GdkEventWindowState *ev, gpointer d) {
    (void)w;
    GalApp *app = (GalApp *)d;
    app->is_maximized = ((ev->new_window_state & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN)) != 0);
    if (app->resp_tid > 0) g_source_remove(app->resp_tid);
    app->resp_tid = g_timeout_add(40, on_deferred_resp_check, app);
    return FALSE;
}

static void on_nav_btn_clicked(GtkButton *b, gpointer data) {
    NavSection sec = (NavSection)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "nav-sec"));
    ui_navigate((GalApp *)data, sec);
}

static gboolean on_clear_initial_focus(gpointer data) {
    GalApp *app = (GalApp *)data;
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
    return G_SOURCE_REMOVE;
}

static gboolean on_search_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    if (ev->keyval == GDK_KEY_Escape) {
        GalApp *app = (GalApp *)data;
        gtk_entry_set_text(GTK_ENTRY(app->search_entry), "");
        gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
        return TRUE;
    }
    return FALSE;
}

static void on_search_changed(GtkSearchEntry *se, gpointer data) {
    GalApp *app = (GalApp *)data;
    if (app->nav != NAV_ALBUMS) hg_build_filtered(app, gtk_entry_get_text(GTK_ENTRY(se)));
    ui_render_browse(app);
}

static gboolean on_theme_poll(gpointer data) {
    GalApp *app = (GalApp *)data;
    bool need = (g_hg_reload_sys != 0);
    g_hg_reload_sys = 0;
    struct stat st;
    if (!need && stat(app->sys_conf, &st) == 0 && st.st_mtime != app->sys_mtime) need = true;
    if (need) {
        bool old_dk = app->sys_dark;
        char old_acc[16];
        snprintf(old_acc, sizeof(old_acc), "%s", app->accent_hex);
        hg_read_sys_theme(app);
        if (old_dk != app->sys_dark || strcasecmp(old_acc, app->accent_hex) != 0) ui_apply_css(app);
    }
    return G_SOURCE_CONTINUE;
}

static GtkWidget *make_nav_btn(GalApp *app, NavSection sec, const char *icon_name, const char *label) {
    GtkWidget *b = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "hg-nav-btn");
    GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *ic = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(ic), 17);
    GtkWidget *lb = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lb), 0.0f);
    gtk_box_pack_start(GTK_BOX(hb), ic, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hb), lb, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(b), hb);
    g_object_set_data(G_OBJECT(b), "nav-sec", GINT_TO_POINTER(sec));
    g_signal_connect(b, "clicked", G_CALLBACK(on_nav_btn_clicked), app);
    app->nav_btns[sec] = b;
    return b;
}

/* ==================== MAIN ==================== */
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    static GalApp app;
    memset(&app, 0, sizeof(app));
    app.view_zoom = 1.0;
    app.last_clicked_fpos = -1;
    app.grid_thumb_sz = 156;

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,  sizeof(app.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.pic_dir,   sizeof(app.pic_dir),   "%s/Pictures", app.home_dir);
    snprintf(app.shot_dir,  sizeof(app.shot_dir),  "%s/Pictures/Screenshots", app.home_dir);
    snprintf(app.vid_dir,   sizeof(app.vid_dir),   "%s/Videos", app.home_dir);
    snprintf(app.data_dir,  sizeof(app.data_dir),  "%s/.local/share/hikmah-gallery", app.home_dir);
    snprintf(app.trash_dir, sizeof(app.trash_dir), "%s/trash", app.data_dir);
    snprintf(app.vault_dir, sizeof(app.vault_dir), "%s/private", app.data_dir);
    snprintf(app.thumb_dir, sizeof(app.thumb_dir), "%s/.cache/hikmah-gallery-thumbs", app.home_dir);
    snprintf(app.conf_path, sizeof(app.conf_path), "%s/.config/hikmah/gallery.conf", app.home_dir);
    snprintf(app.fav_path,  sizeof(app.fav_path),  "%s/favorites.list", app.data_dir);
    snprintf(app.sys_conf,  sizeof(app.sys_conf),  "%s/.config/hikmah/taskbar.conf", app.home_dir);

    hg_ensure_dirs(&app);
    hg_read_sys_theme(&app);
    hg_load_prefs(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(app.win, "hg-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Gallery");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 1060, 670);
    gtk_widget_set_size_request(app.win, 340, 400);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-gallery");
    g_signal_connect(app.win, "delete-event",       G_CALLBACK(on_win_delete), &app);
    g_signal_connect(app.win, "key-press-event",    G_CALLBACK(on_key_press),   &app);
    g_signal_connect(app.win, "key-release-event",  G_CALLBACK(on_key_release), &app);
    g_signal_connect(app.win, "size-allocate",      G_CALLBACK(on_win_alloc),  &app);
    g_signal_connect(app.win, "configure-event",    G_CALLBACK(on_win_configure), &app);
    g_signal_connect(app.win, "window-state-event", G_CALLBACK(on_win_state),     &app);
    GdkGeometry _g_hints = { .min_width = 340, .min_height = 380 };
    gtk_window_set_geometry_hints(GTK_WINDOW(app.win), NULL, &_g_hints, GDK_HINT_MIN_SIZE);

    app.overlay = gtk_overlay_new();
    app.main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    app.left_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(app.left_spacer, SIDEBAR_W, -1);
    gtk_widget_set_no_show_all(app.left_spacer, TRUE);

    app.right_stack = gtk_stack_new();
    gtk_stack_set_homogeneous(GTK_STACK(app.right_stack), FALSE);
    gtk_stack_set_transition_type(GTK_STACK(app.right_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(app.right_stack), 140);

    /* ---- PAGE 1: BROWSE ---- */
    app.browse_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_size_request(hdr, -1, 60);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "hg-hdr-bar");

    app.btn_menu = gtk_button_new_from_icon_name("open-menu-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(app.btn_menu), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_menu, FALSE);
    gtk_widget_set_size_request(app.btn_menu, 34, 34);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_menu), "hg-icon-btn");
    g_signal_connect(app.btn_menu, "clicked", G_CALLBACK(on_menu_btn_clicked), &app);

    app.btn_back_album = gtk_button_new_from_icon_name("go-previous-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(app.btn_back_album), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_back_album, FALSE);
    gtk_widget_set_no_show_all(app.btn_back_album, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_back_album), "hg-icon-btn");
    g_object_set_data(G_OBJECT(app.btn_back_album), "nav-sec", GINT_TO_POINTER(NAV_ALBUMS));
    g_signal_connect(app.btn_back_album, "clicked", G_CALLBACK(on_nav_btn_clicked), &app);

    GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    app.lbl_header = gtk_label_new("Pictures");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_header), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_header), "hg-title");
    app.lbl_subcount = gtk_label_new("0 items");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_subcount), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_subcount), "hg-sub");
    gtk_box_pack_start(GTK_BOX(tcol), app.lbl_header, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tcol), app.lbl_subcount, FALSE, FALSE, 0);

    /* Right Header Group A: Normal Mode [Search] [Lock Vault] [+ Album] [Select] [⋮] */
    app.hdr_normal_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(app.hdr_normal_box, GTK_ALIGN_CENTER);

    app.search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search media...");
    gtk_entry_set_width_chars(GTK_ENTRY(app.search_entry), 10);
    gtk_widget_set_size_request(app.search_entry, 110, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.search_entry), "hg-search");
    g_signal_connect(app.search_entry, "search-changed",  G_CALLBACK(on_search_changed),   &app);
    g_signal_connect(app.search_entry, "key-press-event", G_CALLBACK(on_search_key_press), &app);

    app.btn_lock_vault = gtk_button_new_with_label("Lock Vault");
    gtk_widget_set_can_focus(app.btn_lock_vault, FALSE);
    gtk_widget_set_no_show_all(app.btn_lock_vault, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_lock_vault), "hg-danger-btn");
    g_signal_connect(app.btn_lock_vault, "clicked", G_CALLBACK(on_lock_vault_btn), &app);

    app.btn_new_album = gtk_button_new_with_label("+ Album");
    gtk_widget_set_can_focus(app.btn_new_album, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_new_album), "hg-pill-btn");
    g_signal_connect(app.btn_new_album, "clicked", G_CALLBACK(on_create_album_btn), &app);

    app.btn_select_toggle = gtk_button_new_with_label("Select");
    gtk_widget_set_can_focus(app.btn_select_toggle, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_select_toggle), "hg-pill-btn");
    g_signal_connect(app.btn_select_toggle, "clicked", G_CALLBACK(on_toggle_select_mode), &app);

    app.btn_more_menu = gtk_button_new_with_label("⋮");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_more_menu), "hg-dots-btn");
    gtk_button_set_relief(GTK_BUTTON(app.btn_more_menu), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_more_menu, FALSE);
    gtk_widget_set_size_request(app.btn_more_menu, 34, 34);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_more_menu), "hg-icon-btn");
    g_signal_connect(app.btn_more_menu, "clicked", G_CALLBACK(on_more_menu_btn), &app);

    gtk_box_pack_start(GTK_BOX(app.hdr_normal_box), app.search_entry,      FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app.hdr_normal_box), app.btn_lock_vault,    FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_normal_box), app.btn_new_album,     FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_normal_box), app.btn_select_toggle, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_normal_box), app.btn_more_menu,     FALSE, FALSE, 0);

    /* Right Header Group B: Selection Mode (replaces Searchbar cleanly!) */
    app.hdr_sel_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(app.hdr_sel_box, GTK_ALIGN_CENTER);

    app.lbl_sel_pill = gtk_label_new("0 selected");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_sel_pill), "hg-sel-pill");

    app.btn_sel_all = gtk_button_new_with_label("Select All");
    gtk_widget_set_can_focus(app.btn_sel_all, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_all), "hg-pill-btn");
    g_signal_connect(app.btn_sel_all, "clicked", G_CALLBACK(on_sel_all_btn), &app);

    app.btn_sel_deselect = gtk_button_new_with_label("Deselect All");
    gtk_widget_set_can_focus(app.btn_sel_deselect, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_deselect), "hg-pill-btn");
    g_signal_connect(app.btn_sel_deselect, "clicked", G_CALLBACK(on_sel_deselect_btn), &app);

    app.btn_sel_copy = gtk_button_new_with_label("Copy");
    gtk_widget_set_can_focus(app.btn_sel_copy, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_copy), "hg-pill-btn");
    g_signal_connect(app.btn_sel_copy, "clicked", G_CALLBACK(on_sel_copy_btn), &app);

    app.btn_sel_cut = gtk_button_new_with_label("Cut");
    gtk_widget_set_can_focus(app.btn_sel_cut, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_cut), "hg-pill-btn");
    g_signal_connect(app.btn_sel_cut, "clicked", G_CALLBACK(on_sel_cut_btn), &app);

    app.btn_sel_actions = gtk_button_new_with_label("Actions ▾");
    gtk_widget_set_can_focus(app.btn_sel_actions, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_actions), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_actions), "hg-pill-active");
    g_signal_connect(app.btn_sel_actions, "clicked", G_CALLBACK(on_sel_actions_dropdown), &app);

    app.btn_sel_done = gtk_button_new_with_label("Discard");
    gtk_widget_set_can_focus(app.btn_sel_done, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_done), "hg-danger-btn");
    g_signal_connect(app.btn_sel_done, "clicked", G_CALLBACK(on_sel_done_btn), &app);

    app.btn_sel_compact_more = gtk_button_new_with_label("⋮");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_compact_more), "hg-dots-btn");
    gtk_button_set_relief(GTK_BUTTON(app.btn_sel_compact_more), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_sel_compact_more, FALSE);
    gtk_widget_set_size_request(app.btn_sel_compact_more, 34, 34);
    gtk_widget_set_tooltip_text(app.btn_sel_compact_more, "Selection Options");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_sel_compact_more), "hg-icon-btn");
    g_signal_connect(app.btn_sel_compact_more, "clicked", G_CALLBACK(on_sel_compact_more_btn), &app);

    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.lbl_sel_pill,         FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_all,          FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_deselect,     FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_copy,         FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_cut,          FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_actions,      FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_done,         FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.hdr_sel_box), app.btn_sel_compact_more, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(hdr), app.btn_menu,       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), app.btn_back_album, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), tcol,               TRUE,  TRUE,  4);
    gtk_box_pack_end(GTK_BOX(hdr),   app.hdr_normal_box, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr),   app.hdr_sel_box,    FALSE, FALSE, 0);

    /* Non-blocking Scrollable Content + Live 60fps Blue Rubberband */
    app.browse_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app.browse_scroll), GTK_POLICY_EXTERNAL, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(app.browse_scroll), FALSE);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(app.browse_scroll), 200);
    gtk_widget_add_events(app.browse_scroll, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(app.browse_scroll, "scroll-event", G_CALLBACK(on_browse_scroll_zoom), &app);

    app.browse_event = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(app.browse_event), FALSE);
    gtk_event_box_set_above_child(GTK_EVENT_BOX(app.browse_event), FALSE);
    gtk_widget_add_events(app.browse_event, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(app.browse_event, "button-press-event",   G_CALLBACK(on_browse_press),   &app);
    g_signal_connect(app.browse_event, "motion-notify-event",  G_CALLBACK(on_browse_motion),  &app);
    g_signal_connect(app.browse_event, "button-release-event", G_CALLBACK(on_browse_release), &app);
    g_signal_connect_after(app.browse_event, "draw",           G_CALLBACK(on_rubber_draw),    &app);

    app.content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(app.content_box), 14);
    gtk_container_add(GTK_CONTAINER(app.browse_event), app.content_box);
    gtk_container_add(GTK_CONTAINER(app.browse_scroll), app.browse_event);

    GtkWidget *hdr_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(hdr_sc), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(hdr_sc), FALSE);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(hdr_sc), TRUE);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(hdr_sc), 120);
    gtk_container_add(GTK_CONTAINER(hdr_sc), hdr);
    gtk_box_pack_start(GTK_BOX(app.browse_box), hdr_sc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.browse_box), app.browse_scroll, TRUE, TRUE, 0);
    gtk_stack_add_named(GTK_STACK(app.right_stack), app.browse_box, "browse");

    /* ---- PAGE 2: FULL MEDIA VIEWER ---- */
    app.viewer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    app.viewer_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.viewer_hdr), "hg-viewer-bar");

    GtkWidget *vb_back = gtk_button_new_from_icon_name("go-previous-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(vb_back), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(vb_back, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vb_back), "hg-icon-btn");
    g_signal_connect(vb_back, "clicked", G_CALLBACK(on_back_viewer_btn), &app);

    app.lbl_view_title = gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(app.lbl_view_title), PANGO_ELLIPSIZE_MIDDLE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_view_title), "hg-title");

    app.btn_view_fav = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(app.btn_view_fav), GTK_RELIEF_NONE);
    app.img_view_fav = gtk_image_new_from_icon_name("non-starred-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(app.img_view_fav), 18);
    gtk_button_set_image(GTK_BUTTON(app.btn_view_fav), app.img_view_fav);
    gtk_widget_set_size_request(app.btn_view_fav, 34, 34);
    gtk_widget_set_can_focus(app.btn_view_fav, FALSE);
    gtk_widget_set_tooltip_text(app.btn_view_fav, "Favorite");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_view_fav), "hg-icon-btn");
    g_signal_connect(app.btn_view_fav, "clicked", G_CALLBACK(on_view_fav_btn), &app);

    app.btn_view_rot = gtk_button_new_from_icon_name("object-rotate-right-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(app.btn_view_rot), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_view_rot, FALSE);
    gtk_widget_set_tooltip_text(app.btn_view_rot, "Rotate");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_view_rot), "hg-icon-btn");
    g_signal_connect(app.btn_view_rot, "clicked", G_CALLBACK(on_view_rot_btn), &app);

    GtkWidget *vb_cp = gtk_button_new_from_icon_name("edit-copy-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(vb_cp), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(vb_cp, FALSE);
    gtk_widget_set_tooltip_text(vb_cp, "Copy to Clipboard");
    gtk_style_context_add_class(gtk_widget_get_style_context(vb_cp), "hg-icon-btn");
    g_signal_connect(vb_cp, "clicked", G_CALLBACK(on_view_copy_btn), &app);

    GtkWidget *vb_dir = gtk_button_new_from_icon_name("folder-open-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(vb_dir), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(vb_dir, FALSE);
    gtk_widget_set_tooltip_text(vb_dir, "Open in Folder");
    gtk_style_context_add_class(gtk_widget_get_style_context(vb_dir), "hg-icon-btn");
    g_signal_connect(vb_dir, "clicked", G_CALLBACK(on_view_folder_btn), &app);

    GtkWidget *vb_del = gtk_button_new_from_icon_name("user-trash-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(vb_del), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(vb_del, FALSE);
    gtk_widget_set_tooltip_text(vb_del, "Move to Recycle Bin");
    gtk_style_context_add_class(gtk_widget_get_style_context(vb_del), "hg-icon-btn");
    g_signal_connect(vb_del, "clicked", G_CALLBACK(on_view_del_btn), &app);

    app.btn_view_info = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(app.btn_view_info), GTK_RELIEF_NONE);
    GtkWidget *ilbl = gtk_label_new("i");
    gtk_widget_set_halign(ilbl, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(ilbl, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(ilbl), "hg-info-circle");
    gtk_container_add(GTK_CONTAINER(app.btn_view_info), ilbl);
    gtk_widget_set_size_request(app.btn_view_info, 34, 34);
    gtk_widget_set_can_focus(app.btn_view_info, FALSE);
    gtk_widget_set_tooltip_text(app.btn_view_info, "File Info (i)");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_view_info), "hg-icon-btn");
    g_signal_connect(app.btn_view_info, "clicked", G_CALLBACK(on_view_info_btn), &app);

    gtk_box_pack_start(GTK_BOX(app.viewer_hdr), vb_back, FALSE, FALSE, 0);
    gtk_box_set_center_widget(GTK_BOX(app.viewer_hdr), app.lbl_view_title);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), app.btn_view_info, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), vb_del, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), vb_dir, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), vb_cp,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), app.btn_view_rot, FALSE, FALSE, 0);
    app.btn_view_edit = gtk_button_new_with_label("Edit");
    gtk_widget_set_can_focus(app.btn_view_edit, FALSE);
    gtk_widget_set_tooltip_text(app.btn_view_edit, "Pro Photo Editor (Crop, Filters, Adjust, Draw, Text)");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_view_edit), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_view_edit), "hg-pill-active");
    g_signal_connect(app.btn_view_edit, "clicked", G_CALLBACK(on_view_edit_btn), &app);

    app.btn_view_ocr = gtk_button_new_with_label("OCR");
    gtk_widget_set_can_focus(app.btn_view_ocr, FALSE);
    gtk_widget_set_tooltip_text(app.btn_view_ocr, "Extract & Copy Text from Image");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_view_ocr), "hg-pill-btn");
    g_signal_connect(app.btn_view_ocr, "clicked", G_CALLBACK(on_view_ocr_btn), &app);

    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), app.btn_view_fav,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), app.btn_view_ocr,  FALSE, FALSE, 2);
    gtk_box_pack_end(GTK_BOX(app.viewer_hdr), app.btn_view_edit, FALSE, FALSE, 2);

    app.viewer_mode_stack = gtk_stack_new();
    gtk_stack_set_homogeneous(GTK_STACK(app.viewer_mode_stack), FALSE);

    app.viewer_overlay = gtk_overlay_new();
    app.view_image_area = gtk_drawing_area_new();
    gtk_widget_add_events(app.view_image_area, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(app.view_image_area, "draw",         G_CALLBACK(on_view_canvas_draw), &app);
    g_signal_connect(app.view_image_area, "scroll-event", G_CALLBACK(on_view_scroll),      &app);
    gtk_container_add(GTK_CONTAINER(app.viewer_overlay), app.view_image_area);

    GtkWidget *btn_prev = gtk_button_new_with_label("‹");
    gtk_widget_set_can_focus(btn_prev, FALSE);
    gtk_widget_set_halign(btn_prev, GTK_ALIGN_START);
    gtk_widget_set_valign(btn_prev, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(btn_prev, 14);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_prev), "hg-nav-arrow");
    g_signal_connect(btn_prev, "clicked", G_CALLBACK(on_view_prev), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.viewer_overlay), btn_prev);

    GtkWidget *btn_next = gtk_button_new_with_label("›");
    gtk_widget_set_can_focus(btn_next, FALSE);
    gtk_widget_set_halign(btn_next, GTK_ALIGN_END);
    gtk_widget_set_valign(btn_next, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_end(btn_next, 14);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_next), "hg-nav-arrow");
    g_signal_connect(btn_next, "clicked", G_CALLBACK(on_view_next), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.viewer_overlay), btn_next);
    gtk_stack_add_named(GTK_STACK(app.viewer_mode_stack), app.viewer_overlay, "photo");

    GtkWidget *vp_ui = hg_video_build_ui(&app);
    gtk_stack_add_named(GTK_STACK(app.viewer_mode_stack), vp_ui, "video");

    app.filmstrip_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app.filmstrip_sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_widget_set_size_request(app.filmstrip_sc, -1, 72);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.filmstrip_sc), "hg-filmstrip");
    app.filmstrip_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(app.filmstrip_box, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(app.filmstrip_sc), app.filmstrip_box);

    gtk_box_pack_start(GTK_BOX(app.viewer_box), app.viewer_hdr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.viewer_box), app.viewer_mode_stack, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.viewer_box), app.filmstrip_sc, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(app.right_stack), app.viewer_box, "viewer");
    GtkWidget *ed_page = hg_editor_build_ui(&app);
    gtk_stack_add_named(GTK_STACK(app.right_stack), ed_page, "editor");

    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.left_spacer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.right_stack, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(app.overlay), app.main_hbox);

    app.drawer_scrim = gtk_event_box_new();
    gtk_widget_add_events(app.drawer_scrim, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_no_show_all(app.drawer_scrim, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.drawer_scrim), "hg-scrim");
    g_signal_connect(app.drawer_scrim, "button-press-event", G_CALLBACK(on_scrim_press), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.drawer_scrim);

    /* Responsive Left Sidebar (Private Vault hidden inside Settings!) */
    app.sidebar_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(app.sidebar_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(app.sidebar_revealer), 200);
    gtk_revealer_set_reveal_child(GTK_REVEALER(app.sidebar_revealer), FALSE);
    gtk_widget_set_halign(app.sidebar_revealer, GTK_ALIGN_START);
    gtk_widget_set_valign(app.sidebar_revealer, GTK_ALIGN_FILL);
    gtk_widget_set_no_show_all(app.sidebar_revealer, TRUE);
    g_signal_connect(app.sidebar_revealer, "notify::child-revealed", G_CALLBACK(on_revealer_done), &app);

    app.sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_size_request(app.sidebar_box, SIDEBAR_W, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.sidebar_box), "hg-sidebar");

    GtkWidget *sb_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *sb_ttl = gtk_label_new("Gallery");
    gtk_label_set_xalign(GTK_LABEL(sb_ttl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(sb_ttl), "hg-title");
    app.btn_drawer_close = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
    gtk_button_set_relief(GTK_BUTTON(app.btn_drawer_close), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_drawer_close, FALSE);
    gtk_widget_set_no_show_all(app.btn_drawer_close, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_drawer_close), "hg-icon-btn");
    g_signal_connect(app.btn_drawer_close, "clicked", G_CALLBACK(on_drawer_close_btn), &app);
    gtk_box_pack_start(GTK_BOX(sb_top), sb_ttl, TRUE, TRUE, 4);
    gtk_box_pack_end(GTK_BOX(sb_top), app.btn_drawer_close, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(app.sidebar_box), sb_top, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_PICTURES, "image-x-generic-symbolic",      "Pictures"),  FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_ALBUMS,   "folder-pictures-symbolic",      "Albums"),    FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_VIDEOS,   "video-x-generic-symbolic",      "Videos"),    FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_FAVS,     "starred-symbolic",              "Favorites"), FALSE, FALSE, 1);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), make_nav_btn(&app, NAV_RECENT,   "document-open-recent-symbolic", "Recent"),    FALSE, FALSE, 1);

    GtkWidget *sb_bot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(sb_bot), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(sb_bot), make_nav_btn(&app, NAV_TRASH, "user-trash-symbolic", "Recycle Bin"), FALSE, FALSE, 1);
    GtkWidget *btn_set_sb = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn_set_sb), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn_set_sb, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_set_sb), "hg-nav-btn");
    GtkWidget *shb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(shb), gtk_image_new_from_icon_name("emblem-system-symbolic", GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
    GtkWidget *slb = gtk_label_new("Settings");
    gtk_label_set_xalign(GTK_LABEL(slb), 0.0f);
    gtk_box_pack_start(GTK_BOX(shb), slb, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(btn_set_sb), shb);
    g_signal_connect(btn_set_sb, "clicked", G_CALLBACK(on_settings_clicked), &app);
    gtk_box_pack_start(GTK_BOX(sb_bot), btn_set_sb, FALSE, FALSE, 1);
    gtk_box_pack_end(GTK_BOX(app.sidebar_box), sb_bot, FALSE, FALSE, 0);

    gtk_widget_show_all(app.sidebar_box);
    gtk_container_add(GTK_CONTAINER(app.sidebar_revealer), app.sidebar_box);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.sidebar_revealer);

    gtk_container_add(GTK_CONTAINER(app.win), app.overlay);

    ui_apply_css(&app);
    gtk_widget_show_all(app.win);
    gtk_widget_hide(app.hdr_sel_box);

    if (ask_first_time_permission(&app)) {
        while (gtk_events_pending()) gtk_main_iteration_do(FALSE);
        ui_navigate(&app, NAV_PICTURES);
        gtk_widget_queue_draw(app.win);
    }
    gtk_window_set_focus(GTK_WINDOW(app.win), NULL);
    g_idle_add(on_clear_initial_focus, &app);

    if (argc > 1 && argv[1][0]) {
        const char *arg_raw = argv[1];
        char path_buf[1024] = "";
        if (strncmp(arg_raw, "file://", 7) == 0) {
            gchar *dec = g_filename_from_uri(arg_raw, NULL, NULL);
            if (dec) { snprintf(path_buf, sizeof(path_buf), "%.1023s", dec); g_free(dec); }
        } else {
            snprintf(path_buf, sizeof(path_buf), "%.1023s", arg_raw);
        }
        if (path_buf[0] && access(path_buf, R_OK) == 0) {
            char *abs_p = realpath(path_buf, NULL);
            if (abs_p) {
                if (hg_is_video_ext(abs_p)) ui_navigate(&app, NAV_VIDEOS);
                int found = -1;
                for (int f = 0; f < app.filtered_count; f++) {
                    if (strcmp(app.items[app.filtered[f]].fullpath, abs_p) == 0) { found = f; break; }
                }
                if (found < 0 && app.item_count < HG_MAX_ITEMS) {
                    struct stat st;
                    if (stat(abs_p, &st) == 0) {
                        int idx = app.item_count++;
                        MediaItem *mi = &app.items[idx];
                        memset(mi, 0, sizeof(*mi));
                        const char *sl = strrchr(abs_p, '/');
                        snprintf(mi->filename, sizeof(mi->filename), "%.255s", sl ? (sl + 1) : abs_p);
                        snprintf(mi->fullpath, sizeof(mi->fullpath), "%.1023s", abs_p);
                        if (sl) {
                            size_t dl = (size_t)(sl - abs_p);
                            if (dl >= sizeof(mi->dirpath)) dl = sizeof(mi->dirpath) - 1;
                            memcpy(mi->dirpath, abs_p, dl); mi->dirpath[dl] = '\0';
                        }
                        mi->kind  = hg_is_video_ext(abs_p) ? MEDIA_VIDEO : MEDIA_IMAGE;
                        mi->mtime = st.st_mtime;
                        mi->size  = st.st_size;
                        app.filtered[app.filtered_count] = idx;
                        found = app.filtered_count++;
                    }
                }
                if (found >= 0) ui_open_viewer(&app, found);
                free(abs_p);
            }
        }
    }

    g_timeout_add(700, on_theme_poll, &app);
    gtk_main();
    hg_video_stop(&app);
    return 0;
}
