#include "hikmah-recorder.h"

static void ui_apply_css(RecApp *app);
static void ui_rebuild_list(RecApp *app);
static void ui_rebuild_pins(RecApp *app);
static void ui_sync_controls(RecApp *app);
static void ui_update_play_progress(RecApp *app);
static void ui_open_save_dialog(RecApp *app);
static void ui_switch_to_record(RecApp *app);
static void ui_switch_to_player(RecApp *app, int idx, bool auto_play);

static void on_sigusr1(int sig) { (void)sig; g_reload_sys = 1; }

/* ==================== THEME & CSS ==================== */
static void ui_apply_css(RecApp *app) {
    bool dk = app->sys_dark;
    const char *bg      = dk ? "#131417" : "#f5f6f8";
    const char *panel   = dk ? "#1b1d22" : "#ffffff";
    const char *card    = dk ? "#23262d" : "#ffffff";
    const char *card_hv = dk ? "#2d313b" : "#eef1f6";
    const char *fg      = dk ? "#f3f4f6" : "#15171c";
    const char *sub     = dk ? "#9aa0ae" : "#646975";
    const char *bdr     = dk ? "#2d3039" : "#e1e4eb";
    const char *menu_bg = dk ? "#24272f" : "#ffffff";
    const char *accent  = app->accent_hex[0] ? app->accent_hex : HR_DEFAULT_ACCENT;

    gchar *css = g_strdup_printf(
        "#hr-win { background-color: %s; color: %s; }\n"
        ".hr-sidebar { background-color: %s; border-right: 1px solid %s; }\n"
        ".hr-title { font-size: 19px; font-weight: 700; color: %s; }\n"
        ".hr-sub { font-size: 12px; color: %s; }\n"
        ".hr-timer { font-size: 40px; font-weight: 700; font-family: monospace; color: %s; }\n"
        ".hr-fname { font-size: 13px; color: %s; }\n"
        ".hr-card { background-color: %s; border: 1px solid %s; border-radius: 14px; padding: 10px 12px; margin: 3px 2px; transition: background-color 140ms ease; }\n"
        ".hr-card:hover { background-color: %s; }\n"
        ".hr-card-sel { border: 1.5px solid #e53935; background-color: %s; }\n"
        ".hr-card-title { font-size: 13px; font-weight: 600; color: %s; }\n"
        ".hr-dur-pill { background-color: rgba(229,57,53,0.16); color: #ff5c63; border-radius: 999px; padding: 3px 9px; font-size: 11px; font-weight: 700; }\n"
        ".hr-dur-pill-play { background-color: rgba(46,204,113,0.18); color: #2ecc71; border-radius: 999px; padding: 3px 9px; font-size: 11px; font-weight: 700; }\n"
        ".hr-rec-btn { background-color: #e53935; background-image: none; color: #ffffff; border: none; border-radius: 999px; min-width: 66px; min-height: 66px; font-size: 22px; font-weight: 700; box-shadow: 0 5px 16px rgba(229,57,53,0.45); transition: background-color 140ms ease; }\n"
        ".hr-rec-btn:hover { background-color: #f44336; }\n"
        ".hr-rec-btn:active { background-color: #c62828; }\n"
        ".hr-circle-btn { background-color: %s; background-image: none; color: %s; border: 1px solid %s; border-radius: 999px; min-width: 48px; min-height: 48px; font-size: 13px; font-weight: 700; padding: 0 6px; }\n"
        ".hr-circle-btn:hover { background-color: %s; border-color: %s; }\n"
        ".hr-circle-btn:disabled { opacity: 0.35; }\n"
        ".hr-icon-btn { background-color: transparent; background-image: none; color: %s; border: none; border-radius: 999px; min-width: 36px; min-height: 36px; padding: 0; }\n"
        ".hr-icon-btn:hover { background-color: rgba(128,128,128,0.22); }\n"
        ".hr-new-rec-btn { background-color: rgba(229,57,53,0.14); background-image: none; color: #ff5c63; border: 1px solid rgba(229,57,53,0.42); border-radius: 999px; padding: 6px 16px; font-size: 12.5px; font-weight: 700; }\n"
        ".hr-new-rec-btn:hover { background-color: #e53935; color: #ffffff; border-color: #e53935; }\n"
        ".hr-new-plus { background-color: #e53935; color: #ffffff; border-radius: 999px; min-width: 20px; min-height: 20px; font-size: 14px; font-weight: 800; }\n"
        ".hr-pin-chip { background-color: rgba(255,193,7,0.16); background-image: none; color: #f5b400; border: 1px solid rgba(255,193,7,0.35); border-radius: 999px; padding: 3px 10px; font-size: 11px; font-weight: 700; }\n"
        ".hr-pin-chip:hover { background-color: rgba(255,193,7,0.28); }\n"
        ".hr-search { background-color: %s; color: %s; border: 1px solid %s; border-radius: 999px; padding: 5px 12px; }\n"
        "scale.hr-seek { padding: 6px 0; }\n"
        "scale.hr-seek trough { min-height: 4px; border-radius: 999px; background-color: %s; }\n"
        "scale.hr-seek highlight { min-height: 4px; border-radius: 999px; background-color: #e53935; }\n"
        "scale.hr-seek slider { min-width: 14px; min-height: 14px; margin: -5px 0; border-radius: 999px; background-color: #ffffff; border: 1.5px solid #e53935; box-shadow: 0 1px 4px rgba(0,0,0,0.4); }\n"
        "menu { background-color: %s; color: %s; border: 1px solid %s; border-radius: 8px; padding: 6px 0; min-width: 175px; }\n"
        "menu > menuitem { padding: 7px 18px; color: %s; font-size: 13px; }\n"
        "menu > menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "menu > separator { background-color: %s; min-height: 1px; margin: 4px 0; }\n",
        bg, fg,
        panel, bdr,
        fg, sub, fg, sub,
        card, bdr, card_hv, card_hv, fg,
        card, fg, bdr, card_hv, accent,
        fg,
        bg, fg, bdr,
        bdr,
        menu_bg, fg, bdr, fg, accent, bdr
    );

    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 6);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
    if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
}

