/*
 * Notes (hikmah-notes v2.1.0) — Classic Windows 10 Notepad Clone for Hikmah OS 2.0
 * - Generous, unclipped menu & checkbox padding
 * - View menu: Zoom, Wrap long lines, Show Line Numbers (left gutter), Status Bar, Theme
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <pango/pango.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define HN_VER            "2.1.0"
#define HN_DEFAULT_ACCENT "#0078d7"
#define MAX_UNDO          100

typedef enum { TH_SYSTEM = 0, TH_LIGHT = 1, TH_DARK = 2 } ThemeMode;

typedef struct {
    GtkWidget *win;
    GtkWidget *menubar;
    GtkWidget *text_view;
    GtkTextBuffer *buf;
    GtkWidget *statusbar;
    GtkWidget *st_pos;
    GtkWidget *st_zoom;
    GtkWidget *st_eol;
    GtkWidget *st_enc;
    GtkCssProvider *css_prov;

    GtkWidget *mi_undo;
    GtkWidget *mi_cut;
    GtkWidget *mi_copy;
    GtkWidget *mi_del;
    GtkWidget *mi_wrap;
    GtkWidget *mi_lines;
    GtkWidget *mi_status;

    char home_dir[512];
    char conf_path[640];
    char sys_conf[640];
    time_t sys_mtime;
    bool sys_dark;
    char accent_hex[16];

    ThemeMode theme_mode;
    bool word_wrap;
    bool show_line_nums;
    bool show_status;
    char font_family[128];
    int font_pt;

    char file_path[1024];
    bool dirty;
    bool suppress_cb;
    char last_find[256];
    GtkPrintSettings *print_settings;
    GtkPageSetup *page_setup;

    char *undo_ring[MAX_UNDO];
    int undo_top;
    int undo_idx;
} NotesApp;

static volatile sig_atomic_t g_reload_sys = 0;
static void on_sigusr1(int sig) { (void)sig; g_reload_sys = 1; }

static void update_title(NotesApp *app);
static void update_status(NotesApp *app);
static void update_edit_sensitivity(NotesApp *app);
static void update_line_gutter(NotesApp *app);
static void apply_css(NotesApp *app);

/* ==================== CONFIG & THEME ==================== */
static void mkdir_config(const char *home) {
    char p[640];
    snprintf(p, sizeof(p), "%s/.config", home); mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/.config/hikmah", home); mkdir(p, 0755);
}

static void read_sys_theme(NotesApp *app) {
    bool dk = true;
    char acc[16] = HN_DEFAULT_ACCENT;
    struct stat st;
    app->sys_mtime = (stat(app->sys_conf, &st) == 0) ? st.st_mtime : 0;

    FILE *f = fopen(app->sys_conf, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "THEME=", 6) == 0)
                dk = (strcasecmp(line + 6, "light") != 0);
            else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#' && strlen(line + 13) >= 4)
                snprintf(acc, sizeof(acc), "%.15s", line + 13);
        }
        fclose(f);
    }
    app->sys_dark = dk;
    snprintf(app->accent_hex, sizeof(app->accent_hex), "%s", acc);
}

static void load_prefs(NotesApp *app) {
    app->theme_mode     = TH_SYSTEM;
    app->word_wrap      = true;
    app->show_line_nums = true;
    app->show_status    = true;
    app->font_pt        = 11;
    snprintf(app->font_family, sizeof(app->font_family), "Consolas, DejaVu Sans Mono, monospace");

    FILE *f = fopen(app->conf_path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "THEME=", 6) == 0) {
            if (strcasecmp(line + 6, "light") == 0) app->theme_mode = TH_LIGHT;
            else if (strcasecmp(line + 6, "dark") == 0) app->theme_mode = TH_DARK;
            else app->theme_mode = TH_SYSTEM;
        } else if (strncmp(line, "WRAP=", 5) == 0)       app->word_wrap      = (atoi(line + 5) != 0);
        else if (strncmp(line, "SHOW_LINES=", 11) == 0)  app->show_line_nums = (atoi(line + 11) != 0);
        else if (strncmp(line, "STATUS=", 7) == 0)       app->show_status    = (atoi(line + 7) != 0);
        else if (strncmp(line, "FONT_PT=", 8) == 0) {
            int pt = atoi(line + 8);
            if (pt >= 6 && pt <= 72) app->font_pt = pt;
        } else if (strncmp(line, "FONT_FAM=", 9) == 0 && line[9]) {
            snprintf(app->font_family, sizeof(app->font_family), "%.127s", line + 9);
        }
    }
    fclose(f);
}

static void save_prefs(NotesApp *app) {
    mkdir_config(app->home_dir);
    FILE *f = fopen(app->conf_path, "w");
    if (!f) return;
    const char *tm = (app->theme_mode == TH_LIGHT) ? "light" : (app->theme_mode == TH_DARK ? "dark" : "system");
    fprintf(f, "THEME=%s\nWRAP=%d\nSHOW_LINES=%d\nSTATUS=%d\nFONT_PT=%d\nFONT_FAM=%s\n",
            tm, app->word_wrap ? 1 : 0, app->show_line_nums ? 1 : 0,
            app->show_status ? 1 : 0, app->font_pt, app->font_family);
    fclose(f);
}

static bool is_dark_active(const NotesApp *app) {
    if (app->theme_mode == TH_LIGHT) return false;
    if (app->theme_mode == TH_DARK)  return true;
    return app->sys_dark;
}