static void set_timer_markup(GtkWidget *lbl, double sec) {
    char raw[32];
    hr_fmt_mmsscc(sec, raw, sizeof(raw));
    int first_nz = 0;
    while (raw[first_nz] && (raw[first_nz] == '0' || raw[first_nz] == ':')) first_nz++;
    if (raw[first_nz] == '.') first_nz = (first_nz > 0) ? (first_nz - 1) : 0;

    if (first_nz > 0) {
        char prefix[32] = "", rest[32] = "", mk[128];
        snprintf(prefix, sizeof(prefix), "%.*s", first_nz, raw);
        snprintf(rest, sizeof(rest), "%s", raw + first_nz);
        snprintf(mk, sizeof(mk), "<span alpha=\"38%%\">%s</span>%s", prefix, rest);
        gtk_label_set_markup(GTK_LABEL(lbl), mk);
    } else {
        gtk_label_set_text(GTK_LABEL(lbl), raw);
    }
}

/* ==================== 60 FPS SMOOTH CAIRO WAVEFORM ==================== */
static gboolean on_wave_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    RecApp *app = (RecApp *)data;
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    if (w <= 16 || h <= 16) return FALSE;

    bool dk = app->sys_dark;
    cairo_save(cr);

    double r = 16.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, w - r, r, r, -M_PI / 2, 0);
    cairo_arc(cr, w - r, h - r, r, 0, M_PI / 2);
    cairo_arc(cr, r, h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, r, r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
    if (dk) cairo_set_source_rgba(cr, 0.145, 0.155, 0.185, 1.0);
    else    cairo_set_source_rgba(cr, 0.96, 0.94, 0.94, 1.0);
    cairo_fill_preserve(cr);
    if (dk) cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.06);
    else    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.06);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    cairo_new_sub_path(cr);
    cairo_arc(cr, w - r, r, r, -M_PI / 2, 0);
    cairo_arc(cr, w - r, h - r, r, 0, M_PI / 2);
    cairo_arc(cr, r, h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, r, r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
    cairo_clip(cr);

    double ruler_y = 22.0;
    double pad_x = 18.0;
    double usable_w = w - pad_x * 2.0;
    double total_t = (app->view_mode == VIEW_PLAYER)
        ? (app->play_dur > 0.1 ? app->play_dur : 1.0)
        : (app->rec_elapsed > 6.0 ? app->rec_elapsed : 6.0);

    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 10.0);
    for (int t = 0; t <= 5; t++) {
        double tx = pad_x + (usable_w * t) / 5.0;
        double sec_val = (total_t * t) / 5.0;
        char tlbl[16];
        hr_fmt_mmss(sec_val, tlbl, sizeof(tlbl));
        if (dk) cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.30);
        else    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.38);
        cairo_move_to(cr, tx - (t == 5 ? 24 : 12), 15.0);
        cairo_show_text(cr, tlbl);
        cairo_set_line_width(cr, 1.0);
        cairo_move_to(cr, tx, ruler_y);
        cairo_line_to(cr, tx, ruler_y + 5.0);
        cairo_stroke(cr);
    }

    double mid_y = ruler_y + (h - ruler_y) * 0.50;
    if (dk) cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.07);
    else    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.07);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, pad_x, mid_y);
    cairo_line_to(cr, w - pad_x, mid_y);
    cairo_stroke(cr);

    float bars[WAVE_BARS];
    int head = 0;
    double sp = 0.0;
    pthread_mutex_lock(&app->mtx);
    memcpy(bars, app->wave_disp, sizeof(bars));
    head = app->wave_head;
    sp = app->scroll_phase;
    pthread_mutex_unlock(&app->mtx);

    double step = usable_w / (double)WAVE_BARS;
    double bar_w = step * 0.50;
    if (bar_w < 2.2) bar_w = 2.2;
    if (bar_w > 5.0) bar_w = 5.0;
    double max_half = (h - ruler_y) * 0.40;

    double progress = 0.0;
    if (app->view_mode == VIEW_PLAYER && app->play_dur > 0.05) {
        progress = app->play_pos / app->play_dur;
        if (progress < 0.0) progress = 0.0;
        if (progress > 1.0) progress = 1.0;
    }

    double sub_shift = (app->is_recording && !app->rec_paused) ? (sp * step) : 0.0;

    for (int i = 0; i < WAVE_BARS; i++) {
        int idx = (app->view_mode == VIEW_RECORD) ? ((head + i) % WAVE_BARS) : i;
        double amp = bars[idx];
        double bh = amp * max_half;
        if (bh < 3.0) bh = 3.0;
        double x = pad_x + i * step - sub_shift + (step - bar_w) * 0.5;
        if (x < pad_x - bar_w || x > w - pad_x) continue;

        double frac = (double)i / (double)WAVE_BARS;
        if (app->view_mode == VIEW_RECORD) {
            if (app->is_recording) {
                double alpha = 0.38 + 0.60 * frac;
                cairo_set_source_rgba(cr, 0.90, 0.23, 0.24, alpha);
            } else {
                if (dk) cairo_set_source_rgba(cr, 0.72, 0.75, 0.82, 0.24);
                else    cairo_set_source_rgba(cr, 0.30, 0.30, 0.35, 0.22);
            }
        } else {
            if (frac <= progress) {
                cairo_set_source_rgba(cr, 0.90, 0.23, 0.24, 0.95);
            } else {
                if (dk) cairo_set_source_rgba(cr, 0.72, 0.75, 0.82, 0.38);
                else    cairo_set_source_rgba(cr, 0.28, 0.26, 0.26, 0.35);
            }
        }

        double br = bar_w * 0.5;
        double y0 = mid_y - bh;
        double bh2 = bh * 2.0;
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + br, y0 + br, br, M_PI, 2 * M_PI);
        cairo_arc(cr, x + br, y0 + bh2 - br, br, 0, M_PI);
        cairo_close_path(cr);
        cairo_fill(cr);
    }

    if (app->view_mode == VIEW_PLAYER) {
        double px = pad_x + progress * usable_w;
        cairo_set_source_rgba(cr, 0.95, 0.24, 0.25, 0.95);
        cairo_set_line_width(cr, 2.0);
        cairo_move_to(cr, px, ruler_y + 4);
        cairo_line_to(cr, px, h - 10);
        cairo_stroke(cr);
        cairo_arc(cr, px, ruler_y + 4, 4.0, 0, 2 * M_PI);
        cairo_fill(cr);
    }

    if (total_t > 0.05) {
        for (int p = 0; p < app->pin_count; p++) {
            double pf = app->pins[p] / total_t;
            if (pf >= 0.0 && pf <= 1.0) {
                double px = pad_x + pf * usable_w;
                cairo_set_source_rgb(cr, 0.96, 0.74, 0.05);
                cairo_set_line_width(cr, 1.5);
                cairo_move_to(cr, px, ruler_y + 8);
                cairo_line_to(cr, px, h - 12);
                cairo_stroke(cr);
                cairo_arc(cr, px, h - 12, 3.5, 0, 2 * M_PI);
                cairo_fill(cr);
            }
        }
    }

    cairo_restore(cr);
    return FALSE;
}

static gboolean on_wave_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    RecApp *app = (RecApp *)data;
    if (ev->button == 3 && app->is_recording) {
        ui_open_save_dialog(app);
        return TRUE;
    }
    if (ev->button == 1 && app->view_mode == VIEW_PLAYER && app->play_dur > 0.05) {
        int aw = gtk_widget_get_allocated_width(w);
        double pad_x = 18.0;
        double usable = aw - pad_x * 2.0;
        if (usable > 10.0) {
            double frac = (ev->x - pad_x) / usable;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            hr_play_seek(app, frac * app->play_dur);
            ui_update_play_progress(app);
            gtk_widget_queue_draw(app->wave_area);
        }
        return TRUE;
    }
    return FALSE;
}

/* ==================== DIALOGS: SAVE, RENAME, DETAILS, SETTINGS ==================== */
static void ui_open_save_dialog(RecApp *app) {
    if (!app->is_recording) return;
    hr_rec_stop_and_join(app);

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Save Recording", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Discard", GTK_RESPONSE_REJECT,
        "Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 390, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *lbl = gtk_label_new("Recording name (saved in ~/Recordings):");
    gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);

    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(entry), app->default_rec_name);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);

    gtk_box_pack_start(GTK_BOX(vb), lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);
    gtk_widget_grab_focus(entry);

    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    char chosen[256] = "";
    if (resp == GTK_RESPONSE_ACCEPT) {
        snprintf(chosen, sizeof(chosen), "%.255s", gtk_entry_get_text(GTK_ENTRY(entry)));
    }
    gtk_widget_destroy(dlg);

    if (resp == GTK_RESPONSE_ACCEPT) {
        char final_path[1024] = "";
        if (hr_rec_finalize_save(app, chosen, final_path, sizeof(final_path))) {
            hr_scan_recordings(app);
            int found = -1;
            for (int i = 0; i < app->rec_count; i++) {
                if (strcmp(app->recs[i].fullpath, final_path) == 0) { found = i; break; }
            }
            ui_rebuild_list(app);
            if (found >= 0) ui_switch_to_player(app, found, false);
            else ui_switch_to_record(app);
            return;
        }
    }
    hr_rec_discard(app);
    ui_switch_to_record(app);
}

static void ui_open_rename_dialog(RecApp *app, int idx) {
    if (idx < 0 || idx >= app->rec_count) return;
    char base[256];
    snprintf(base, sizeof(base), "%s", app->recs[idx].filename);
    size_t len = strlen(base);
    if (len >= 4 && strcasecmp(base + len - 4, ".wav") == 0) base[len - 4] = '\0';

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Rename Recording", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL, "Rename", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 360, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);
    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(en), base);
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);
    gtk_editable_select_region(GTK_EDITABLE(en), 0, -1);

    gtk_box_pack_start(GTK_BOX(vb), gtk_label_new("New recording name:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);
    gtk_widget_grab_focus(en);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *nn = gtk_entry_get_text(GTK_ENTRY(en));
        if (nn && nn[0]) {
            if (!hr_rename_recording(app, idx, nn)) {
                GtkWidget *err = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
                    GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "Could not rename (name already exists or invalid).");
                gtk_dialog_run(GTK_DIALOG(err));
                gtk_widget_destroy(err);
            } else {
                ui_rebuild_list(app);
                ui_sync_controls(app);
            }
        }
    }
    gtk_widget_destroy(dlg);
}

static void ui_open_details_dialog(RecApp *app, int idx) {
    if (idx < 0 || idx >= app->rec_count) return;
    RecItem *it = &app->recs[idx];
    char dur[32], tbuf[64] = "";
    hr_fmt_mmss(it->duration_sec, dur, sizeof(dur));
    struct tm tmv;
    if (localtime_r(&it->mtime, &tmv)) strftime(tbuf, sizeof(tbuf), "%d %b %Y, %I:%M %p", &tmv);

    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Name: %s\nDuration: %s\nSample Rate: %u Hz (Mono)\nSize: %.1f KB\nDate: %s\nLocation: %s",
        it->filename, dur, it->sample_rate, (double)it->size / 1024.0, tbuf, it->fullpath);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void on_settings_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    RecApp *app = (RecApp *)data;

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Voice Recorder Settings", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Close", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 390, -1);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 16);

    GtkWidget *ql = gtk_label_new("Recording quality (Mono)");
    gtk_label_set_xalign(GTK_LABEL(ql), 0.0f);
    GtkWidget *combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Low — 16 kHz (Small file)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Medium — 22 kHz (Balanced)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "High — 48 kHz (Clear voice)");
    gtk_combo_box_set_active(GTK_COMBO_BOX_TEXT(combo), app->quality_idx);

    GtkWidget *sw_noise = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw_noise), app->noise_block ? TRUE : FALSE);
    GtkWidget *r_noise = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *l_noise = gtk_label_new("Extra noise block (Filter fan & hum)");
    gtk_label_set_xalign(GTK_LABEL(l_noise), 0.0f);
    gtk_box_pack_start(GTK_BOX(r_noise), l_noise, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r_noise), sw_noise, FALSE, FALSE, 0);

    GtkWidget *sw_cont = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(sw_cont), app->play_continuous ? TRUE : FALSE);
    GtkWidget *r_cont = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *l_cont = gtk_label_new("Play continuously");
    gtk_label_set_xalign(GTK_LABEL(l_cont), 0.0f);
    gtk_box_pack_start(GTK_BOX(r_cont), l_cont, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r_cont), sw_cont, FALSE, FALSE, 0);

    char sinfo[720];
    snprintf(sinfo, sizeof(sinfo), "Save folder: %s", app->rec_dir);
    GtkWidget *l_dir = gtk_label_new(sinfo);
    gtk_label_set_xalign(GTK_LABEL(l_dir), 0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(l_dir), TRUE);

    GtkWidget *l_ab = gtk_label_new("Voice Recorder v" HR_VER " — Hikmah OS 2.0 (Cobra Golem Tech)");
    gtk_label_set_xalign(GTK_LABEL(l_ab), 0.0f);

    gtk_box_pack_start(GTK_BOX(vb), ql, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), r_noise, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), r_cont, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(vb), l_dir, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), l_ab, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    gtk_dialog_run(GTK_DIALOG(dlg));
    int nq = gtk_combo_box_get_active(GTK_COMBO_BOX(combo));
    if (nq >= 0 && nq <= 2) app->quality_idx = nq;
    app->noise_block     = gtk_switch_get_active(GTK_SWITCH(sw_noise)) ? true : false;
    app->play_continuous = gtk_switch_get_active(GTK_SWITCH(sw_cont)) ? true : false;
    hr_save_prefs(app);
    gtk_widget_destroy(dlg);
}