static void apply_css(NotesApp *app) {
    bool dk = is_dark_active(app);
    const char *bg      = dk ? "#1e1e1e" : "#ffffff";
    const char *fg      = dk ? "#f0f0f0" : "#111111";
    const char *bar_bg  = dk ? "#252526" : "#f5f5f5";
    const char *bdr     = dk ? "#333337" : "#dcdcdc";
    const char *st_bg   = dk ? "#252526" : "#f0f0f0";
    const char *st_fg   = dk ? "#cccccc" : "#333333";
    const char *menu_bg = dk ? "#2b2b2b" : "#ffffff";
    const char *accent  = app->accent_hex[0] ? app->accent_hex : HN_DEFAULT_ACCENT;

    gchar *css = g_strdup_printf(
        "#notes-win { background-color: %s; color: %s; }\n"
        "#notes-win menubar { background-color: %s; color: %s; border-bottom: 1px solid %s; padding: 0; min-height: 24px; }\n"
        "#notes-win menubar > menuitem { padding: 3px 9px; color: %s; font-size: 12.5px; }\n"
        "#notes-win menubar > menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "menu, .menu, .context-menu { background-color: %s; color: %s; border: 1px solid %s; border-radius: 6px; padding: 6px 0; min-width: 155px; }\n"
        "menu > menuitem, .menu > menuitem, .context-menu > menuitem { padding: 6px 24px 6px 18px; color: %s; font-size: 12.5px; }\n"
        "menu > menuitem check, menu > menuitem radio { margin: 0 10px 0 0; padding: 0; min-width: 16px; min-height: 16px; }\n"
        ".notes-accel { opacity: 0.65; font-size: 11.5px; margin-left: 24px; }\n"
        "menu > menuitem:hover, .menu > menuitem:hover, .context-menu > menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "menu > menuitem:disabled, .menu > menuitem:disabled { opacity: 0.45; }\n"
        "menu > separator, .menu > separator { background-color: %s; min-height: 1px; margin: 5px 0; }\n"
        "#notes-editor, #notes-editor text { background-color: %s; color: %s; caret-color: %s; font-family: %s; font-size: %dpt; }\n"
        "#notes-editor text selection { background-color: %s; color: #ffffff; }\n"
        ".notes-status { background-color: %s; border-top: 1px solid %s; padding: 2px 10px; min-height: 22px; }\n"
        ".notes-status label { color: %s; font-size: 11.5px; }\n"
        ".notes-status-sep { background-color: %s; min-width: 1px; margin: 3px 8px; }\n",
        bg, fg,
        bar_bg, fg, bdr,
        fg, accent,
        menu_bg, fg, bdr,
        fg, accent, bdr,
        bg, fg, fg, app->font_family, app->font_pt,
        accent,
        st_bg, bdr, st_fg, bdr
    );

    if (!app->css_prov) {
        app->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) gtk_style_context_add_provider_for_screen(scr, GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 10);
    }
    gtk_css_provider_load_from_data(app->css_prov, css, -1, NULL);
    g_free(css);
    if (app->text_view) gtk_widget_queue_draw(app->text_view);
}

static gboolean on_sys_poll(gpointer data) {
    NotesApp *app = (NotesApp *)data;
    bool need = (g_reload_sys != 0);
    g_reload_sys = 0;
    struct stat st;
    if (!need && stat(app->sys_conf, &st) == 0 && st.st_mtime != app->sys_mtime) need = true;
    if (need) {
        bool old_dk = app->sys_dark;
        char old_acc[16];
        snprintf(old_acc, sizeof(old_acc), "%s", app->accent_hex);
        read_sys_theme(app);
        if (old_dk != app->sys_dark || strcasecmp(old_acc, app->accent_hex) != 0) apply_css(app);
    }
    return G_SOURCE_CONTINUE;
}

/* ==================== LINE NUMBERS GUTTER ==================== */
static void update_line_gutter(NotesApp *app) {
    if (!app->text_view || !app->buf) return;
    if (!app->show_line_nums) {
        gtk_text_view_set_border_window_size(GTK_TEXT_VIEW(app->text_view), GTK_TEXT_WINDOW_LEFT, 0);
        gtk_widget_queue_draw(app->text_view);
        return;
    }
    int lines = gtk_text_buffer_get_line_count(app->buf);
    int digits = 1;
    for (int n = lines; n >= 10; n /= 10) digits++;
    if (digits < 3) digits = 3;
    int char_w = (int)(app->font_pt * 0.85 + 2.0);
    if (char_w < 8) char_w = 8;
    int gw = digits * char_w + 20;
    if (gw < 44) gw = 44;
    gtk_text_view_set_border_window_size(GTK_TEXT_VIEW(app->text_view), GTK_TEXT_WINDOW_LEFT, gw);
    gtk_widget_queue_draw(app->text_view);
}

static gboolean on_tv_draw_after(GtkWidget *widget, cairo_t *cr, gpointer data) {
    NotesApp *app = (NotesApp *)data;
    if (!app->show_line_nums || !app->buf) return FALSE;

    GtkTextView *tv = GTK_TEXT_VIEW(widget);
    GdkWindow *lwin = gtk_text_view_get_window(tv, GTK_TEXT_WINDOW_LEFT);
    if (!lwin || !gtk_cairo_should_draw_window(cr, lwin)) return FALSE;

    int w = gdk_window_get_width(lwin);
    int h = gdk_window_get_height(lwin);
    if (w <= 0 || h <= 0) return FALSE;

    bool dk = is_dark_active(app);
    cairo_save(cr);
    gtk_cairo_transform_to_window(cr, widget, lwin);

    /* Gutter background */
    if (dk) cairo_set_source_rgb(cr, 0.145, 0.145, 0.153);
    else    cairo_set_source_rgb(cr, 0.961, 0.961, 0.961);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);

    /* Right divider line */
    if (dk) cairo_set_source_rgb(cr, 0.21, 0.21, 0.23);
    else    cairo_set_source_rgb(cr, 0.86, 0.86, 0.86);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, w - 0.5, 0);
    cairo_line_to(cr, w - 0.5, h);
    cairo_stroke(cr);

    GtkTextIter cur_it;
    gtk_text_buffer_get_iter_at_mark(app->buf, &cur_it, gtk_text_buffer_get_insert(app->buf));
    int cur_ln = gtk_text_iter_get_line(&cur_it);

    GdkRectangle vis;
    gtk_text_view_get_visible_rect(tv, &vis);
    GtkTextIter it;
    gtk_text_view_get_line_at_y(tv, &it, vis.y, NULL);

    PangoLayout *layout = gtk_widget_create_pango_layout(widget, NULL);
    int total = gtk_text_buffer_get_line_count(app->buf);
    int ln = gtk_text_iter_get_line(&it);
    char num[24];

    for (; ln < total; ln++) {
        gtk_text_buffer_get_iter_at_line(app->buf, &it, ln);
        int y = 0, lh = 0;
        gtk_text_view_get_line_yrange(tv, &it, &y, &lh);
        if (y > vis.y + vis.height) break;

        int wy = 0;
        gtk_text_view_buffer_to_window_coords(tv, GTK_TEXT_WINDOW_LEFT, 0, y, NULL, &wy);

        if (ln == cur_ln) {
            if (dk) cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.06);
            else    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.05);
            cairo_rectangle(cr, 0, wy, w - 1, lh);
            cairo_fill(cr);
            if (dk) cairo_set_source_rgb(cr, 0.90, 0.90, 0.92);
            else    cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
        } else {
            if (dk) cairo_set_source_rgb(cr, 0.50, 0.50, 0.54);
            else    cairo_set_source_rgb(cr, 0.52, 0.52, 0.56);
        }

        snprintf(num, sizeof(num), "%d", ln + 1);
        pango_layout_set_text(layout, num, -1);
        int tw = 0, th = 0;
        pango_layout_get_pixel_size(layout, &tw, &th);
        cairo_move_to(cr, w - 10 - tw, wy);
        pango_cairo_show_layout(cr, layout);
    }

    g_object_unref(layout);
    cairo_restore(cr);
    return FALSE;
}