/* ==================== RECORDING CARD RIGHT-CLICK MENU ==================== */
static void on_ctx_play(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    ui_switch_to_player(app, idx, true);
}
static void on_ctx_rename(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    ui_open_rename_dialog(app, idx);
}
static void on_ctx_copy(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    if (idx >= 0 && idx < app->rec_count) {
        hr_copy_file_to_clipboard(app, app->recs[idx].fullpath);
        gtk_label_set_text(GTK_LABEL(app->lbl_subtitle), "Copied file to clipboard!");
    }
}
static void on_ctx_open_folder(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    if (idx >= 0 && idx < app->rec_count) hr_open_in_folder(app, app->recs[idx].fullpath);
}
static void on_ctx_share(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    if (idx >= 0 && idx < app->rec_count) {
        hr_copy_file_to_clipboard(app, app->recs[idx].fullpath);
        gtk_label_set_text(GTK_LABEL(app->lbl_subtitle), "Ready to share — file copied to clipboard!");
    }
}
static void on_ctx_details(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    ui_open_details_dialog(app, idx);
}
static void on_ctx_delete(GtkMenuItem *mi, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "idx"));
    if (idx < 0 || idx >= app->rec_count) return;
    GtkWidget *cf = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO, "Delete \"%s\" permanently?", app->recs[idx].filename);
    gint r = gtk_dialog_run(GTK_DIALOG(cf));
    gtk_widget_destroy(cf);
    if (r == GTK_RESPONSE_YES) {
        hr_delete_recording(app, idx);
        ui_rebuild_list(app);
        if (app->selected_idx < 0) ui_switch_to_record(app);
        else ui_sync_controls(app);
    }
}

static GtkWidget *add_ctx_item(GtkWidget *menu, const char *lbl, int idx, GCallback cb, RecApp *app) {
    GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
    g_object_set_data(G_OBJECT(mi), "idx", GINT_TO_POINTER(idx));
    g_signal_connect(mi, "activate", cb, app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static void show_rec_context_menu(RecApp *app, int idx, GdkEventButton *ev) {
    GtkWidget *menu = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(menu), FALSE);
    add_ctx_item(menu, "Play",           idx, G_CALLBACK(on_ctx_play),        app);
    add_ctx_item(menu, "Rename...",      idx, G_CALLBACK(on_ctx_rename),      app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    add_ctx_item(menu, "Copy",           idx, G_CALLBACK(on_ctx_copy),        app);
    add_ctx_item(menu, "Share (Copy)",   idx, G_CALLBACK(on_ctx_share),       app);
    add_ctx_item(menu, "Open in Folder", idx, G_CALLBACK(on_ctx_open_folder), app);
    add_ctx_item(menu, "Details",        idx, G_CALLBACK(on_ctx_details),     app);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    add_ctx_item(menu, "Delete",         idx, G_CALLBACK(on_ctx_delete),      app);
    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)ev);
}

static gboolean on_card_button_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    RecApp *app = (RecApp *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "idx"));
    if (idx < 0 || idx >= app->rec_count) return FALSE;
    if (ev->button == 3) {
        show_rec_context_menu(app, idx, ev);
        return TRUE;
    }
    if (ev->button == 1 && ev->type == GDK_BUTTON_PRESS) {
        if (app->is_recording) return TRUE;
        if (!app->is_wide) gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), FALSE);
        ui_switch_to_player(app, idx, true);
        return TRUE;
    }
    return FALSE;
}

/* ==================== LIST & PINS BUILDERS ==================== */
static void ui_rebuild_list(RecApp *app) {
    if (app->lbl_rec_count) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%d recording%s", app->rec_count, app->rec_count == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(app->lbl_rec_count), buf);
    }
    if (!app->rec_list_box) return;

    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->rec_list_box));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    const char *q = app->search_entry ? gtk_entry_get_text(GTK_ENTRY(app->search_entry)) : "";
    int shown = 0;

    for (int i = 0; i < app->rec_count; i++) {
        if (q && q[0] && strcasestr(app->recs[i].filename, q) == NULL) continue;
        shown++;

        GtkWidget *evb = gtk_event_box_new();
        gtk_widget_add_events(evb, GDK_BUTTON_PRESS_MASK);
        g_object_set_data(G_OBJECT(evb), "idx", GINT_TO_POINTER(i));
        g_signal_connect(evb, "button-press-event", G_CALLBACK(on_card_button_press), app);

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "hr-card");
        if (app->view_mode == VIEW_PLAYER && i == app->selected_idx) {
            gtk_style_context_add_class(gtk_widget_get_style_context(card), "hr-card-sel");
        }

        GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
        char tbuf[64] = "";
        struct tm tmv;
        if (localtime_r(&app->recs[i].mtime, &tmv)) strftime(tbuf, sizeof(tbuf), "%d %b, %I:%M %p", &tmv);
        GtkWidget *lm = gtk_label_new(tbuf);
        gtk_label_set_xalign(GTK_LABEL(lm), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(lm), "hr-sub");

        char disp[256];
        snprintf(disp, sizeof(disp), "%s", app->recs[i].filename);
        size_t dl = strlen(disp);
        if (dl >= 4 && strcasecmp(disp + dl - 4, ".wav") == 0) disp[dl - 4] = '\0';
        GtkWidget *ln = gtk_label_new(disp);
        gtk_label_set_xalign(GTK_LABEL(ln), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(ln), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(ln), "hr-card-title");

        gtk_box_pack_start(GTK_BOX(vb), lm, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(vb), ln, FALSE, FALSE, 0);

        char dbuf[32], plbl[48];
        hr_fmt_mmss(app->recs[i].duration_sec, dbuf, sizeof(dbuf));
        bool active_play = (app->is_playing && !app->play_paused && app->playing_idx == i);
        snprintf(plbl, sizeof(plbl), "%s %s", active_play ? "❚❚" : "▶", dbuf);
        GtkWidget *pill = gtk_label_new(plbl);
        gtk_widget_set_valign(pill, GTK_ALIGN_CENTER);
        gtk_style_context_add_class(gtk_widget_get_style_context(pill), active_play ? "hr-dur-pill-play" : "hr-dur-pill");

        gtk_box_pack_start(GTK_BOX(card), vb, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(card), pill, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(evb), card);
        gtk_box_pack_start(GTK_BOX(app->rec_list_box), evb, FALSE, FALSE, 0);
    }

    if (shown == 0) {
        GtkWidget *emp = gtk_label_new("No recordings yet.\nRecordings save in ~/Recordings");
        gtk_label_set_justify(GTK_LABEL(emp), GTK_JUSTIFY_CENTER);
        gtk_style_context_add_class(gtk_widget_get_style_context(emp), "hr-sub");
        gtk_box_pack_start(GTK_BOX(app->rec_list_box), emp, TRUE, TRUE, 28);
    }
    gtk_widget_show_all(app->rec_list_box);
}

static void on_pin_chip_clicked(GtkButton *btn, gpointer data) {
    RecApp *app = (RecApp *)data;
    int pi = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "pin-idx"));
    if (app->view_mode == VIEW_PLAYER && pi >= 0 && pi < app->pin_count) {
        hr_play_seek(app, app->pins[pi]);
        ui_update_play_progress(app);
    }
}

static void ui_rebuild_pins(RecApp *app) {
    if (!app->pins_wrap) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->pins_wrap));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    for (int i = 0; i < app->pin_count; i++) {
        char ts[24], lbl[40];
        hr_fmt_mmss(app->pins[i], ts, sizeof(ts));
        snprintf(lbl, sizeof(lbl), "★ %s", ts);
        GtkWidget *b = gtk_button_new_with_label(lbl);
        gtk_widget_set_can_focus(b, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "hr-pin-chip");
        g_object_set_data(G_OBJECT(b), "pin-idx", GINT_TO_POINTER(i));
        g_signal_connect(b, "clicked", G_CALLBACK(on_pin_chip_clicked), app);
        gtk_box_pack_start(GTK_BOX(app->pins_wrap), b, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(app->pins_wrap);
}

/* ==================== MODE SWITCHING & LIGHTWEIGHT PROGRESS SYNC ==================== */
static void ui_switch_to_record(RecApp *app) {
    hr_play_stop(app);
    app->view_mode = VIEW_RECORD;
    app->selected_idx = -1;
    app->pin_count = 0;

    pthread_mutex_lock(&app->mtx);
    for (int i = 0; i < WAVE_BARS; i++) {
        app->wave_target[i] = 0.04f;
        app->wave_disp[i]   = 0.04f;
    }
    app->rec_elapsed = 0.0;
    pthread_mutex_unlock(&app->mtx);

    ui_rebuild_pins(app);
    ui_rebuild_list(app);
    ui_sync_controls(app);
    if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
}

static void ui_switch_to_player(RecApp *app, int idx, bool auto_play) {
    if (idx < 0 || idx >= app->rec_count || app->is_recording) return;
    hr_play_stop(app);

    app->view_mode = VIEW_PLAYER;
    app->selected_idx = idx;
    app->play_pos = 0.0;
    app->play_dur = app->recs[idx].duration_sec;
    if (app->play_dur < 0.05) app->play_dur = 0.5;
    app->pin_count = hr_load_pins(app->recs[idx].fullpath, app->pins, MAX_PINS);
    hr_load_wave_from_wav(app, app->recs[idx].fullpath);

    if (auto_play) hr_play_start(app, idx, 0.0);

    ui_rebuild_pins(app);
    ui_rebuild_list(app);
    ui_sync_controls(app);
    if (app->wave_area) gtk_widget_queue_draw(app->wave_area);
}

static void ui_update_play_progress(RecApp *app) {
    if (app->view_mode != VIEW_PLAYER) return;
    set_timer_markup(app->lbl_timer, app->play_pos);

    char c1[24], c2[24];
    hr_fmt_mmss(app->play_pos, c1, sizeof(c1));
    hr_fmt_mmss(app->play_dur, c2, sizeof(c2));
    gtk_label_set_text(GTK_LABEL(app->lbl_play_cur), c1);
    gtk_label_set_text(GTK_LABEL(app->lbl_play_tot), c2);

    app->ignore_scale = true;
    double pct = (app->play_dur > 0.05) ? ((app->play_pos / app->play_dur) * 100.0) : 0.0;
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    gtk_range_set_value(GTK_RANGE(app->play_scale), pct);
    app->ignore_scale = false;
}

static void ui_sync_controls(RecApp *app) {
    if (app->view_mode == VIEW_RECORD) {
        gtk_widget_show(app->rec_ctrl_box);
        gtk_widget_hide(app->play_ctrl_box);
        gtk_widget_hide(app->play_seek_box);
        gtk_widget_hide(app->btn_new_rec_pill);

        if (app->is_recording) {
            set_timer_markup(app->lbl_timer, app->rec_elapsed);
            gtk_label_set_text(GTK_LABEL(app->lbl_header_title), app->rec_paused ? "Paused" : "Recording");
            gtk_label_set_text(GTK_LABEL(app->lbl_subtitle), app->default_rec_name);
            gtk_button_set_label(GTK_BUTTON(app->btn_rec_main), app->rec_paused ? "▶" : "❚❚");
            gtk_widget_set_sensitive(app->btn_pin, TRUE);
            gtk_widget_set_sensitive(app->btn_save_rec, TRUE);
        } else {
            set_timer_markup(app->lbl_timer, 0.0);
            gtk_label_set_text(GTK_LABEL(app->lbl_header_title), "Voice Recorder");
            gtk_label_set_text(GTK_LABEL(app->lbl_subtitle), "Ready to record in ~/Recordings");
            gtk_button_set_label(GTK_BUTTON(app->btn_rec_main), "●");
            gtk_widget_set_sensitive(app->btn_pin, FALSE);
            gtk_widget_set_sensitive(app->btn_save_rec, FALSE);
        }
    } else {
        gtk_widget_hide(app->rec_ctrl_box);
        gtk_widget_show(app->play_ctrl_box);
        gtk_widget_show(app->play_seek_box);
        gtk_widget_show(app->btn_new_rec_pill);

        int idx = app->selected_idx;
        if (idx >= 0 && idx < app->rec_count) {
            char disp[256];
            snprintf(disp, sizeof(disp), "%s", app->recs[idx].filename);
            size_t dl = strlen(disp);
            if (dl >= 4 && strcasecmp(disp + dl - 4, ".wav") == 0) disp[dl - 4] = '\0';
            gtk_label_set_text(GTK_LABEL(app->lbl_header_title), disp);
            gtk_label_set_text(GTK_LABEL(app->lbl_subtitle),
                (app->is_playing && !app->play_paused) ? "Playing" : "Paused / Ready");
        }

        gtk_button_set_label(GTK_BUTTON(app->btn_play_main),
                             (app->is_playing && !app->play_paused) ? "❚❚" : "▶");
        ui_update_play_progress(app);
    }
}

/* ==================== BUTTON CALLBACKS ==================== */
static void on_rec_main_clicked(GtkButton *b, gpointer data) {
    (void)b;
    RecApp *app = (RecApp *)data;
    if (!app->is_recording) {
        if (hr_rec_start(app)) ui_sync_controls(app);
    } else {
        app->rec_paused = !app->rec_paused;
        ui_sync_controls(app);
    }
}

static void on_save_rec_clicked(GtkButton *b, gpointer data) {
    (void)b;
    ui_open_save_dialog((RecApp *)data);
}

static void on_pin_clicked(GtkButton *b, gpointer data) {
    (void)b;
    RecApp *app = (RecApp *)data;
    if (!app->is_recording || app->pin_count >= MAX_PINS) return;
    app->pins[app->pin_count++] = app->rec_elapsed;
    ui_rebuild_pins(app);
    gtk_widget_queue_draw(app->wave_area);
}

static void on_play_main_clicked(GtkButton *b, gpointer data) {
    (void)b;
    RecApp *app = (RecApp *)data;
    if (app->view_mode != VIEW_PLAYER) return;
    hr_play_toggle_pause(app);
    ui_rebuild_list(app);
    ui_sync_controls(app);
}

static void on_rew10_clicked(GtkButton *b, gpointer data) {
    (void)b;
    RecApp *app = (RecApp *)data;
    hr_play_seek(app, app->play_pos - 10.0);
    ui_update_play_progress(app);
    gtk_widget_queue_draw(app->wave_area);
}

static void on_fwd10_clicked(GtkButton *b, gpointer data) {
    (void)b;
    RecApp *app = (RecApp *)data;
    hr_play_seek(app, app->play_pos + 10.0);
    ui_update_play_progress(app);
    gtk_widget_queue_draw(app->wave_area);
}

static void on_new_rec_pill_clicked(GtkButton *b, gpointer data) {
    (void)b;
    ui_switch_to_record((RecApp *)data);
}

static gboolean on_play_scale_change(GtkRange *range, GtkScrollType st, gdouble val, gpointer data) {
    (void)range; (void)st;
    RecApp *app = (RecApp *)data;
    if (app->ignore_scale || app->view_mode != VIEW_PLAYER) return FALSE;
    if (val < 0.0) val = 0.0;
    if (val > 100.0) val = 100.0;
    hr_play_seek(app, (val / 100.0) * app->play_dur);
    ui_update_play_progress(app);
    gtk_widget_queue_draw(app->wave_area);
    return FALSE;
}

static void on_menu_clicked(GtkButton *b, gpointer data) {
    (void)b;
    RecApp *app = (RecApp *)data;
    if (app->is_wide) return;
    gboolean cur = gtk_revealer_get_reveal_child(GTK_REVEALER(app->sidebar_revealer));
    gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), !cur);
}