static void on_vadj_changed(GtkAdjustment *adj, gpointer data) {
    (void)adj;
    NotesApp *app = (NotesApp *)data;
    if (app->show_line_nums && app->text_view) gtk_widget_queue_draw(app->text_view);
}

/* ==================== UNDO RING & TEXT HELPERS ==================== */
static char *get_all_text(NotesApp *app) {
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(app->buf, &s, &e);
    return gtk_text_buffer_get_text(app->buf, &s, &e, FALSE);
}

static void undo_clear(NotesApp *app) {
    for (int i = 0; i < MAX_UNDO; i++) { free(app->undo_ring[i]); app->undo_ring[i] = NULL; }
    app->undo_top = -1;
    app->undo_idx = -1;
}

static void undo_push(NotesApp *app) {
    gchar *txt = get_all_text(app);
    if (!txt) return;
    if (app->undo_idx >= 0 && app->undo_ring[app->undo_idx] && strcmp(app->undo_ring[app->undo_idx], txt) == 0) {
        g_free(txt);
        return;
    }
    for (int i = app->undo_idx + 1; i <= app->undo_top; i++) { free(app->undo_ring[i]); app->undo_ring[i] = NULL; }
    if (app->undo_idx + 1 >= MAX_UNDO) {
        free(app->undo_ring[0]);
        memmove(&app->undo_ring[0], &app->undo_ring[1], sizeof(char *) * (MAX_UNDO - 1));
        app->undo_idx = MAX_UNDO - 2;
    }
    app->undo_idx++;
    app->undo_top = app->undo_idx;
    app->undo_ring[app->undo_idx] = strdup(txt);
    g_free(txt);
}

static void do_undo(NotesApp *app) {
    if (app->undo_idx <= 0) return;
    app->undo_idx--;
    app->suppress_cb = true;
    gtk_text_buffer_set_text(app->buf, app->undo_ring[app->undo_idx], -1);
    app->suppress_cb = false;
    app->dirty = true;
    update_title(app);
    update_status(app);
    update_edit_sensitivity(app);
    update_line_gutter(app);
}

/* ==================== FILE OPERATIONS ==================== */
static bool do_save_as(NotesApp *app);

static bool do_save(NotesApp *app) {
    if (!app->file_path[0]) return do_save_as(app);
    gchar *txt = get_all_text(app);
    if (!txt) return false;
    FILE *f = fopen(app->file_path, "wb");
    bool ok = false;
    if (f) {
        size_t len = strlen(txt);
        ok = (len == 0) || (fwrite(txt, 1, len, f) == len);
        if (fclose(f) != 0) ok = false;
    }
    g_free(txt);
    if (ok) {
        app->dirty = false;
        update_title(app);
    } else {
        GtkWidget *ed = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
            GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "Could not save file:\n%s", app->file_path);
        gtk_dialog_run(GTK_DIALOG(ed));
        gtk_widget_destroy(ed);
    }
    return ok;
}

static bool do_save_as(NotesApp *app) {
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Save As", GTK_WINDOW(app->win), GTK_FILE_CHOOSER_ACTION_SAVE,
        "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    if (app->file_path[0]) {
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(dlg), app->file_path);
    } else {
        char docs[640];
        snprintf(docs, sizeof(docs), "%s/Documents", app->home_dir);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), docs);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "Untitled.txt");
    }
    bool ok = false;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            snprintf(app->file_path, sizeof(app->file_path), "%.1023s", fn);
            g_free(fn);
            ok = do_save(app);
        }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

static bool confirm_unsaved(NotesApp *app) {
    if (!app->dirty) return true;
    const char *base = app->file_path[0] ? strrchr(app->file_path, '/') : NULL;
    const char *name = base ? base + 1 : (app->file_path[0] ? app->file_path : "Untitled");

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Notes", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Save", GTK_RESPONSE_YES, "Don't Save", GTK_RESPONSE_NO, "Cancel", GTK_RESPONSE_CANCEL, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_YES);
    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    char msg[320];
    snprintf(msg, sizeof(msg), "Do you want to save changes to %s?", name);
    GtkWidget *lbl = gtk_label_new(msg);
    gtk_container_set_border_width(GTK_CONTAINER(ca), 16);
    gtk_box_pack_start(GTK_BOX(ca), lbl, FALSE, FALSE, 4);
    gtk_widget_show_all(ca);

    gint r = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (r == GTK_RESPONSE_YES) return do_save(app);
    if (r == GTK_RESPONSE_NO)  return true;
    return false;
}

static bool open_file(NotesApp *app, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return false; }
    if (sz > 16L * 1024L * 1024L) sz = 16L * 1024L * 1024L;
    fseek(f, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return false; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    for (size_t i = 0; i < nr; i++) if (buf[i] == '\0') buf[i] = ' ';
    buf[nr] = '\0';

    gchar *valid = NULL;
    if (!g_utf8_validate(buf, (gssize)nr, NULL)) {
        valid = g_convert_with_fallback(buf, (gssize)nr, "UTF-8", "ISO-8859-1", "?", NULL, NULL, NULL);
    }

    snprintf(app->file_path, sizeof(app->file_path), "%.1023s", path);
    app->suppress_cb = true;
    gtk_text_buffer_set_text(app->buf, valid ? valid : buf, -1);
    GtkTextIter st;
    gtk_text_buffer_get_start_iter(app->buf, &st);
    gtk_text_buffer_place_cursor(app->buf, &st);
    app->suppress_cb = false;
    g_free(valid);
    free(buf);

    app->dirty = false;
    undo_clear(app);
    undo_push(app);
    update_title(app);
    update_status(app);
    update_edit_sensitivity(app);
    update_line_gutter(app);
    return true;
}

/* ==================== PRINT & PAGE SETUP ==================== */
static void on_print_begin(GtkPrintOperation *op, GtkPrintContext *ctx, gpointer data) {
    (void)ctx; (void)data;
    gtk_print_operation_set_n_pages(op, 1);
}