static void on_search_changed(GtkSearchEntry *se, gpointer data) {
    (void)se;
    ui_rebuild_list((RecApp *)data);
}

/* ==================== RESPONSIVE LAYOUT (COMPACT VS FULLSCREEN/WIDE) ==================== */
static void update_responsive_layout(RecApp *app, int width) {
    bool wide = app->is_maximized || (width >= 760);
    if (wide == app->is_wide) return;
    app->is_wide = wide;

    if (wide) {
        gtk_widget_hide(app->btn_menu);
        gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), TRUE);
    } else {
        gtk_widget_show(app->btn_menu);
        gtk_revealer_set_reveal_child(GTK_REVEALER(app->sidebar_revealer), FALSE);
    }
}

static void on_win_size_alloc(GtkWidget *w, GtkAllocation *alloc, gpointer data) {
    (void)w;
    if (alloc && alloc->width > 0) update_responsive_layout((RecApp *)data, alloc->width);
}

static gboolean on_win_state(GtkWidget *w, GdkEventWindowState *ev, gpointer data) {
    RecApp *app = (RecApp *)data;
    app->is_maximized = ((ev->new_window_state & (GDK_WINDOW_STATE_MAXIMIZED | GDK_WINDOW_STATE_FULLSCREEN)) != 0);
    int aw = gtk_widget_get_allocated_width(w);
    update_responsive_layout(app, aw);
    return FALSE;
}