static void on_print_draw(GtkPrintOperation *op, GtkPrintContext *ctx, gint page_nr, gpointer data) {
    (void)op; (void)page_nr;
    NotesApp *app = (NotesApp *)data;
    cairo_t *cr = gtk_print_context_get_cairo_context(ctx);
    PangoLayout *layout = gtk_print_context_create_pango_layout(ctx);
    PangoFontDescription *fd = pango_font_description_from_string("Monospace 10");
    pango_layout_set_font_description(layout, fd);
    pango_layout_set_width(layout, (int)(gtk_print_context_get_width(ctx) * PANGO_SCALE));
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    gchar *txt = get_all_text(app);
    pango_layout_set_text(layout, txt ? txt : "", -1);
    cairo_set_source_rgb(cr, 0, 0, 0);
    pango_cairo_show_layout(cr, layout);
    g_free(txt);
    pango_font_description_free(fd);
    g_object_unref(layout);
}

static void on_file_page_setup(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    if (!app->print_settings) app->print_settings = gtk_print_settings_new();
    GtkPageSetup *ns = gtk_print_run_page_setup_dialog(GTK_WINDOW(app->win), app->page_setup, app->print_settings);
    if (app->page_setup) g_object_unref(app->page_setup);
    app->page_setup = ns;
}

static void on_file_print(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkPrintOperation *op = gtk_print_operation_new();
    if (app->print_settings) gtk_print_operation_set_print_settings(op, app->print_settings);
    if (app->page_setup) gtk_print_operation_set_default_page_setup(op, app->page_setup);
    g_signal_connect(op, "begin-print", G_CALLBACK(on_print_begin), app);
    g_signal_connect(op, "draw-page",   G_CALLBACK(on_print_draw),  app);
    if (gtk_print_operation_run(op, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, GTK_WINDOW(app->win), NULL) == GTK_PRINT_OPERATION_RESULT_APPLY) {
        if (app->print_settings) g_object_unref(app->print_settings);
        app->print_settings = g_object_ref(gtk_print_operation_get_print_settings(op));
    }
    g_object_unref(op);
}

/* ==================== TITLE, STATUS BAR & SENSITIVITY ==================== */
static void update_title(NotesApp *app) {
    const char *base = app->file_path[0] ? strrchr(app->file_path, '/') : NULL;
    const char *name = base ? base + 1 : (app->file_path[0] ? app->file_path : "Untitled");
    char t[320];
    snprintf(t, sizeof(t), "%s%.260s - Notes", app->dirty ? "*" : "", name);
    gtk_window_set_title(GTK_WINDOW(app->win), t);
}

static void update_status(NotesApp *app) {
    if (!app->buf || !app->st_pos) return;
    GtkTextIter it;
    gtk_text_buffer_get_iter_at_mark(app->buf, &it, gtk_text_buffer_get_insert(app->buf));
    int ln    = gtk_text_iter_get_line(&it) + 1;
    int col   = gtk_text_iter_get_line_offset(&it) + 1;
    int lines = gtk_text_buffer_get_line_count(app->buf);
    int chars = gtk_text_buffer_get_char_count(app->buf);
    int pct   = (app->font_pt * 100) / 11;

    char pos[128], zm[32];
    snprintf(pos, sizeof(pos), "Ln %d, Col %d   |   Lines: %d   |   Chars: %d", ln, col, lines, chars);
    snprintf(zm, sizeof(zm), "%d%%", pct);
    gtk_label_set_text(GTK_LABEL(app->st_pos), pos);
    gtk_label_set_text(GTK_LABEL(app->st_zoom), zm);
}

static void update_edit_sensitivity(NotesApp *app) {
    bool has_sel = gtk_text_buffer_get_has_selection(app->buf);
    if (app->mi_undo) gtk_widget_set_sensitive(app->mi_undo, app->undo_idx > 0);
    if (app->mi_cut)  gtk_widget_set_sensitive(app->mi_cut,  has_sel);
    if (app->mi_copy) gtk_widget_set_sensitive(app->mi_copy, has_sel);
    if (app->mi_del)  gtk_widget_set_sensitive(app->mi_del,  has_sel);
}

static void zoom_delta(NotesApp *app, int delta) {
    int pt = (delta == 0) ? 11 : (app->font_pt + delta);
    if (pt < 6)  pt = 6;
    if (pt > 72) pt = 72;
    if (pt == app->font_pt) return;
    app->font_pt = pt;
    save_prefs(app);
    apply_css(app);
    update_line_gutter(app);
    update_status(app);
}

/* ==================== FILE MENU CALLBACKS ==================== */
static void on_file_new(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    if (!confirm_unsaved(app)) return;
    app->file_path[0] = '\0';
    app->suppress_cb = true;
    gtk_text_buffer_set_text(app->buf, "", 0);
    app->suppress_cb = false;
    app->dirty = false;
    undo_clear(app);
    undo_push(app);
    update_title(app);
    update_status(app);
    update_edit_sensitivity(app);
    update_line_gutter(app);
}

static void on_file_new_win(GtkMenuItem *mi, gpointer data) {
    (void)mi; (void)data;
    gchar *argv[] = { (gchar *)"/usr/bin/hikmah-notes", NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static void on_file_open(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    if (!confirm_unsaved(app)) return;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Open", GTK_WINDOW(app->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Open", GTK_RESPONSE_ACCEPT, NULL);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) { open_file(app, fn); g_free(fn); }
    }
    gtk_widget_destroy(dlg);
}

static void on_file_save(GtkMenuItem *mi, gpointer data)    { (void)mi; do_save((NotesApp *)data); }
static void on_file_save_as(GtkMenuItem *mi, gpointer data) { (void)mi; do_save_as((NotesApp *)data); }
static void on_file_exit(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    if (confirm_unsaved(app)) gtk_main_quit();
}

/* ==================== EDIT MENU CALLBACKS ==================== */
static void on_edit_undo(GtkMenuItem *mi, gpointer data) { (void)mi; do_undo((NotesApp *)data); }

static void on_edit_cut(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    gtk_text_buffer_cut_clipboard(app->buf, gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), TRUE);
}

static void on_edit_copy(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    gtk_text_buffer_copy_clipboard(app->buf, gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
}

static void on_edit_paste(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    gtk_text_buffer_paste_clipboard(app->buf, gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), NULL, TRUE);
}

static void on_edit_delete(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    gtk_text_buffer_delete_selection(app->buf, TRUE, TRUE);
}

static void on_edit_select_all(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(app->buf, &s, &e);
    gtk_text_buffer_select_range(app->buf, &s, &e);
    update_edit_sensitivity(app);
}

static void on_edit_time_date(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char buf[64];
    strftime(buf, sizeof(buf), "%H:%M %d-%m-%Y", &tmv);
    gtk_text_buffer_insert_at_cursor(app->buf, buf, -1);
}

static void on_edit_font(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkWidget *dlg = gtk_font_chooser_dialog_new("Font", GTK_WINDOW(app->win));
    char cur[160];
    snprintf(cur, sizeof(cur), "%s %d", app->font_family, app->font_pt);
    gtk_font_chooser_set_font(GTK_FONT_CHOOSER(dlg), cur);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        PangoFontDescription *fd = gtk_font_chooser_get_font_desc(GTK_FONT_CHOOSER(dlg));
        if (fd) {
            const char *fam = pango_font_description_get_family(fd);
            int sz = pango_font_description_get_size(fd) / PANGO_SCALE;
            if (fam && fam[0]) snprintf(app->font_family, sizeof(app->font_family), "%.127s", fam);
            if (sz >= 6 && sz <= 72) app->font_pt = sz;
            pango_font_description_free(fd);
            save_prefs(app);
            apply_css(app);
            update_line_gutter(app);
            update_status(app);
        }
    }
    gtk_widget_destroy(dlg);
}

/* ==================== SEARCH MENU CALLBACKS ==================== */
static bool do_find_step(NotesApp *app, const char *q, bool forward, bool match_case) {
    if (!q || !q[0]) return false;
    GtkTextIter cur, s, e, ms, me;
    GtkTextSearchFlags fl = match_case ? 0 : GTK_TEXT_SEARCH_CASE_INSENSITIVE;
    if (gtk_text_buffer_get_selection_bounds(app->buf, &s, &e)) cur = forward ? e : s;
    else gtk_text_buffer_get_iter_at_mark(app->buf, &cur, gtk_text_buffer_get_insert(app->buf));

    bool ok = forward ? gtk_text_iter_forward_search(&cur, q, fl, &ms, &me, NULL)
                      : gtk_text_iter_backward_search(&cur, q, fl, &ms, &me, NULL);
    if (!ok) {
        if (forward) gtk_text_buffer_get_start_iter(app->buf, &cur);
        else gtk_text_buffer_get_end_iter(app->buf, &cur);
        ok = forward ? gtk_text_iter_forward_search(&cur, q, fl, &ms, &me, NULL)
                     : gtk_text_iter_backward_search(&cur, q, fl, &ms, &me, NULL);
    }
    if (ok) {
        gtk_text_buffer_select_range(app->buf, &ms, &me);
        gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app->text_view), &ms, 0.15, FALSE, 0.0, 0.0);
        update_status(app);
        update_edit_sensitivity(app);
        if (app->show_line_nums) gtk_widget_queue_draw(app->text_view);
    }
    return ok;
}

static void on_search_find(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Find", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Find Next", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 12);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(en), app->last_find);
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);
    gtk_widget_set_size_request(en, 240, -1);
    gtk_box_pack_start(GTK_BOX(row), gtk_label_new("Find what:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), en, TRUE, TRUE, 0);
    GtkWidget *chk = gtk_check_button_new_with_label("Match case");
    gtk_box_pack_start(GTK_BOX(vb), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), chk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *q = gtk_entry_get_text(GTK_ENTRY(en));
        if (q && q[0]) {
            snprintf(app->last_find, sizeof(app->last_find), "%.255s", q);
            if (!do_find_step(app, app->last_find, true, gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(chk)))) {
                GtkWidget *nf = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
                    GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "Cannot find \"%s\"", app->last_find);
                gtk_dialog_run(GTK_DIALOG(nf));
                gtk_widget_destroy(nf);
            }
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_search_next(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    if (!app->last_find[0]) { on_search_find(NULL, app); return; }
    do_find_step(app, app->last_find, true, false);
}

static void on_search_replace(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Replace", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Replace Next", 1, "Replace All", 2, "Close", GTK_RESPONSE_CANCEL, NULL);
    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *grid = gtk_grid_new();
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);

    GtkWidget *ef = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ef), app->last_find);
    gtk_widget_set_size_request(ef, 240, -1);
    GtkWidget *er = gtk_entry_new();
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Find what:"),    0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), ef,                             1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Replace with:"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), er,                             1, 1, 1, 1);
    gtk_box_pack_start(GTK_BOX(ca), grid, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    gint resp;
    while ((resp = gtk_dialog_run(GTK_DIALOG(dlg))) == 1 || resp == 2) {
        const char *q = gtk_entry_get_text(GTK_ENTRY(ef));
        const char *r = gtk_entry_get_text(GTK_ENTRY(er));
        if (!q || !q[0]) continue;
        snprintf(app->last_find, sizeof(app->last_find), "%.255s", q);
        if (resp == 1) {
            GtkTextIter s, e;
            if (gtk_text_buffer_get_selection_bounds(app->buf, &s, &e)) {
                gchar *sel = gtk_text_buffer_get_text(app->buf, &s, &e, FALSE);
                if (sel && strcasecmp(sel, q) == 0) {
                    gtk_text_buffer_delete(app->buf, &s, &e);
                    gtk_text_buffer_insert(app->buf, &s, r ? r : "", -1);
                    undo_push(app);
                }
                g_free(sel);
            }
            do_find_step(app, q, true, false);
        } else {
            GtkTextIter cur, ms, me;
            gtk_text_buffer_get_start_iter(app->buf, &cur);
            int cnt = 0;
            while (gtk_text_iter_forward_search(&cur, q, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, NULL)) {
                gtk_text_buffer_delete(app->buf, &ms, &me);
                gtk_text_buffer_insert(app->buf, &ms, r ? r : "", -1);
                cur = ms;
                if (++cnt > 5000) break;
            }
            if (cnt > 0) undo_push(app);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_search_goto(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Go To Line", GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        "Go To", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 12);
    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(en), "1");
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);
    gtk_box_pack_start(GTK_BOX(vb), gtk_label_new("Line number:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        int ln = atoi(gtk_entry_get_text(GTK_ENTRY(en)));
        if (ln < 1) ln = 1;
        GtkTextIter it;
        gtk_text_buffer_get_iter_at_line(app->buf, &it, ln - 1);
        gtk_text_buffer_place_cursor(app->buf, &it);
        gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(app->text_view), &it, 0.15, FALSE, 0.0, 0.0);
        update_status(app);
        if (app->show_line_nums) gtk_widget_queue_draw(app->text_view);
    }
    gtk_widget_destroy(dlg);
}

/* ==================== VIEW & HELP CALLBACKS ==================== */
static void on_view_zoom_in(GtkMenuItem *mi, gpointer d)    { (void)mi; zoom_delta((NotesApp *)d,  1); }
static void on_view_zoom_out(GtkMenuItem *mi, gpointer d)   { (void)mi; zoom_delta((NotesApp *)d, -1); }
static void on_view_zoom_reset(GtkMenuItem *mi, gpointer d) { (void)mi; zoom_delta((NotesApp *)d,  0); }

static void on_view_wrap_toggled(GtkCheckMenuItem *mi, gpointer data) {
    NotesApp *app = (NotesApp *)data;
    app->word_wrap = gtk_check_menu_item_get_active(mi);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(app->text_view),
                                app->word_wrap ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
    save_prefs(app);
    if (app->show_line_nums) gtk_widget_queue_draw(app->text_view);
}

static void on_view_lines_toggled(GtkCheckMenuItem *mi, gpointer data) {
    NotesApp *app = (NotesApp *)data;
    app->show_line_nums = gtk_check_menu_item_get_active(mi);
    save_prefs(app);
    update_line_gutter(app);
}

static void on_view_status_toggled(GtkCheckMenuItem *mi, gpointer data) {
    NotesApp *app = (NotesApp *)data;
    app->show_status = gtk_check_menu_item_get_active(mi);
    if (app->show_status) gtk_widget_show(app->statusbar);
    else gtk_widget_hide(app->statusbar);
    save_prefs(app);
}

static void on_view_theme_set(GtkMenuItem *mi, gpointer data) {
    NotesApp *app = (NotesApp *)data;
    app->theme_mode = (ThemeMode)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(mi), "th-mode"));
    save_prefs(app);
    apply_css(app);
}