/* ==================== 60 FPS SMOOTH ANIMATION LOOP ==================== */
static gboolean on_frame_tick(gpointer data) {
    RecApp *app = (RecApp *)data;
    static int theme_div = 0;

    if (++theme_div >= 40) {
        theme_div = 0;
        bool need = (g_reload_sys != 0);
        g_reload_sys = 0;
        struct stat st;
        if (!need && stat(app->sys_conf, &st) == 0 && st.st_mtime != app->sys_mtime) need = true;
        if (need) {
            bool old_dk = app->sys_dark;
            char old_acc[16];
            snprintf(old_acc, sizeof(old_acc), "%s", app->accent_hex);
            hr_read_sys_theme(app);
            if (old_dk != app->sys_dark || strcasecmp(old_acc, app->accent_hex) != 0) ui_apply_css(app);
        }
    }

    bool need_redraw = false;

    pthread_mutex_lock(&app->mtx);
    for (int i = 0; i < WAVE_BARS; i++) {
        float diff = app->wave_target[i] - app->wave_disp[i];
        if (fabsf(diff) > 0.002f) {
            app->wave_disp[i] += diff * 0.24f;
            need_redraw = true;
        }
    }
    if (app->is_recording && !app->rec_paused) {
        app->scroll_phase += 0.28;
        if (app->scroll_phase > 1.0) app->scroll_phase = 1.0;
        need_redraw = true;
    }
    pthread_mutex_unlock(&app->mtx);

    if (app->is_recording) {
        set_timer_markup(app->lbl_timer, app->rec_elapsed);
        need_redraw = true;
    } else if (app->view_mode == VIEW_PLAYER) {
        if (app->play_finished_flag) {
            int finished = app->playing_idx;
            hr_play_stop(app);
            app->play_pos = 0.0;
            if (app->play_continuous && finished >= 0 && finished + 1 < app->rec_count) {
                ui_switch_to_player(app, finished + 1, true);
            } else {
                ui_rebuild_list(app);
                ui_sync_controls(app);
            }
            need_redraw = true;
        } else if (app->is_playing && !app->play_paused) {
            ui_update_play_progress(app);
            need_redraw = true;
        }
    }

    if (need_redraw && app->wave_area) gtk_widget_queue_draw(app->wave_area);
    return G_SOURCE_CONTINUE;
}

static gboolean on_win_delete(GtkWidget *w, GdkEvent *ev, gpointer data) {
    (void)w; (void)ev;
    RecApp *app = (RecApp *)data;
    if (app->is_recording) { hr_rec_stop_and_join(app); hr_rec_discard(app); }
    hr_play_stop(app);
    gtk_main_quit();
    return FALSE;
}