static void on_help_contents(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Notes Shortcuts:\n"
        "Ctrl+N: New   |   Ctrl+O: Open   |   Ctrl+S: Save   |   Ctrl+P: Print\n"
        "Ctrl+Z: Undo   |   Ctrl+F: Find   |   F3: Find Next   |   Ctrl+H: Replace\n"
        "Ctrl+G: Go To Line   |   F5: Time/Date   |   Ctrl+Scroll / Ctrl++/-: Zoom");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void on_help_about(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    NotesApp *app = (NotesApp *)data;
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Notes (hikmah-notes v%s)\n\nClassic Windows 10 style Text & Code Editor for Hikmah OS 2.0 (Zahida)\nCobra Golem Tech", HN_VER);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

/* ==================== EXACT WINDOWS NOTEPAD RIGHT-CLICK MENU ==================== */
static void on_populate_popup(GtkTextView *tv, GtkWidget *popup, gpointer data) {
    (void)tv;
    if (!GTK_IS_MENU(popup)) return;
    gtk_menu_set_reserve_toggle_size(GTK_MENU(popup), FALSE);
    NotesApp *app = (NotesApp *)data;

    GList *ch = gtk_container_get_children(GTK_CONTAINER(popup));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    bool has_sel = gtk_text_buffer_get_has_selection(app->buf);

    GtkWidget *m_undo = gtk_menu_item_new_with_mnemonic("_Undo");
    gtk_widget_set_sensitive(m_undo, app->undo_idx > 0);
    g_signal_connect(m_undo, "activate", G_CALLBACK(on_edit_undo), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(popup), m_undo);

    gtk_menu_shell_append(GTK_MENU_SHELL(popup), gtk_separator_menu_item_new());

    GtkWidget *m_cut = gtk_menu_item_new_with_mnemonic("Cu_t");
    gtk_widget_set_sensitive(m_cut, has_sel);
    g_signal_connect(m_cut, "activate", G_CALLBACK(on_edit_cut), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(popup), m_cut);

    GtkWidget *m_copy = gtk_menu_item_new_with_mnemonic("_Copy");
    gtk_widget_set_sensitive(m_copy, has_sel);
    g_signal_connect(m_copy, "activate", G_CALLBACK(on_edit_copy), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(popup), m_copy);

    GtkWidget *m_paste = gtk_menu_item_new_with_mnemonic("_Paste");
    g_signal_connect(m_paste, "activate", G_CALLBACK(on_edit_paste), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(popup), m_paste);

    GtkWidget *m_del = gtk_menu_item_new_with_mnemonic("_Delete");
    gtk_widget_set_sensitive(m_del, has_sel);
    g_signal_connect(m_del, "activate", G_CALLBACK(on_edit_delete), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(popup), m_del);

    gtk_menu_shell_append(GTK_MENU_SHELL(popup), gtk_separator_menu_item_new());

    GtkWidget *m_all = gtk_menu_item_new_with_mnemonic("Select _All");
    g_signal_connect(m_all, "activate", G_CALLBACK(on_edit_select_all), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(popup), m_all);

    gtk_widget_show_all(popup);
}

/* ==================== BUFFER & KEYBOARD EVENTS ==================== */
static void on_buf_changed(GtkTextBuffer *b, gpointer data) {
    (void)b;
    NotesApp *app = (NotesApp *)data;
    if (app->suppress_cb) return;
    app->dirty = true;
    undo_push(app);
    update_title(app);
    update_status(app);
    update_edit_sensitivity(app);
    update_line_gutter(app);
}

static void on_mark_set(GtkTextBuffer *b, const GtkTextIter *it, GtkTextMark *m, gpointer data) {
    (void)b; (void)it; (void)m;
    NotesApp *app = (NotesApp *)data;
    update_status(app);
    update_edit_sensitivity(app);
    if (app->show_line_nums && app->text_view) gtk_widget_queue_draw(app->text_view);
}

static gboolean on_scroll_zoom(GtkWidget *w, GdkEventScroll *ev, gpointer data) {
    (void)w;
    if (!(ev->state & GDK_CONTROL_MASK)) return FALSE;
    NotesApp *app = (NotesApp *)data;
    if (ev->direction == GDK_SCROLL_UP || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y < 0)) { zoom_delta(app, 1); return TRUE; }
    if (ev->direction == GDK_SCROLL_DOWN || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y > 0)) { zoom_delta(app, -1); return TRUE; }
    return FALSE;
}

static gboolean on_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    NotesApp *app = (NotesApp *)data;
    bool ctrl  = ((ev->state & GDK_CONTROL_MASK) != 0);
    bool shift = ((ev->state & GDK_SHIFT_MASK) != 0);
    guint k = ev->keyval;

    if (ctrl) {
        if (k == GDK_KEY_n || k == GDK_KEY_N) { if (shift) on_file_new_win(NULL, app); else on_file_new(NULL, app); return TRUE; }
        if (k == GDK_KEY_o || k == GDK_KEY_O) { on_file_open(NULL, app); return TRUE; }
        if (k == GDK_KEY_s || k == GDK_KEY_S) { if (shift) do_save_as(app); else do_save(app); return TRUE; }
        if (k == GDK_KEY_p || k == GDK_KEY_P) { on_file_print(NULL, app); return TRUE; }
        if (k == GDK_KEY_z || k == GDK_KEY_Z) { do_undo(app); return TRUE; }
        if (k == GDK_KEY_f || k == GDK_KEY_F) { on_search_find(NULL, app); return TRUE; }
        if (k == GDK_KEY_h || k == GDK_KEY_H) { on_search_replace(NULL, app); return TRUE; }
        if (k == GDK_KEY_g || k == GDK_KEY_G) { on_search_goto(NULL, app); return TRUE; }
        if (k == GDK_KEY_plus || k == GDK_KEY_equal || k == GDK_KEY_KP_Add) { zoom_delta(app, 1); return TRUE; }
        if (k == GDK_KEY_minus || k == GDK_KEY_KP_Subtract)                 { zoom_delta(app, -1); return TRUE; }
        if (k == GDK_KEY_0 || k == GDK_KEY_KP_0)                            { zoom_delta(app, 0); return TRUE; }
    } else if (k == GDK_KEY_F3) { on_search_next(NULL, app); return TRUE; }
    else if (k == GDK_KEY_F5)   { on_edit_time_date(NULL, app); return TRUE; }
    else if (k == GDK_KEY_F1)   { on_help_contents(NULL, app); return TRUE; }
    return FALSE;
}

static gboolean on_win_delete(GtkWidget *w, GdkEvent *ev, gpointer data) {
    (void)w; (void)ev;
    return confirm_unsaved((NotesApp *)data) ? FALSE : TRUE;
}