/* ==================== MAIN ==================== */
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    RecApp app;
    memset(&app, 0, sizeof(app));
    app.selected_idx = -1;
    app.playing_idx  = -1;
    app.view_mode    = VIEW_RECORD;
    pthread_mutex_init(&app.mtx, NULL);

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,  sizeof(app.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.rec_dir,   sizeof(app.rec_dir),   "%s/Recordings", app.home_dir);
    snprintf(app.conf_path, sizeof(app.conf_path), "%s/.config/hikmah/recorder.conf", app.home_dir);
    snprintf(app.sys_conf,  sizeof(app.sys_conf),  "%s/.config/hikmah/taskbar.conf", app.home_dir);

    hr_ensure_dirs(&app);
    hr_read_sys_theme(&app);
    hr_load_prefs(&app);
    hr_scan_recordings(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(app.win, "hr-win");
    gtk_window_set_title(GTK_WINDOW(app.win), "Voice Recorder");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 440, 580);
    gtk_widget_set_size_request(app.win, 360, 440);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "hikmah-recorder");
    g_signal_connect(app.win, "delete-event",       G_CALLBACK(on_win_delete),     &app);
    g_signal_connect(app.win, "size-allocate",      G_CALLBACK(on_win_size_alloc), &app);
    g_signal_connect(app.win, "window-state-event", G_CALLBACK(on_win_state),      &app);

    app.main_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    /* Smooth Sliding Left Sidebar (GtkRevealer) */
    app.sidebar_revealer = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(app.sidebar_revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(app.sidebar_revealer), 220);
    gtk_revealer_set_reveal_child(GTK_REVEALER(app.sidebar_revealer), FALSE);

    app.sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_size_request(app.sidebar_box, 290, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.sidebar_box), "hr-sidebar");
    gtk_container_set_border_width(GTK_CONTAINER(app.sidebar_box), 14);

    GtkWidget *l_all = gtk_label_new("All recordings");
    gtk_label_set_xalign(GTK_LABEL(l_all), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(l_all), "hr-title");

    app.lbl_rec_count = gtk_label_new("0 recordings");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_rec_count), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_rec_count), "hr-sub");

    app.search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search_entry), "Search recordings...");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.search_entry), "hr-search");
    g_signal_connect(app.search_entry, "search-changed", G_CALLBACK(on_search_changed), &app);

    GtkWidget *list_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(list_sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    app.rec_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(GTK_CONTAINER(list_sc), app.rec_list_box);

    gtk_box_pack_start(GTK_BOX(app.sidebar_box), l_all, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), app.lbl_rec_count, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), app.search_entry, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app.sidebar_box), list_sc, TRUE, TRUE, 4);
    gtk_container_add(GTK_CONTAINER(app.sidebar_revealer), app.sidebar_box);

    /* Right Main Pane */
    app.right_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(app.right_box), 16);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.btn_menu = gtk_button_new_from_icon_name("open-menu-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(app.btn_menu), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(app.btn_menu, FALSE);
    gtk_widget_set_tooltip_text(app.btn_menu, "All recordings");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_menu), "hr-icon-btn");
    g_signal_connect(app.btn_menu, "clicked", G_CALLBACK(on_menu_clicked), &app);

    app.lbl_header_title = gtk_label_new("Voice Recorder");
    gtk_label_set_xalign(GTK_LABEL(app.lbl_header_title), 0.5f);
    gtk_label_set_ellipsize(GTK_LABEL(app.lbl_header_title), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_header_title), "hr-title");

    GtkWidget *btn_cfg = gtk_button_new_from_icon_name("emblem-system-symbolic", GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(btn_cfg), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn_cfg, FALSE);
    gtk_widget_set_tooltip_text(btn_cfg, "Settings");
    gtk_style_context_add_class(gtk_widget_get_style_context(btn_cfg), "hr-icon-btn");
    g_signal_connect(btn_cfg, "clicked", G_CALLBACK(on_settings_clicked), &app);

    gtk_box_pack_start(GTK_BOX(hdr), app.btn_menu, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), app.lbl_header_title, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), btn_cfg, FALSE, FALSE, 0);

    GtkWidget *timer_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    app.lbl_timer = gtk_label_new("00:00.00");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_timer), "hr-timer");
    app.lbl_subtitle = gtk_label_new("Ready to record in ~/Recordings");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_subtitle), "hr-fname");
    gtk_box_pack_start(GTK_BOX(timer_box), app.lbl_timer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(timer_box), app.lbl_subtitle, FALSE, FALSE, 0);

    app.wave_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(app.wave_area, -1, 185);
    gtk_widget_add_events(app.wave_area, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(app.wave_area, "draw",               G_CALLBACK(on_wave_draw),  &app);
    g_signal_connect(app.wave_area, "button-press-event", G_CALLBACK(on_wave_press), &app);

    app.pins_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(app.pins_wrap, GTK_ALIGN_CENTER);

    app.play_seek_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app.lbl_play_cur = gtk_label_new("00:00");
    app.lbl_play_tot = gtk_label_new("00:00");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_play_cur), "hr-sub");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.lbl_play_tot), "hr-sub");
    app.play_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 0.2);
    gtk_scale_set_draw_value(GTK_SCALE(app.play_scale), FALSE);
    gtk_widget_set_hexpand(app.play_scale, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.play_scale), "hr-seek");
    g_signal_connect(app.play_scale, "change-value", G_CALLBACK(on_play_scale_change), &app);
    gtk_box_pack_start(GTK_BOX(app.play_seek_box), app.lbl_play_cur, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.play_seek_box), app.play_scale, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.play_seek_box), app.lbl_play_tot, FALSE, FALSE, 0);

    /* Record Mode Controls: [★ Pin]   [● / ❚❚]   [✓ Save] */
    app.rec_ctrl_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 22);
    gtk_widget_set_halign(app.rec_ctrl_box, GTK_ALIGN_CENTER);

    app.btn_pin = gtk_button_new_with_label("★");
    gtk_widget_set_can_focus(app.btn_pin, FALSE);
    gtk_widget_set_tooltip_text(app.btn_pin, "Place Pin / Bookmark");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_pin), "hr-circle-btn");
    g_signal_connect(app.btn_pin, "clicked", G_CALLBACK(on_pin_clicked), &app);

    app.btn_rec_main = gtk_button_new_with_label("●");
    gtk_widget_set_can_focus(app.btn_rec_main, FALSE);
    gtk_widget_set_tooltip_text(app.btn_rec_main, "Record / Pause / Resume");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_rec_main), "hr-rec-btn");
    g_signal_connect(app.btn_rec_main, "clicked", G_CALLBACK(on_rec_main_clicked), &app);

    app.btn_save_rec = gtk_button_new_with_label("✓");
    gtk_widget_set_can_focus(app.btn_save_rec, FALSE);
    gtk_widget_set_tooltip_text(app.btn_save_rec, "Save Recording");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_save_rec), "hr-circle-btn");
    g_signal_connect(app.btn_save_rec, "clicked", G_CALLBACK(on_save_rec_clicked), &app);

    gtk_box_pack_start(GTK_BOX(app.rec_ctrl_box), app.btn_pin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.rec_ctrl_box), app.btn_rec_main, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.rec_ctrl_box), app.btn_save_rec, FALSE, FALSE, 0);

    /* Player Mode Controls: [-10s]   [▶ / ❚❚]   [+10s] */
    app.play_ctrl_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 22);
    gtk_widget_set_halign(app.play_ctrl_box, GTK_ALIGN_CENTER);

    app.btn_rew10 = gtk_button_new_with_label("-10s");
    gtk_widget_set_can_focus(app.btn_rew10, FALSE);
    gtk_widget_set_tooltip_text(app.btn_rew10, "Back 10 seconds");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_rew10), "hr-circle-btn");
    g_signal_connect(app.btn_rew10, "clicked", G_CALLBACK(on_rew10_clicked), &app);

    app.btn_play_main = gtk_button_new_with_label("▶");
    gtk_widget_set_can_focus(app.btn_play_main, FALSE);
    gtk_widget_set_tooltip_text(app.btn_play_main, "Play / Pause");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_play_main), "hr-rec-btn");
    g_signal_connect(app.btn_play_main, "clicked", G_CALLBACK(on_play_main_clicked), &app);

    app.btn_fwd10 = gtk_button_new_with_label("+10s");
    gtk_widget_set_can_focus(app.btn_fwd10, FALSE);
    gtk_widget_set_tooltip_text(app.btn_fwd10, "Forward 10 seconds");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_fwd10), "hr-circle-btn");
    g_signal_connect(app.btn_fwd10, "clicked", G_CALLBACK(on_fwd10_clicked), &app);

    gtk_box_pack_start(GTK_BOX(app.play_ctrl_box), app.btn_rew10, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.play_ctrl_box), app.btn_play_main, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.play_ctrl_box), app.btn_fwd10, FALSE, FALSE, 0);

    /* Compact Red "+ New Recording" Pill Button (Player Mode only) */
    app.btn_new_rec_pill = gtk_button_new();
    gtk_widget_set_can_focus(app.btn_new_rec_pill, FALSE);
    gtk_widget_set_halign(app.btn_new_rec_pill, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.btn_new_rec_pill), "hr-new-rec-btn");
    GtkWidget *np_hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *np_plus = gtk_label_new("+");
    gtk_style_context_add_class(gtk_widget_get_style_context(np_plus), "hr-new-plus");
    GtkWidget *np_txt = gtk_label_new("New Recording");
    gtk_box_pack_start(GTK_BOX(np_hb), np_plus, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(np_hb), np_txt, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(app.btn_new_rec_pill), np_hb);
    g_signal_connect(app.btn_new_rec_pill, "clicked", G_CALLBACK(on_new_rec_pill_clicked), &app);

    gtk_box_pack_start(GTK_BOX(app.right_box), hdr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.right_box), timer_box, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.wave_area, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.pins_wrap, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.play_seek_box, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.rec_ctrl_box, FALSE, FALSE, 8);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.play_ctrl_box, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(app.right_box), app.btn_new_rec_pill, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.sidebar_revealer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app.main_hbox), app.right_box, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(app.win), app.main_hbox);

    ui_apply_css(&app);
    ui_rebuild_list(&app);

    gtk_widget_show_all(app.win);
    ui_sync_controls(&app);

    /* 60 FPS smooth animation loop */
    g_timeout_add(16, on_frame_tick, &app);
    gtk_main();

    if (app.is_recording) { hr_rec_stop_and_join(&app); hr_rec_discard(&app); }
    hr_play_stop(&app);
    pthread_mutex_destroy(&app.mtx);
    return 0;
}