/* ==================== MENU BAR BUILDER ==================== */
static GtkWidget *add_mi(GtkWidget *menu, const char *lbl, GCallback cb, gpointer data) {
    GtkWidget *mi;
    const char *tab = strchr(lbl, '\t');
    if (tab) {
        mi = gtk_menu_item_new();
        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
        char left[128];
        size_t n = (size_t)(tab - lbl);
        if (n >= sizeof(left)) n = sizeof(left) - 1;
        memcpy(left, lbl, n); left[n] = '\0';
        GtkWidget *l1 = gtk_label_new_with_mnemonic(left);
        gtk_label_set_xalign(GTK_LABEL(l1), 0.0f);
        gtk_label_set_single_line_mode(GTK_LABEL(l1), TRUE);
        GtkWidget *l2 = gtk_label_new(tab + 1);
        gtk_label_set_xalign(GTK_LABEL(l2), 1.0f);
        gtk_label_set_single_line_mode(GTK_LABEL(l2), TRUE);
        gtk_style_context_add_class(gtk_widget_get_style_context(l2), "notes-accel");
        gtk_box_pack_start(GTK_BOX(hb), l1, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(hb), l2, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(mi), hb);
    } else {
        mi = gtk_menu_item_new_with_mnemonic(lbl);
    }
    if (cb) g_signal_connect(mi, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static GtkWidget *build_menubar(NotesApp *app) {
    GtkWidget *mb = gtk_menu_bar_new();

    /* File */
    GtkWidget *m_file = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m_file), FALSE);
    GtkWidget *i_file = gtk_menu_item_new_with_mnemonic("_File");
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(i_file), m_file);
    add_mi(m_file, "_New\tCtrl+N",              G_CALLBACK(on_file_new),        app);
    add_mi(m_file, "New _Window\tCtrl+Shift+N", G_CALLBACK(on_file_new_win),    app);
    add_mi(m_file, "_Open...\tCtrl+O",          G_CALLBACK(on_file_open),       app);
    add_mi(m_file, "_Save\tCtrl+S",             G_CALLBACK(on_file_save),       app);
    add_mi(m_file, "Save _As...",               G_CALLBACK(on_file_save_as),    app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_file), gtk_separator_menu_item_new());
    add_mi(m_file, "Page Set_up...",            G_CALLBACK(on_file_page_setup), app);
    add_mi(m_file, "_Print...\tCtrl+P",         G_CALLBACK(on_file_print),      app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_file), gtk_separator_menu_item_new());
    add_mi(m_file, "E_xit",                     G_CALLBACK(on_file_exit),       app);
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), i_file);

    /* Edit */
    GtkWidget *m_edit = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m_edit), FALSE);
    GtkWidget *i_edit = gtk_menu_item_new_with_mnemonic("_Edit");
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(i_edit), m_edit);
    app->mi_undo = add_mi(m_edit, "_Undo\tCtrl+Z", G_CALLBACK(on_edit_undo),       app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_edit), gtk_separator_menu_item_new());
    app->mi_cut  = add_mi(m_edit, "Cu_t\tCtrl+X",  G_CALLBACK(on_edit_cut),        app);
    app->mi_copy = add_mi(m_edit, "_Copy\tCtrl+C", G_CALLBACK(on_edit_copy),       app);
    add_mi(m_edit, "_Paste\tCtrl+V",               G_CALLBACK(on_edit_paste),      app);
    app->mi_del  = add_mi(m_edit, "_Delete\tDel",  G_CALLBACK(on_edit_delete),     app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_edit), gtk_separator_menu_item_new());
    add_mi(m_edit, "Select _All\tCtrl+A",          G_CALLBACK(on_edit_select_all), app);
    add_mi(m_edit, "Time/_Date\tF5",               G_CALLBACK(on_edit_time_date),  app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_edit), gtk_separator_menu_item_new());
    add_mi(m_edit, "_Font...",                     G_CALLBACK(on_edit_font),       app);
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), i_edit);

    /* Search */
    GtkWidget *m_srch = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m_srch), FALSE);
    GtkWidget *i_srch = gtk_menu_item_new_with_mnemonic("_Search");
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(i_srch), m_srch);
    add_mi(m_srch, "_Search...\tCtrl+F",  G_CALLBACK(on_search_find),    app);
    add_mi(m_srch, "Search _next\tF3",    G_CALLBACK(on_search_next),    app);
    add_mi(m_srch, "_Replace...\tCtrl+H", G_CALLBACK(on_search_replace), app);
    add_mi(m_srch, "_Go To...\tCtrl+G",   G_CALLBACK(on_search_goto),    app);
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), i_srch);

    /* View */
    GtkWidget *m_view = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m_view), TRUE);
    GtkWidget *i_view = gtk_menu_item_new_with_mnemonic("_View");
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(i_view), m_view);
    add_mi(m_view, "Zoom _In\tCtrl++",              G_CALLBACK(on_view_zoom_in),    app);
    add_mi(m_view, "Zoom _Out\tCtrl+-",             G_CALLBACK(on_view_zoom_out),   app);
    add_mi(m_view, "_Restore Default Zoom\tCtrl+0", G_CALLBACK(on_view_zoom_reset), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_view), gtk_separator_menu_item_new());

    app->mi_wrap = gtk_check_menu_item_new_with_mnemonic("_Wrap long lines");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(app->mi_wrap), app->word_wrap);
    g_signal_connect(app->mi_wrap, "toggled", G_CALLBACK(on_view_wrap_toggled), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_view), app->mi_wrap);

    app->mi_lines = gtk_check_menu_item_new_with_mnemonic("Show _Line Numbers");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(app->mi_lines), app->show_line_nums);
    g_signal_connect(app->mi_lines, "toggled", G_CALLBACK(on_view_lines_toggled), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_view), app->mi_lines);

    app->mi_status = gtk_check_menu_item_new_with_mnemonic("_Status Bar");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(app->mi_status), app->show_status);
    g_signal_connect(app->mi_status, "toggled", G_CALLBACK(on_view_status_toggled), app);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_view), app->mi_status);
    gtk_menu_shell_append(GTK_MENU_SHELL(m_view), gtk_separator_menu_item_new());

    GtkWidget *t_sys = add_mi(m_view, "Theme: S_ystem", G_CALLBACK(on_view_theme_set), app);
    GtkWidget *t_lt  = add_mi(m_view, "Theme: _Light",  G_CALLBACK(on_view_theme_set), app);
    GtkWidget *t_dk  = add_mi(m_view, "Theme: _Dark",   G_CALLBACK(on_view_theme_set), app);
    g_object_set_data(G_OBJECT(t_sys), "th-mode", GINT_TO_POINTER(TH_SYSTEM));
    g_object_set_data(G_OBJECT(t_lt),  "th-mode", GINT_TO_POINTER(TH_LIGHT));
    g_object_set_data(G_OBJECT(t_dk),  "th-mode", GINT_TO_POINTER(TH_DARK));
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), i_view);

    /* Help */
    GtkWidget *m_help = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(m_help), FALSE);
    GtkWidget *i_help = gtk_menu_item_new_with_mnemonic("_Help");
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(i_help), m_help);
    add_mi(m_help, "_Contents\tF1", G_CALLBACK(on_help_contents), app);
    add_mi(m_help, "_About Notes",  G_CALLBACK(on_help_about),    app);
    gtk_menu_shell_append(GTK_MENU_SHELL(mb), i_help);

    return mb;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    NotesApp app;
    memset(&app, 0, sizeof(app));
    app.undo_top = -1;
    app.undo_idx = -1;

    const char *hd = g_get_home_dir();
    snprintf(app.home_dir,  sizeof(app.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(app.conf_path, sizeof(app.conf_path), "%s/.config/hikmah/notes.conf", app.home_dir);
    snprintf(app.sys_conf,  sizeof(app.sys_conf),  "%s/.config/hikmah/taskbar.conf", app.home_dir);
    read_sys_theme(&app);
    load_prefs(&app);

    app.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(app.win, "notes-win");
    gtk_window_set_default_size(GTK_WINDOW(app.win), 780, 520);
    gtk_widget_set_size_request(app.win, 260, 165);
    gtk_window_set_icon_name(GTK_WINDOW(app.win), "accessories-text-editor");
    g_signal_connect(app.win, "delete-event",    G_CALLBACK(on_win_delete), &app);
    g_signal_connect(app.win, "destroy",         G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(app.win, "key-press-event", G_CALLBACK(on_key_press),  &app);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    app.menubar = build_menubar(&app);
    gtk_box_pack_start(GTK_BOX(vbox), app.menubar, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sc));
    if (vadj) g_signal_connect(vadj, "value-changed", G_CALLBACK(on_vadj_changed), &app);

    app.text_view = gtk_text_view_new();
    gtk_widget_set_name(app.text_view, "notes-editor");
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(app.text_view),
                                app.word_wrap ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(app.text_view), 8);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(app.text_view), 8);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(app.text_view), 4);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(app.text_view), 4);
    gtk_widget_add_events(app.text_view, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(app.text_view, "scroll-event",   G_CALLBACK(on_scroll_zoom),    &app);
    g_signal_connect(app.text_view, "populate-popup", G_CALLBACK(on_populate_popup), &app);
    g_signal_connect_after(app.text_view, "draw",     G_CALLBACK(on_tv_draw_after),  &app);

    app.buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(app.text_view));
    g_signal_connect(app.buf, "changed",  G_CALLBACK(on_buf_changed), &app);
    g_signal_connect(app.buf, "mark-set", G_CALLBACK(on_mark_set),    &app);
    gtk_container_add(GTK_CONTAINER(sc), app.text_view);
    gtk_box_pack_start(GTK_BOX(vbox), sc, TRUE, TRUE, 0);

    app.statusbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(app.statusbar), "notes-status");
    app.st_pos  = gtk_label_new("Ln 1, Col 1   |   Lines: 1   |   Chars: 0");
    app.st_zoom = gtk_label_new("100%");
    app.st_eol  = gtk_label_new("Unix (LF)");
    app.st_enc  = gtk_label_new("UTF-8");
    gtk_label_set_xalign(GTK_LABEL(app.st_pos), 0.0f);

    GtkWidget *s1 = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    GtkWidget *s2 = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    GtkWidget *s3 = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(s1), "notes-status-sep");
    gtk_style_context_add_class(gtk_widget_get_style_context(s2), "notes-status-sep");
    gtk_style_context_add_class(gtk_widget_get_style_context(s3), "notes-status-sep");

    gtk_box_pack_start(GTK_BOX(app.statusbar), app.st_pos, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(app.statusbar), app.st_enc,   FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(app.statusbar), s3,           FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.statusbar), app.st_eol,   FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(app.statusbar), s2,           FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(app.statusbar), app.st_zoom,  FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(app.statusbar), s1,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), app.statusbar, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(app.win), vbox);
    apply_css(&app);
    undo_push(&app);
    update_title(&app);
    update_status(&app);
    update_edit_sensitivity(&app);
    update_line_gutter(&app);

    gtk_widget_show_all(app.win);
    if (!app.show_status) gtk_widget_hide(app.statusbar);

    if (argc > 1 && argv[1][0]) {
        if (!open_file(&app, argv[1])) {
            snprintf(app.file_path, sizeof(app.file_path), "%.1023s", argv[1]);
            update_title(&app);
        }
    }

    gtk_widget_grab_focus(app.text_view);
    g_timeout_add(700, on_sys_poll, &app);
    gtk_main();
    undo_clear(&app);
    return 0;
}
