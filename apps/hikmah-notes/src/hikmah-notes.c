/*
 * Hikmah Notes v1.0.0 — Samsung Notes Home (Documents Albums + 30-Day Recycle Bin)
 *                       + Full-Fledged Notepad & Code Editor (HTML/C/Python/TXT)
 */

#define _GNU_SOURCE
#include "notes_core.h"

#include <ctype.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_UNDO_STEPS 80

typedef struct {
    GtkWidget *win;
    GtkWidget *root_stack; /* "home" | "trash" | "editor" */
    GtkCssProvider *css_prov;

    char home_dir[512];
    HnPrefs prefs;
    bool sys_dark;
    char accent_hex[16];
    time_t sys_conf_mtime;

    /* Home: Albums & Notes (ONLY from ~/Documents) */
    HnAlbum albums[HN_MAX_ALBUMS];
    int album_cnt;
    HnNoteItem notes[HN_MAX_NOTES];
    int note_cnt;
    char active_rel_dir[384];
    char search_query[128];

    GtkWidget *home_search_entry;
    GtkWidget *home_album_box;
    GtkWidget *home_notes_flow;
    GtkWidget *home_count_lbl;
    GtkWidget *home_trash_btn;
    GtkWidget *home_theme_btn;
    GtkWidget *home_toast_lbl;

    /* Recycle Bin */
    HnTrashItem trash_items[HN_MAX_TRASH];
    int trash_cnt;
    GtkWidget *trash_list_box;
    GtkWidget *trash_count_lbl;
    GtkWidget *trash_empty_btn;
    GtkWidget *trash_theme_btn;

    /* Editor */
    char cur_file_path[768];
    bool dirty;
    bool suppress_buf_cb;
    GtkWidget *ed_title_lbl;
    GtkWidget *ed_path_lbl;
    GtkWidget *ed_wrap_btn;
    GtkWidget *ed_mono_btn;
    GtkWidget *ed_html_btn;
    GtkWidget *ed_theme_btn;
    GtkWidget *ed_find_bar;
    GtkWidget *ed_find_entry;
    GtkWidget *ed_repl_entry;
    GtkWidget *ed_text_view;
    GtkTextBuffer *ed_buf;
    GtkWidget *ed_status_left;
    GtkWidget *ed_status_right;

    /* Undo / Redo Ring */
    char *undo_stack[MAX_UNDO_STEPS];
    int undo_top;
    int undo_idx;
} HikmahNotes;

static volatile sig_atomic_t g_reload_sys = 0;
static void on_sigusr1(int sig) { (void)sig; g_reload_sys = 1; }

static void hn_apply_css(HikmahNotes *hn);
static void hn_refresh_home(HikmahNotes *hn);
static void hn_refresh_trash(HikmahNotes *hn);
static void hn_update_editor_header(HikmahNotes *hn);
static void hn_update_status_bar(HikmahNotes *hn);
static bool hn_open_file_in_editor(HikmahNotes *hn, const char *abs_path);

/* ==================== THEME & CSS ENGINE ==================== */
static bool hn_effective_dark(const HikmahNotes *hn) {
    if (hn->prefs.theme_mode == HN_THEME_LIGHT) return false;
    if (hn->prefs.theme_mode == HN_THEME_DARK)  return true;
    return hn->sys_dark;
}

static const char *hn_theme_btn_label(HnThemeMode m) {
    if (m == HN_THEME_LIGHT) return "Light";
    if (m == HN_THEME_DARK)  return "Dark";
    return "System";
}

static void hn_sync_theme_buttons(HikmahNotes *hn) {
    char lbl[32];
    snprintf(lbl, sizeof(lbl), "Theme: %s", hn_theme_btn_label(hn->prefs.theme_mode));
    if (hn->home_theme_btn)  gtk_button_set_label(GTK_BUTTON(hn->home_theme_btn),  lbl);
    if (hn->trash_theme_btn) gtk_button_set_label(GTK_BUTTON(hn->trash_theme_btn), lbl);
    if (hn->ed_theme_btn)    gtk_button_set_label(GTK_BUTTON(hn->ed_theme_btn),    lbl);
}

static void hn_apply_css(HikmahNotes *hn) {
    bool dk = hn_effective_dark(hn);
    const char *win_bg   = dk ? "#0b0d12" : "#f5f7fb";
    const char *bar_bg   = dk ? "#12151d" : "#ffffff";
    const char *card_bg  = dk ? "#161a24" : "#ffffff";
    const char *card_hov = dk ? "#1d2230" : "#f0f4fa";
    const char *ed_bg    = dk ? "#0f1219" : "#ffffff";
    const char *fg       = dk ? "#edf2f8" : "#161a22";
    const char *fg_sub   = dk ? "#8c96a8" : "#5e6a7c";
    const char *bdr      = dk ? "#242a38" : "#dce3ee";
    const char *btn_bg   = dk ? "#1c212e" : "#eef2f8";
    const char *btn_hov  = dk ? "#262d3f" : "#e1e8f2";
    const char *accent   = hn->accent_hex[0] ? hn->accent_hex : HN_DEFAULT_ACCENT;
    const char *font_fam = hn->prefs.mono_mode ? "\"DejaVu Sans Mono\", \"Liberation Mono\", monospace"
                                               : "\"DejaVu Sans\", \"Noto Sans\", sans-serif";
    int pt = (hn->prefs.font_pt >= 8 && hn->prefs.font_pt <= 40) ? hn->prefs.font_pt : 13;

    gchar *css = g_strdup_printf(
        "#hikmah-notes-win { background-color: %s; color: %s; background-image: none; }\n"
        "#hikmah-notes-win button { background-image: none; text-shadow: none; -gtk-icon-shadow: none; outline: none; box-shadow: none; }\n"
        ".hn-topbar { background-color: %s; border-bottom: 1px solid %s; padding: 8px 14px; }\n"
        ".hn-title { font-size: 19px; font-weight: 800; color: %s; }\n"
        ".hn-sub { font-size: 11.5px; color: %s; }\n"
        ".hn-btn { background-color: %s; color: %s; border: 1px solid %s; border-radius: 10px; padding: 6px 12px; font-size: 12.5px; font-weight: 600; }\n"
        ".hn-btn:hover { background-color: %s; border-color: %s; }\n"
        ".hn-btn.primary { background-color: %s; color: #ffffff; border-color: %s; }\n"
        ".hn-btn.primary:hover { opacity: 0.90; }\n"
        ".hn-btn.danger { color: #ef4444; }\n"
        ".hn-btn.danger:hover { background-color: #dc2626; color: #ffffff; border-color: #dc2626; }\n"
        ".hn-btn.active { background-color: %s; color: #ffffff; border-color: %s; }\n"
        ".hn-mini-btn { background-color: transparent; color: %s; border: 1px solid transparent; border-radius: 8px; padding: 3px 8px; font-size: 11.5px; font-weight: 600; }\n"
        ".hn-mini-btn:hover { background-color: %s; color: %s; border-color: %s; }\n"
        ".hn-mini-btn.danger:hover { background-color: #dc2626; color: #ffffff; border-color: #dc2626; }\n"
        ".hn-entry { background-color: %s; color: %s; border: 1px solid %s; border-radius: 10px; padding: 6px 12px; font-size: 13px; }\n"
        ".hn-entry:focus { border-color: %s; }\n"
        ".hn-album-bar { padding: 10px 14px 4px 14px; }\n"
        ".hn-album-card { background-color: %s; color: %s; border: 1px solid %s; border-radius: 14px; padding: 8px 14px; font-size: 13px; font-weight: 600; }\n"
        ".hn-album-card:hover { background-color: %s; border-color: %s; }\n"
        ".hn-album-card.active { background-color: %s; color: #ffffff; border-color: %s; }\n"
        ".hn-note-card { background-color: %s; border: 1px solid %s; border-radius: 16px; padding: 12px 14px; }\n"
        ".hn-note-card:hover { background-color: %s; border-color: %s; }\n"
        ".hn-note-open { background-color: transparent; border: none; padding: 0; }\n"
        ".hn-note-title { font-size: 14.5px; font-weight: 700; color: %s; }\n"
        ".hn-note-snip { font-size: 12px; color: %s; }\n"
        ".hn-note-meta { font-size: 11px; color: %s; }\n"
        ".hn-badge { background-color: %s; color: #ffffff; border-radius: 6px; padding: 2px 6px; font-size: 10px; font-weight: 700; }\n"
        ".hn-timer-badge { background-color: #d97706; color: #ffffff; border-radius: 8px; padding: 3px 8px; font-size: 11px; font-weight: 700; }\n"
        ".hn-findbar { background-color: %s; border-bottom: 1px solid %s; padding: 6px 14px; }\n"
        "#hn-editor-view, #hn-editor-view text { background-color: %s; color: %s; caret-color: %s; font-family: %s; font-size: %dpt; }\n"
        "#hn-editor-view text selection { background-color: %s; color: #ffffff; }\n"
        ".hn-statusbar { background-color: %s; border-top: 1px solid %s; padding: 5px 14px; font-size: 11.5px; color: %s; }\n"
        ".hn-toast { font-size: 12px; font-weight: 600; color: %s; }\n",
        win_bg, fg,
        bar_bg, bdr,
        fg, fg_sub,
        btn_bg, fg, bdr,
        btn_hov, accent,
        accent, accent,
        accent, accent,
        fg_sub, btn_hov, fg, bdr,
        card_bg, fg, bdr, accent,
        card_bg, fg, bdr, card_hov, accent, accent, accent,
        card_bg, bdr, card_hov, accent,
        fg, fg_sub, fg_sub,
        accent,
        bar_bg, bdr,
        ed_bg, fg, accent, font_fam, pt,
        accent,
        bar_bg, bdr, fg_sub,
        accent
    );

    if (!hn->css_prov) {
        hn->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(hn->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 2);
        }
    }
    gtk_css_provider_load_from_data(hn->css_prov, css, -1, NULL);
    g_free(css);
    hn_sync_theme_buttons(hn);
}

static gboolean on_sys_theme_poll(gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    bool need = (g_reload_sys != 0);
    g_reload_sys = 0;
    char tpath[640];
    snprintf(tpath, sizeof(tpath), "%s/.config/hikmah/taskbar.conf", hn->home_dir);
    struct stat st;
    if (!need && stat(tpath, &st) == 0 && st.st_mtime != hn->sys_conf_mtime) need = true;
    if (need) {
        bool old_dk = hn->sys_dark;
        char old_acc[16];
        snprintf(old_acc, sizeof(old_acc), "%s", hn->accent_hex);
        hn_read_system_theme(hn->home_dir, &hn->sys_dark, hn->accent_hex, sizeof(hn->accent_hex), &hn->sys_conf_mtime);
        if (old_dk != hn->sys_dark || strcasecmp(old_acc, hn->accent_hex) != 0) hn_apply_css(hn);
    }
    return G_SOURCE_CONTINUE;
}

static void on_theme_cycle_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    hn->prefs.theme_mode = (HnThemeMode)(((int)hn->prefs.theme_mode + 1) % 3);
    hn_save_prefs(hn->home_dir, &hn->prefs);
    hn_apply_css(hn);
}

/* ==================== ABOUT & PROMPT HELPERS ==================== */
static void hn_show_toast(HikmahNotes *hn, const char *msg) {
    if (hn->home_toast_lbl) gtk_label_set_text(GTK_LABEL(hn->home_toast_lbl), msg ? msg : "");
}

static void on_about_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(hn->win), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "Hikmah Notes  v%s", HN_VER);
    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *info = gtk_label_new(
        "Samsung Notes style Folder Albums + Full-Fledged Notepad & Code Editor\n"
        "- Auto-indexes ~/Documents folders as Albums\n"
        "- Supports HTML, CSS, JS, C, Python, Markdown & all plain text files\n"
        "- Built-in 30-Day Recycle Bin with Restore & Auto-Cleanup\n"
        "- Ctrl+Scroll / Ctrl+ / Ctrl- Zoom, Word Wrap, Find & Replace, Undo/Redo\n\n"
        "Hikmah OS 2.0 (Zahida)  |  Cobra Golem Tech");
    gtk_label_set_line_wrap(GTK_LABEL(info), TRUE);
    gtk_box_pack_start(GTK_BOX(ca), info, FALSE, FALSE, 6);
    gtk_widget_show_all(ca);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static bool hn_prompt_text(HikmahNotes *hn, const char *title, const char *prompt,
                           const char *initial, char *out, size_t out_sz) {
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        title, GTK_WINDOW(hn->win), GTK_DIALOG_MODAL,
        "Cancel", GTK_RESPONSE_CANCEL, "OK", GTK_RESPONSE_OK, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 14);
    GtkWidget *pl = gtk_label_new(prompt);
    gtk_label_set_xalign(GTK_LABEL(pl), 0.0f);
    GtkWidget *en = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(en), initial ? initial : "");
    gtk_entry_set_activates_default(GTK_ENTRY(en), TRUE);
    gtk_widget_set_size_request(en, 320, -1);
    gtk_box_pack_start(GTK_BOX(vb), pl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), en, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    bool ok = false;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        const char *txt = gtk_entry_get_text(GTK_ENTRY(en));
        if (txt && txt[0]) { snprintf(out, out_sz, "%s", txt); ok = true; }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

/* ==================== OS-WIDE FILE CLIPBOARD (COPY / PASTE ANYWHERE IN OS!) ==================== */
static void clip_get_cb(GtkClipboard *cb, GtkSelectionData *sel, guint info, gpointer udata) {
    (void)cb;
    const char *path = (const char *)udata;
    if (!path || !path[0]) return;
    gchar *uri = g_filename_to_uri(path, NULL, NULL);
    if (!uri) return;

    if (info == 1) {
        gchar *payload = g_strdup_printf("copy\n%s", uri);
        gtk_selection_data_set(sel, gdk_atom_intern("x-special/gnome-copied-files", FALSE),
                               8, (const guchar *)payload, (gint)strlen(payload));
        g_free(payload);
    } else if (info == 2) {
        gchar *payload = g_strdup_printf("%s\r\n", uri);
        gtk_selection_data_set(sel, gdk_atom_intern("text/uri-list", FALSE),
                               8, (const guchar *)payload, (gint)strlen(payload));
        g_free(payload);
    } else {
        size_t len = 0;
        char *txt = hn_read_file_text(path, &len);
        if (txt) { gtk_selection_data_set_text(sel, txt, (gint)len); free(txt); }
        else gtk_selection_data_set_text(sel, path, -1);
    }
    g_free(uri);
}

static void clip_clear_cb(GtkClipboard *cb, gpointer udata) { (void)cb; g_free(udata); }

static void hn_copy_note_oswide(HikmahNotes *hn, const char *abs_path) {
    static const GtkTargetEntry targets[] = {
        { (gchar *)"x-special/gnome-copied-files", 0, 1 },
        { (gchar *)"text/uri-list",                0, 2 },
        { (gchar *)"UTF8_STRING",                  0, 3 },
        { (gchar *)"text/plain",                   0, 3 }
    };
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (cb) {
        gtk_clipboard_set_with_data(cb, targets, 4, clip_get_cb, clip_clear_cb, g_strdup(abs_path));
        gtk_clipboard_store(cb);
    }
    const char *base = strrchr(abs_path, '/');
    char msg[320];
    snprintf(msg, sizeof(msg), "Copied \"%s\" — paste anywhere in OS or Notes!", base ? base + 1 : abs_path);
    hn_show_toast(hn, msg);
}

static void hn_get_active_album_dir(const HikmahNotes *hn, char *out, size_t out_sz) {
    if (hn->active_rel_dir[0] && strcmp(hn->active_rel_dir, "*") != 0)
        snprintf(out, out_sz, "%s/Documents/%s", hn->home_dir, hn->active_rel_dir);
    else
        snprintf(out, out_sz, "%s/Documents", hn->home_dir);
}

static void on_home_paste_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (!cb) return;

    char dst_dir[768];
    hn_get_active_album_dir(hn, dst_dir, sizeof(dst_dir));
    int pasted = 0;

    GtkSelectionData *sd = gtk_clipboard_wait_for_contents(cb, gdk_atom_intern("text/uri-list", FALSE));
    if (sd) {
        gchar **uris = gtk_selection_data_get_uris(sd);
        if (uris) {
            for (int i = 0; uris[i] != NULL; i++) {
                gchar *fpath = g_filename_from_uri(uris[i], NULL, NULL);
                if (fpath) { if (hn_copy_file_to_dir(fpath, dst_dir, NULL, 0)) pasted++; g_free(fpath); }
            }
            g_strfreev(uris);
        }
        gtk_selection_data_free(sd);
    } else {
        sd = gtk_clipboard_wait_for_contents(cb, gdk_atom_intern("x-special/gnome-copied-files", FALSE));
        if (sd) {
            gint len = gtk_selection_data_get_length(sd);
            const guchar *raw = gtk_selection_data_get_data(sd);
            if (raw && len > 0) {
                char *copy = g_strndup((const gchar *)raw, (gsize)len);
                char *sv = NULL, *ln = strtok_r(copy, "\r\n", &sv);
                while (ln) {
                    if (strncmp(ln, "file://", 7) == 0) {
                        gchar *fpath = g_filename_from_uri(ln, NULL, NULL);
                        if (fpath) { if (hn_copy_file_to_dir(fpath, dst_dir, NULL, 0)) pasted++; g_free(fpath); }
                    }
                    ln = strtok_r(NULL, "\r\n", &sv);
                }
                g_free(copy);
            }
            gtk_selection_data_free(sd);
        }
    }

    if (pasted > 0) {
        hn_refresh_home(hn);
        char msg[128];
        snprintf(msg, sizeof(msg), "Pasted %d note%s into %s", pasted, pasted == 1 ? "" : "s",
                 (hn->active_rel_dir[0] && strcmp(hn->active_rel_dir, "*") != 0) ? hn->active_rel_dir : "Documents");
        hn_show_toast(hn, msg);
    } else {
        hn_show_toast(hn, "Clipboard has no file to paste.");
    }
}

/* ==================== UNDO / REDO SNAPSHOT RING ==================== */
static void hn_undo_clear(HikmahNotes *hn) {
    for (int i = 0; i < MAX_UNDO_STEPS; i++) { free(hn->undo_stack[i]); hn->undo_stack[i] = NULL; }
    hn->undo_top = -1;
    hn->undo_idx = -1;
}

static char *hn_get_editor_text(HikmahNotes *hn) {
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(hn->ed_buf, &s, &e);
    return gtk_text_buffer_get_text(hn->ed_buf, &s, &e, FALSE);
}

static void hn_undo_push(HikmahNotes *hn) {
    gchar *txt = hn_get_editor_text(hn);
    if (!txt) return;
    if (hn->undo_idx >= 0 && hn->undo_stack[hn->undo_idx] && strcmp(hn->undo_stack[hn->undo_idx], txt) == 0) {
        g_free(txt);
        return;
    }
    for (int i = hn->undo_idx + 1; i <= hn->undo_top; i++) { free(hn->undo_stack[i]); hn->undo_stack[i] = NULL; }
    if (hn->undo_idx + 1 >= MAX_UNDO_STEPS) {
        free(hn->undo_stack[0]);
        memmove(&hn->undo_stack[0], &hn->undo_stack[1], sizeof(char *) * (MAX_UNDO_STEPS - 1));
        hn->undo_idx = MAX_UNDO_STEPS - 2;
    }
    hn->undo_idx++;
    hn->undo_top = hn->undo_idx;
    hn->undo_stack[hn->undo_idx] = strdup(txt);
    g_free(txt);
}

static void hn_undo_step(HikmahNotes *hn, int delta) {
    int target = hn->undo_idx + delta;
    if (target < 0 || target > hn->undo_top || !hn->undo_stack[target]) return;
    hn->undo_idx = target;
    hn->suppress_buf_cb = true;
    gtk_text_buffer_set_text(hn->ed_buf, hn->undo_stack[target], -1);
    hn->suppress_buf_cb = false;
    hn->dirty = true;
    hn_update_editor_header(hn);
    hn_update_status_bar(hn);
}

/* ==================== EDITOR FILE OPERATIONS ==================== */
static bool hn_save_as_dialog(HikmahNotes *hn);

static bool hn_save_current(HikmahNotes *hn) {
    if (!hn->cur_file_path[0]) return hn_save_as_dialog(hn);
    gchar *txt = hn_get_editor_text(hn);
    if (!txt) return false;
    bool ok = hn_write_file_text(hn->cur_file_path, txt, strlen(txt));
    g_free(txt);
    if (ok) {
        hn->dirty = false;
        hn_update_editor_header(hn);
    }
    return ok;
}

static bool hn_save_as_dialog(HikmahNotes *hn) {
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Save Note As (Save inside Documents to show in Home Albums)",
        GTK_WINDOW(hn->win), GTK_FILE_CHOOSER_ACTION_SAVE,
        "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);

    char def_dir[768];
    if (hn->cur_file_path[0]) {
        snprintf(def_dir, sizeof(def_dir), "%s", hn->cur_file_path);
        char *sl = strrchr(def_dir, '/');
        if (sl) *sl = '\0';
        const char *base = strrchr(hn->cur_file_path, '/');
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), def_dir);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), base ? base + 1 : "untitled.txt");
    } else {
        hn_get_active_album_dir(hn, def_dir, sizeof(def_dir));
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), def_dir);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), "untitled.txt");
    }

    bool ok = false;
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            snprintf(hn->cur_file_path, sizeof(hn->cur_file_path), "%.767s", fn);
            g_free(fn);
            ok = hn_save_current(hn);
        }
    }
    gtk_widget_destroy(dlg);
    return ok;
}

static bool hn_confirm_discard_or_save(HikmahNotes *hn) {
    if (!hn->dirty) return true;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Unsaved Changes", GTK_WINDOW(hn->win), GTK_DIALOG_MODAL,
        "Discard", GTK_RESPONSE_NO, "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_YES, NULL);
    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *lbl = gtk_label_new("You have unsaved changes in this note.\nDo you want to save them?");
    gtk_container_set_border_width(GTK_CONTAINER(ca), 14);
    gtk_box_pack_start(GTK_BOX(ca), lbl, FALSE, FALSE, 6);
    gtk_widget_show_all(ca);
    gint resp = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    if (resp == GTK_RESPONSE_CANCEL || resp < -10) return false;
    if (resp == GTK_RESPONSE_YES) return hn_save_current(hn);
    return true;
}

static void hn_update_editor_header(HikmahNotes *hn) {
    const char *base = hn->cur_file_path[0] ? strrchr(hn->cur_file_path, '/') : NULL;
    const char *fname = base ? base + 1 : (hn->cur_file_path[0] ? hn->cur_file_path : "Untitled.txt");

    char tbuf[300];
    snprintf(tbuf, sizeof(tbuf), "%.280s%s", fname, hn->dirty ? " *" : "");
    if (hn->ed_title_lbl) gtk_label_set_text(GTK_LABEL(hn->ed_title_lbl), tbuf);

    char wtitle[320];
    snprintf(wtitle, sizeof(wtitle), "%.295s — Hikmah Notes", tbuf);
    if (hn->win) gtk_window_set_title(GTK_WINDOW(hn->win), wtitle);

    if (hn->ed_path_lbl) {
        gtk_label_set_text(GTK_LABEL(hn->ed_path_lbl),
                           hn->cur_file_path[0] ? hn->cur_file_path : "Not saved yet (Ctrl+S to save)");
    }
    if (hn->ed_html_btn) {
        if (hn_is_html_file(fname)) gtk_widget_show(hn->ed_html_btn);
        else gtk_widget_hide(hn->ed_html_btn);
    }
}

static void hn_update_status_bar(HikmahNotes *hn) {
    if (!hn->ed_buf || !hn->ed_status_left || !hn->ed_status_right) return;

    GtkTextIter it;
    gtk_text_buffer_get_iter_at_mark(hn->ed_buf, &it, gtk_text_buffer_get_insert(hn->ed_buf));
    int ln    = gtk_text_iter_get_line(&it) + 1;
    int col   = gtk_text_iter_get_line_offset(&it) + 1;
    int lines = gtk_text_buffer_get_line_count(hn->ed_buf);
    int chars = gtk_text_buffer_get_char_count(hn->ed_buf);

    int words = 0;
    gchar *txt = hn_get_editor_text(hn);
    if (txt) {
        bool in_w = false;
        for (const char *p = txt; *p; p++) {
            bool sp = isspace((unsigned char)*p);
            if (!sp && !in_w) { words++; in_w = true; }
            else if (sp) in_w = false;
        }
        g_free(txt);
    }

    char left[160], right[160], badge[16];
    hn_get_ext_badge(hn->cur_file_path[0] ? hn->cur_file_path : "note.txt", badge, sizeof(badge));
    snprintf(left, sizeof(left), "Ln %d, Col %d   |   Lines: %d   |   Chars: %d   |   Words: %d",
             ln, col, lines, chars, words);
    int zoom_pct = (hn->prefs.font_pt * 100) / 13;
    snprintf(right, sizeof(right), "%s   |   Wrap: %s   |   Zoom: %d%% (%d pt)   |   UTF-8",
             badge, hn->prefs.word_wrap ? "ON" : "OFF", zoom_pct, hn->prefs.font_pt);
    gtk_label_set_text(GTK_LABEL(hn->ed_status_left), left);
    gtk_label_set_text(GTK_LABEL(hn->ed_status_right), right);
}

static void hn_apply_editor_modes(HikmahNotes *hn) {
    if (hn->ed_text_view) {
        gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(hn->ed_text_view),
                                    hn->prefs.word_wrap ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
    }
    if (hn->ed_wrap_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(hn->ed_wrap_btn);
        if (hn->prefs.word_wrap) gtk_style_context_add_class(sc, "active");
        else gtk_style_context_remove_class(sc, "active");
    }
    if (hn->ed_mono_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(hn->ed_mono_btn);
        if (hn->prefs.mono_mode) gtk_style_context_add_class(sc, "active");
        else gtk_style_context_remove_class(sc, "active");
    }
    hn_apply_css(hn);
    hn_update_status_bar(hn);
}

static void hn_zoom_delta(HikmahNotes *hn, int delta) {
    int pt = (delta == 0) ? 13 : (hn->prefs.font_pt + delta);
    if (pt < 8) pt = 8;
    if (pt > 40) pt = 40;
    if (pt == hn->prefs.font_pt) return;
    hn->prefs.font_pt = pt;
    hn_save_prefs(hn->home_dir, &hn->prefs);
    hn_apply_css(hn);
    hn_update_status_bar(hn);
}

static bool hn_open_file_in_editor(HikmahNotes *hn, const char *abs_path) {
    if (!abs_path || !abs_path[0]) return false;
    size_t len = 0;
    char *txt = hn_read_file_text(abs_path, &len);
    if (!txt) return false;

    snprintf(hn->cur_file_path, sizeof(hn->cur_file_path), "%.767s", abs_path);
    hn->suppress_buf_cb = true;
    gtk_text_buffer_set_text(hn->ed_buf, txt, (gint)len);
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(hn->ed_buf, &start);
    gtk_text_buffer_place_cursor(hn->ed_buf, &start);
    hn->suppress_buf_cb = false;
    free(txt);

    hn->dirty = false;
    hn_undo_clear(hn);
    hn_undo_push(hn);

    hn->prefs.mono_mode = hn_is_code_ext(abs_path);
    hn_apply_editor_modes(hn);
    hn_update_editor_header(hn);
    gtk_stack_set_visible_child_name(GTK_STACK(hn->root_stack), "editor");
    gtk_widget_grab_focus(hn->ed_text_view);
    return true;
}

static void hn_new_note_in_editor(HikmahNotes *hn, const char *opt_filename) {
    if (!hn_confirm_discard_or_save(hn)) return;
    if (opt_filename && opt_filename[0]) {
        char dir[768];
        hn_get_active_album_dir(hn, dir, sizeof(dir));
        snprintf(hn->cur_file_path, sizeof(hn->cur_file_path), "%.550s/%.200s", dir, opt_filename);
        if (access(hn->cur_file_path, F_OK) != 0) {
            if (hn_is_html_file(opt_filename)) {
                const char *tpl = "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n    <meta charset=\"UTF-8\">\n    <title>New Page</title>\n</head>\n<body>\n    <h1>Hello from Hikmah Notes!</h1>\n</body>\n</html>\n";
                hn_write_file_text(hn->cur_file_path, tpl, strlen(tpl));
            } else {
                hn_write_file_text(hn->cur_file_path, "", 0);
            }
        }
        hn_open_file_in_editor(hn, hn->cur_file_path);
        return;
    }

    hn->cur_file_path[0] = '\0';
    hn->suppress_buf_cb = true;
    gtk_text_buffer_set_text(hn->ed_buf, "", 0);
    hn->suppress_buf_cb = false;
    hn->dirty = false;
    hn_undo_clear(hn);
    hn_undo_push(hn);
    hn_apply_editor_modes(hn);
    hn_update_editor_header(hn);
    gtk_stack_set_visible_child_name(GTK_STACK(hn->root_stack), "editor");
    gtk_widget_grab_focus(hn->ed_text_view);
}

/* ==================== FIND & REPLACE ==================== */
static void hn_find_step(HikmahNotes *hn, bool forward) {
    const char *q = gtk_entry_get_text(GTK_ENTRY(hn->ed_find_entry));
    if (!q || !q[0]) return;
    GtkTextIter cur, s, e, m_start, m_end;
    if (gtk_text_buffer_get_selection_bounds(hn->ed_buf, &s, &e)) cur = forward ? e : s;
    else gtk_text_buffer_get_iter_at_mark(hn->ed_buf, &cur, gtk_text_buffer_get_insert(hn->ed_buf));

    bool found = forward
        ? gtk_text_iter_forward_search(&cur, q, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &m_start, &m_end, NULL)
        : gtk_text_iter_backward_search(&cur, q, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &m_start, &m_end, NULL);

    if (!found) {
        if (forward) gtk_text_buffer_get_start_iter(hn->ed_buf, &cur);
        else gtk_text_buffer_get_end_iter(hn->ed_buf, &cur);
        found = forward
            ? gtk_text_iter_forward_search(&cur, q, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &m_start, &m_end, NULL)
            : gtk_text_iter_backward_search(&cur, q, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &m_start, &m_end, NULL);
    }
    if (found) {
        gtk_text_buffer_select_range(hn->ed_buf, &m_start, &m_end);
        gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(hn->ed_text_view), &m_start, 0.15, FALSE, 0.0, 0.0);
        hn_update_status_bar(hn);
    }
}

static void on_find_next(GtkWidget *w, gpointer d) { (void)w; hn_find_step((HikmahNotes *)d, true); }
static void on_find_prev(GtkWidget *w, gpointer d) { (void)w; hn_find_step((HikmahNotes *)d, false); }

static void on_replace_one(GtkWidget *w, gpointer d) {
    (void)w;
    HikmahNotes *hn = (HikmahNotes *)d;
    const char *q = gtk_entry_get_text(GTK_ENTRY(hn->ed_find_entry));
    const char *r = gtk_entry_get_text(GTK_ENTRY(hn->ed_repl_entry));
    if (!q || !q[0]) return;
    GtkTextIter s, e;
    if (gtk_text_buffer_get_selection_bounds(hn->ed_buf, &s, &e)) {
        gchar *sel = gtk_text_buffer_get_text(hn->ed_buf, &s, &e, FALSE);
        if (sel && strcasecmp(sel, q) == 0) {
            gtk_text_buffer_delete(hn->ed_buf, &s, &e);
            gtk_text_buffer_insert(hn->ed_buf, &s, r ? r : "", -1);
            hn_undo_push(hn);
        }
        g_free(sel);
    }
    hn_find_step(hn, true);
}

static void on_replace_all(GtkWidget *w, gpointer d) {
    (void)w;
    HikmahNotes *hn = (HikmahNotes *)d;
    const char *q = gtk_entry_get_text(GTK_ENTRY(hn->ed_find_entry));
    const char *r = gtk_entry_get_text(GTK_ENTRY(hn->ed_repl_entry));
    if (!q || !q[0]) return;

    GtkTextIter cur, ms, me;
    gtk_text_buffer_get_start_iter(hn->ed_buf, &cur);
    int cnt = 0;
    while (gtk_text_iter_forward_search(&cur, q, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &ms, &me, NULL)) {
        gtk_text_buffer_delete(hn->ed_buf, &ms, &me);
        gtk_text_buffer_insert(hn->ed_buf, &ms, r ? r : "", -1);
        cur = ms;
        if (++cnt > 5000) break;
    }
    if (cnt > 0) hn_undo_push(hn);
}

static void on_find_close(GtkWidget *w, gpointer d) {
    (void)w;
    HikmahNotes *hn = (HikmahNotes *)d;
    gtk_widget_hide(hn->ed_find_bar);
    gtk_widget_grab_focus(hn->ed_text_view);
}

/* ==================== EDITOR CALLBACKS & SHORTCUTS ==================== */
static void on_ed_buf_changed(GtkTextBuffer *buf, gpointer data) {
    (void)buf;
    HikmahNotes *hn = (HikmahNotes *)data;
    if (hn->suppress_buf_cb) return;
    hn->dirty = true;
    hn_undo_push(hn);
    hn_update_editor_header(hn);
    hn_update_status_bar(hn);
}

static void on_ed_mark_set(GtkTextBuffer *buf, const GtkTextIter *it, GtkTextMark *m, gpointer data) {
    (void)buf; (void)it; (void)m;
    hn_update_status_bar((HikmahNotes *)data);
}

static gboolean on_ed_scroll_zoom(GtkWidget *w, GdkEventScroll *ev, gpointer data) {
    (void)w;
    if (!(ev->state & GDK_CONTROL_MASK)) return FALSE;
    HikmahNotes *hn = (HikmahNotes *)data;
    if (ev->direction == GDK_SCROLL_UP || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y < 0)) {
        hn_zoom_delta(hn, 1);
        return TRUE;
    }
    if (ev->direction == GDK_SCROLL_DOWN || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y > 0)) {
        hn_zoom_delta(hn, -1);
        return TRUE;
    }
    return FALSE;
}

static void on_ed_back_home(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    if (!hn_confirm_discard_or_save(hn)) return;
    gtk_window_set_title(GTK_WINDOW(hn->win), "Hikmah Notes");
    hn_refresh_home(hn);
    gtk_stack_set_visible_child_name(GTK_STACK(hn->root_stack), "home");
}

static void on_ed_open_any(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    if (!hn_confirm_discard_or_save(hn)) return;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Open Any Text / Code File", GTK_WINDOW(hn->win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "Cancel", GTK_RESPONSE_CANCEL, "Open", GTK_RESPONSE_ACCEPT, NULL);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        gchar *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) { hn_open_file_in_editor(hn, fn); g_free(fn); }
    }
    gtk_widget_destroy(dlg);
}

static void on_ed_save_clicked(GtkWidget *b, gpointer d)   { (void)b; hn_save_current((HikmahNotes *)d); }
static void on_ed_saveas_clicked(GtkWidget *b, gpointer d) { (void)b; hn_save_as_dialog((HikmahNotes *)d); }
static void on_ed_new_clicked(GtkWidget *b, gpointer d)    { (void)b; hn_new_note_in_editor((HikmahNotes *)d, NULL); }

static void on_ed_find_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    gtk_widget_show_all(hn->ed_find_bar);
    gtk_widget_grab_focus(hn->ed_find_entry);
}

static void on_ed_wrap_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    hn->prefs.word_wrap = !hn->prefs.word_wrap;
    hn_save_prefs(hn->home_dir, &hn->prefs);
    hn_apply_editor_modes(hn);
}

static void on_ed_mono_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    hn->prefs.mono_mode = !hn->prefs.mono_mode;
    hn_save_prefs(hn->home_dir, &hn->prefs);
    hn_apply_editor_modes(hn);
}

static void on_ed_run_html(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    if (!hn_save_current(hn)) return;
    gchar *q = g_shell_quote(hn->cur_file_path);
    gchar *cmd = g_strdup_printf("xdg-open %s >/dev/null 2>&1 &", q);
    gchar *argv[] = { (gchar *)"/bin/sh", (gchar *)"-c", cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    g_free(cmd);
    g_free(q);
}

static void hn_goto_line_dialog(HikmahNotes *hn) {
    char buf[32];
    if (!hn_prompt_text(hn, "Go to Line", "Enter line number:", "1", buf, sizeof(buf))) return;
    int line = atoi(buf);
    if (line < 1) line = 1;
    GtkTextIter it;
    gtk_text_buffer_get_iter_at_line(hn->ed_buf, &it, line - 1);
    gtk_text_buffer_place_cursor(hn->ed_buf, &it);
    gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(hn->ed_text_view), &it, 0.15, FALSE, 0.0, 0.0);
    hn_update_status_bar(hn);
}

static gboolean on_win_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    HikmahNotes *hn = (HikmahNotes *)data;
    const char *pg = gtk_stack_get_visible_child_name(GTK_STACK(hn->root_stack));
    bool in_ed = (pg && strcmp(pg, "editor") == 0);
    bool ctrl  = ((ev->state & GDK_CONTROL_MASK) != 0);
    bool shift = ((ev->state & GDK_SHIFT_MASK) != 0);
    guint k = ev->keyval;

    if (!in_ed) {
        if (ctrl && (k == GDK_KEY_v || k == GDK_KEY_V) && pg && strcmp(pg, "home") == 0) {
            on_home_paste_clicked(NULL, hn);
            return TRUE;
        }
        return FALSE;
    }

    if (ctrl) {
        if (k == GDK_KEY_plus || k == GDK_KEY_equal || k == GDK_KEY_KP_Add) { hn_zoom_delta(hn, 1); return TRUE; }
        if (k == GDK_KEY_minus || k == GDK_KEY_KP_Subtract)                 { hn_zoom_delta(hn, -1); return TRUE; }
        if (k == GDK_KEY_0 || k == GDK_KEY_KP_0)                            { hn_zoom_delta(hn, 0); return TRUE; }
        if (k == GDK_KEY_s || k == GDK_KEY_S) { if (shift) hn_save_as_dialog(hn); else hn_save_current(hn); return TRUE; }
        if (k == GDK_KEY_o || k == GDK_KEY_O) { on_ed_open_any(NULL, hn); return TRUE; }
        if (k == GDK_KEY_n || k == GDK_KEY_N) { hn_new_note_in_editor(hn, NULL); return TRUE; }
        if (k == GDK_KEY_f || k == GDK_KEY_F || k == GDK_KEY_h || k == GDK_KEY_H) { on_ed_find_clicked(NULL, hn); return TRUE; }
        if (k == GDK_KEY_g || k == GDK_KEY_G) { hn_goto_line_dialog(hn); return TRUE; }
        if (k == GDK_KEY_z || k == GDK_KEY_Z) { hn_undo_step(hn, -1); return TRUE; }
        if (k == GDK_KEY_y || k == GDK_KEY_Y) { hn_undo_step(hn, 1); return TRUE; }
        if (k == GDK_KEY_w || k == GDK_KEY_W) { on_ed_back_home(NULL, hn); return TRUE; }
    } else if (k == GDK_KEY_F5) {
        char dt[64];
        hn_format_date(time(NULL), dt, sizeof(dt));
        gtk_text_buffer_insert_at_cursor(hn->ed_buf, dt, -1);
        return TRUE;
    } else if (k == GDK_KEY_Tab && !gtk_widget_get_visible(hn->ed_find_bar)) {
        gtk_text_buffer_insert_at_cursor(hn->ed_buf, "    ", 4);
        return TRUE;
    } else if (k == GDK_KEY_Escape && gtk_widget_get_visible(hn->ed_find_bar)) {
        on_find_close(NULL, hn);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_win_delete_event(GtkWidget *w, GdkEvent *ev, gpointer data) {
    (void)w; (void)ev;
    return hn_confirm_discard_or_save((HikmahNotes *)data) ? FALSE : TRUE;
}

/* ==================== HOME & RECYCLE BIN CALLBACKS ==================== */
static void on_album_clicked(GtkWidget *b, gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    const char *rel = (const char *)g_object_get_data(G_OBJECT(b), "alb-rel");
    snprintf(hn->active_rel_dir, sizeof(hn->active_rel_dir), "%s", rel ? rel : "*");
    hn_refresh_home(hn);
}

static void on_note_card_open(GtkWidget *b, gpointer data) {
    const char *path = (const char *)g_object_get_data(G_OBJECT(b), "n-path");
    if (path) hn_open_file_in_editor((HikmahNotes *)data, path);
}

static void on_note_card_rename(GtkWidget *b, gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(b), "n-path");
    if (!path) return;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    char new_name[256];
    if (hn_prompt_text(hn, "Rename Note", "New filename (include .txt, .html, .c, etc.):", base, new_name, sizeof(new_name))) {
        if (hn_rename_file_in_place(path, new_name, NULL, 0)) {
            hn_refresh_home(hn);
            hn_show_toast(hn, "Note renamed.");
        } else {
            hn_show_toast(hn, "Rename failed (file may already exist).");
        }
    }
}

static void on_note_card_copy(GtkWidget *b, gpointer data) {
    const char *path = (const char *)g_object_get_data(G_OBJECT(b), "n-path");
    if (path) hn_copy_note_oswide((HikmahNotes *)data, path);
}

static void on_note_card_delete(GtkWidget *b, gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(b), "n-path");
    if (!path) return;
    if (hn_trash_move(hn->home_dir, path)) {
        hn_refresh_home(hn);
        hn_show_toast(hn, "Moved to Recycle Bin (auto-deletes in 30 days).");
    }
}

static void on_home_new_note(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    char fname[256];
    if (hn_prompt_text(hn, "New Note / Code File",
                       "Enter filename (e.g. notes.txt, index.html, script.py):",
                       "note.txt", fname, sizeof(fname))) {
        hn_new_note_in_editor(hn, fname);
    }
}

static void on_home_new_folder(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    char dname[128];
    if (hn_prompt_text(hn, "New Album Folder", "Folder name inside Documents:", "", dname, sizeof(dname))) {
        if (strchr(dname, '/') == NULL && dname[0] != '.') {
            char base[768], full[1024];
            hn_get_active_album_dir(hn, base, sizeof(base));
            snprintf(full, sizeof(full), "%.760s/%.127s", base, dname);
            if (mkdir(full, 0755) == 0) {
                hn_refresh_home(hn);
                hn_show_toast(hn, "Folder album created in ~/Documents.");
            }
        }
    }
}

static void on_home_search_changed(GtkEntry *e, gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    snprintf(hn->search_query, sizeof(hn->search_query), "%.127s", gtk_entry_get_text(e));
    hn_refresh_home(hn);
}

static void on_open_trash_page(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    hn_refresh_trash(hn);
    gtk_stack_set_visible_child_name(GTK_STACK(hn->root_stack), "trash");
}

static void on_trash_back_home(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    hn_refresh_home(hn);
    gtk_stack_set_visible_child_name(GTK_STACK(hn->root_stack), "home");
}

static void on_trash_restore_one(GtkWidget *b, gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    const char *tid = (const char *)g_object_get_data(G_OBJECT(b), "t-id");
    if (tid && hn_trash_restore(hn->home_dir, tid, NULL, 0)) hn_refresh_trash(hn);
}

static void on_trash_delete_one(GtkWidget *b, gpointer data) {
    HikmahNotes *hn = (HikmahNotes *)data;
    const char *tid = (const char *)g_object_get_data(G_OBJECT(b), "t-id");
    if (tid && hn_trash_delete_perm(hn->home_dir, tid)) hn_refresh_trash(hn);
}

static void on_trash_empty_all(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahNotes *hn = (HikmahNotes *)data;
    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(hn->win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_YES_NO,
        "Permanently delete all %d note(s) in Recycle Bin?", hn->trash_cnt);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_YES) {
        hn_trash_empty_all(hn->home_dir);
        hn_refresh_trash(hn);
    }
    gtk_widget_destroy(dlg);
}

/* ==================== HOME & TRASH UI RENDERERS ==================== */
static void clear_container(GtkWidget *w) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(w));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
}

static void hn_refresh_home(HikmahNotes *hn) {
    hn_trash_purge_expired(hn->home_dir);
    hn_scan_documents(hn->home_dir, hn->albums, HN_MAX_ALBUMS, &hn->album_cnt,
                      hn->notes, HN_MAX_NOTES, &hn->note_cnt);
    hn->trash_cnt = hn_trash_list(hn->home_dir, hn->trash_items, HN_MAX_TRASH);

    if (hn->home_trash_btn) {
        char tb[64];
        snprintf(tb, sizeof(tb), "Recycle Bin (%d)", hn->trash_cnt);
        gtk_button_set_label(GTK_BUTTON(hn->home_trash_btn), tb);
    }

    /* Rebuild Gallery-Style Folder Albums Strip */
    clear_container(hn->home_album_box);
    for (int i = 0; i < hn->album_cnt; i++) {
        HnAlbum *al = &hn->albums[i];
        char lbl[160];
        snprintf(lbl, sizeof(lbl), "%.127s  (%d)", al->name, al->note_count);
        GtkWidget *ab = gtk_button_new_with_label(lbl);
        gtk_style_context_add_class(gtk_widget_get_style_context(ab), "hn-album-card");
        if (strcmp(hn->active_rel_dir, al->rel_path) == 0) {
            gtk_style_context_add_class(gtk_widget_get_style_context(ab), "active");
        }
        g_object_set_data_full(G_OBJECT(ab), "alb-rel", g_strdup(al->rel_path), g_free);
        g_signal_connect(ab, "clicked", G_CALLBACK(on_album_clicked), hn);
        gtk_box_pack_start(GTK_BOX(hn->home_album_box), ab, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(hn->home_album_box);

    /* Rebuild Samsung Notes Card Grid */
    clear_container(hn->home_notes_flow);
    int shown = 0;
    bool all_mode = (strcmp(hn->active_rel_dir, "*") == 0);

    for (int i = 0; i < hn->note_cnt; i++) {
        HnNoteItem *it = &hn->notes[i];
        if (!all_mode && strcmp(it->rel_dir, hn->active_rel_dir) != 0) continue;
        if (hn->search_query[0] &&
            !strcasestr(it->name, hn->search_query) &&
            !strcasestr(it->snippet, hn->search_query) &&
            !strcasestr(it->rel_dir, hn->search_query)) continue;

        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_style_context_add_class(gtk_widget_get_style_context(card), "hn-note-card");
        gtk_widget_set_size_request(card, 235, 160);

        GtkWidget *obtn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(obtn), GTK_RELIEF_NONE);
        gtk_style_context_add_class(gtk_widget_get_style_context(obtn), "hn-note-open");
        GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);

        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *tl = gtk_label_new(it->name);
        gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(tl), 18);
        gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hn-note-title");

        GtkWidget *bdg = gtk_label_new(it->ext);
        gtk_style_context_add_class(gtk_widget_get_style_context(bdg), "hn-badge");
        gtk_box_pack_start(GTK_BOX(top), tl, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(top), bdg, FALSE, FALSE, 0);

        GtkWidget *sn = gtk_label_new(it->snippet);
        gtk_label_set_xalign(GTK_LABEL(sn), 0.0f);
        gtk_label_set_yalign(GTK_LABEL(sn), 0.0f);
        gtk_label_set_line_wrap(GTK_LABEL(sn), TRUE);
        gtk_label_set_lines(GTK_LABEL(sn), 3);
        gtk_label_set_ellipsize(GTK_LABEL(sn), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(sn), "hn-note-snip");

        char dbuf[48], sbuf[32], meta[256];
        hn_format_date(it->mtime, dbuf, sizeof(dbuf));
        hn_format_size(it->size_bytes, sbuf, sizeof(sbuf));
        if (all_mode && it->rel_dir[0]) snprintf(meta, sizeof(meta), "%.80s  |  %s  |  %s", it->rel_dir, dbuf, sbuf);
        else snprintf(meta, sizeof(meta), "%s  |  %s", dbuf, sbuf);
        GtkWidget *ml = gtk_label_new(meta);
        gtk_label_set_xalign(GTK_LABEL(ml), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(ml), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(ml), "hn-note-meta");

        gtk_box_pack_start(GTK_BOX(body), top, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(body), sn,  TRUE,  TRUE,  2);
        gtk_box_pack_end(GTK_BOX(body),   ml,  FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(obtn), body);
        g_object_set_data_full(G_OBJECT(obtn), "n-path", g_strdup(it->abs_path), g_free);
        g_signal_connect(obtn, "clicked", G_CALLBACK(on_note_card_open), hn);

        GtkWidget *acts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget *br = gtk_button_new_with_label("Rename");
        GtkWidget *bc = gtk_button_new_with_label("Copy");
        GtkWidget *bd = gtk_button_new_with_label("Delete");
        gtk_style_context_add_class(gtk_widget_get_style_context(br), "hn-mini-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(bc), "hn-mini-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(bd), "hn-mini-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(bd), "danger");
        g_object_set_data_full(G_OBJECT(br), "n-path", g_strdup(it->abs_path), g_free);
        g_object_set_data_full(G_OBJECT(bc), "n-path", g_strdup(it->abs_path), g_free);
        g_object_set_data_full(G_OBJECT(bd), "n-path", g_strdup(it->abs_path), g_free);
        g_signal_connect(br, "clicked", G_CALLBACK(on_note_card_rename), hn);
        g_signal_connect(bc, "clicked", G_CALLBACK(on_note_card_copy),   hn);
        g_signal_connect(bd, "clicked", G_CALLBACK(on_note_card_delete), hn);
        gtk_box_pack_start(GTK_BOX(acts), br, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(acts), bc, FALSE, FALSE, 0);
        gtk_box_pack_end(GTK_BOX(acts),   bd, FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(card), obtn, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(card),   acts, FALSE, FALSE, 0);
        gtk_flow_box_insert(GTK_FLOW_BOX(hn->home_notes_flow), card, -1);
        shown++;
    }

    if (shown == 0) {
        GtkWidget *em = gtk_label_new("No notes in this ~/Documents folder yet — click '+ New Note' to create one!");
        gtk_style_context_add_class(gtk_widget_get_style_context(em), "hn-sub");
        gtk_flow_box_insert(GTK_FLOW_BOX(hn->home_notes_flow), em, -1);
    }

    if (hn->home_count_lbl) {
        char st[512];
        snprintf(st, sizeof(st), "~/Documents%s%.380s  |  %d note%s",
                 (all_mode || !hn->active_rel_dir[0]) ? "" : "/",
                 all_mode ? " (All Albums)" : hn->active_rel_dir,
                 shown, shown == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(hn->home_count_lbl), st);
    }
    gtk_widget_show_all(hn->home_notes_flow);
}

static void hn_refresh_trash(HikmahNotes *hn) {
    hn->trash_cnt = hn_trash_list(hn->home_dir, hn->trash_items, HN_MAX_TRASH);
    if (hn->trash_count_lbl) {
        char s[128];
        snprintf(s, sizeof(s), "%d deleted note%s  |  Auto-deletes permanently after 30 days",
                 hn->trash_cnt, hn->trash_cnt == 1 ? "" : "s");
        gtk_label_set_text(GTK_LABEL(hn->trash_count_lbl), s);
    }
    if (hn->trash_empty_btn) gtk_widget_set_sensitive(hn->trash_empty_btn, hn->trash_cnt > 0 ? TRUE : FALSE);

    clear_container(hn->trash_list_box);
    if (hn->trash_cnt == 0) {
        GtkWidget *el = gtk_label_new("Recycle Bin is empty.");
        gtk_style_context_add_class(gtk_widget_get_style_context(el), "hn-sub");
        gtk_box_pack_start(GTK_BOX(hn->trash_list_box), el, FALSE, FALSE, 20);
    } else {
        for (int i = 0; i < hn->trash_cnt; i++) {
            HnTrashItem *it = &hn->trash_items[i];
            GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
            gtk_style_context_add_class(gtk_widget_get_style_context(card), "hn-note-card");

            GtkWidget *info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
            GtkWidget *tl = gtk_label_new(it->name);
            gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
            gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hn-note-title");
            GtkWidget *pl = gtk_label_new(it->orig_path);
            gtk_label_set_xalign(GTK_LABEL(pl), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(pl), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(pl), "hn-note-meta");
            GtkWidget *sn = gtk_label_new(it->snippet);
            gtk_label_set_xalign(GTK_LABEL(sn), 0.0f);
            gtk_label_set_ellipsize(GTK_LABEL(sn), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(sn), "hn-note-snip");
            gtk_box_pack_start(GTK_BOX(info), tl, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(info), pl, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(info), sn, FALSE, FALSE, 0);

            char tstr[48];
            if (it->days_left > 0) snprintf(tstr, sizeof(tstr), "%dd %dh left", it->days_left, it->hours_left);
            else snprintf(tstr, sizeof(tstr), "%dh left", it->hours_left > 0 ? it->hours_left : 1);
            GtkWidget *tbdg = gtk_label_new(tstr);
            gtk_widget_set_valign(tbdg, GTK_ALIGN_CENTER);
            gtk_style_context_add_class(gtk_widget_get_style_context(tbdg), "hn-timer-badge");

            GtkWidget *br = gtk_button_new_with_label("Restore");
            GtkWidget *bd = gtk_button_new_with_label("Delete Forever");
            gtk_widget_set_valign(br, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(bd, GTK_ALIGN_CENTER);
            gtk_style_context_add_class(gtk_widget_get_style_context(br), "hn-btn");
            gtk_style_context_add_class(gtk_widget_get_style_context(br), "primary");
            gtk_style_context_add_class(gtk_widget_get_style_context(bd), "hn-btn");
            gtk_style_context_add_class(gtk_widget_get_style_context(bd), "danger");
            g_object_set_data_full(G_OBJECT(br), "t-id", g_strdup(it->id), g_free);
            g_object_set_data_full(G_OBJECT(bd), "t-id", g_strdup(it->id), g_free);
            g_signal_connect(br, "clicked", G_CALLBACK(on_trash_restore_one), hn);
            g_signal_connect(bd, "clicked", G_CALLBACK(on_trash_delete_one),  hn);

            gtk_box_pack_start(GTK_BOX(card), info, TRUE, TRUE, 0);
            gtk_box_pack_end(GTK_BOX(card), bd,   FALSE, FALSE, 0);
            gtk_box_pack_end(GTK_BOX(card), br,   FALSE, FALSE, 0);
            gtk_box_pack_end(GTK_BOX(card), tbdg, FALSE, FALSE, 6);
            gtk_box_pack_start(GTK_BOX(hn->trash_list_box), card, FALSE, FALSE, 0);
        }
    }
    gtk_widget_show_all(hn->trash_list_box);
}

/* ==================== PAGE BUILDERS ==================== */
static GtkWidget *build_home_page(HikmahNotes *hn) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(top), "hn-topbar");

    GtkWidget *ttl = gtk_label_new("Hikmah Notes");
    gtk_style_context_add_class(gtk_widget_get_style_context(ttl), "hn-title");

    hn->home_search_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(hn->home_search_entry), "Search notes in Documents...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->home_search_entry), "hn-entry");
    g_signal_connect(hn->home_search_entry, "changed", G_CALLBACK(on_home_search_changed), hn);

    GtkWidget *b_new  = gtk_button_new_with_label("+ New Note");
    GtkWidget *b_dir  = gtk_button_new_with_label("+ Folder");
    GtkWidget *b_open = gtk_button_new_with_label("Open File");
    GtkWidget *b_pst  = gtk_button_new_with_label("Paste");
    hn->home_trash_btn = gtk_button_new_with_label("Recycle Bin (0)");
    hn->home_theme_btn = gtk_button_new_with_label("Theme: System");
    GtkWidget *b_abt  = gtk_button_new_with_label("About");

    GtkWidget *btns[] = { b_new, b_dir, b_open, b_pst, hn->home_trash_btn, hn->home_theme_btn, b_abt };
    for (int i = 0; i < 7; i++) gtk_style_context_add_class(gtk_widget_get_style_context(btns[i]), "hn-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_new), "primary");

    g_signal_connect(b_new,              "clicked", G_CALLBACK(on_home_new_note),       hn);
    g_signal_connect(b_dir,              "clicked", G_CALLBACK(on_home_new_folder),     hn);
    g_signal_connect(b_open,             "clicked", G_CALLBACK(on_ed_open_any),         hn);
    g_signal_connect(b_pst,              "clicked", G_CALLBACK(on_home_paste_clicked),  hn);
    g_signal_connect(hn->home_trash_btn, "clicked", G_CALLBACK(on_open_trash_page),     hn);
    g_signal_connect(hn->home_theme_btn, "clicked", G_CALLBACK(on_theme_cycle_clicked), hn);
    g_signal_connect(b_abt,              "clicked", G_CALLBACK(on_about_clicked),       hn);

    gtk_box_pack_start(GTK_BOX(top), ttl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(top), hn->home_search_entry, TRUE, TRUE, 6);
    gtk_box_pack_start(GTK_BOX(top), b_new,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_dir,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_open, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_pst,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), hn->home_trash_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), hn->home_theme_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   b_abt,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), top, FALSE, FALSE, 0);

    GtkWidget *asc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(asc), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    hn->home_album_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->home_album_box), "hn-album-bar");
    gtk_container_add(GTK_CONTAINER(asc), hn->home_album_box);
    gtk_box_pack_start(GTK_BOX(root), asc, FALSE, FALSE, 0);

    GtkWidget *subr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(subr), 8);
    hn->home_count_lbl = gtk_label_new("~/Documents");
    gtk_label_set_xalign(GTK_LABEL(hn->home_count_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->home_count_lbl), "hn-sub");
    hn->home_toast_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hn->home_toast_lbl), 1.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->home_toast_lbl), "hn-toast");
    gtk_box_pack_start(GTK_BOX(subr), hn->home_count_lbl, TRUE, TRUE, 6);
    gtk_box_pack_end(GTK_BOX(subr), hn->home_toast_lbl, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(root), subr, FALSE, FALSE, 0);

    GtkWidget *nsc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(nsc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    hn->home_notes_flow = gtk_flow_box_new();
    gtk_container_set_border_width(GTK_CONTAINER(hn->home_notes_flow), 12);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(hn->home_notes_flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(hn->home_notes_flow), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(hn->home_notes_flow), 12);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(hn->home_notes_flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(hn->home_notes_flow), 4);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(hn->home_notes_flow), TRUE);
    gtk_widget_set_valign(hn->home_notes_flow, GTK_ALIGN_START);
    gtk_container_add(GTK_CONTAINER(nsc), hn->home_notes_flow);
    gtk_box_pack_start(GTK_BOX(root), nsc, TRUE, TRUE, 0);

    return root;
}

static GtkWidget *build_trash_page(HikmahNotes *hn) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(top), "hn-topbar");

    GtkWidget *bb = gtk_button_new_with_label("< Back");
    gtk_style_context_add_class(gtk_widget_get_style_context(bb), "hn-btn");
    g_signal_connect(bb, "clicked", G_CALLBACK(on_trash_back_home), hn);

    GtkWidget *tc = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    GtkWidget *tl = gtk_label_new("Recycle Bin");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hn-title");
    hn->trash_count_lbl = gtk_label_new("Auto-deletes permanently after 30 days");
    gtk_label_set_xalign(GTK_LABEL(hn->trash_count_lbl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->trash_count_lbl), "hn-sub");
    gtk_box_pack_start(GTK_BOX(tc), tl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tc), hn->trash_count_lbl, FALSE, FALSE, 0);

    hn->trash_empty_btn = gtk_button_new_with_label("Empty Bin");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->trash_empty_btn), "hn-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->trash_empty_btn), "danger");
    g_signal_connect(hn->trash_empty_btn, "clicked", G_CALLBACK(on_trash_empty_all), hn);

    hn->trash_theme_btn = gtk_button_new_with_label("Theme: System");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->trash_theme_btn), "hn-btn");
    g_signal_connect(hn->trash_theme_btn, "clicked", G_CALLBACK(on_theme_cycle_clicked), hn);

    GtkWidget *babt = gtk_button_new_with_label("About");
    gtk_style_context_add_class(gtk_widget_get_style_context(babt), "hn-btn");
    g_signal_connect(babt, "clicked", G_CALLBACK(on_about_clicked), hn);

    gtk_box_pack_start(GTK_BOX(top), bb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), tc, TRUE,  TRUE,  6);
    gtk_box_pack_end(GTK_BOX(top),   babt, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   hn->trash_theme_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   hn->trash_empty_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), top, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    hn->trash_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(hn->trash_list_box), 14);
    gtk_container_add(GTK_CONTAINER(sc), hn->trash_list_box);
    gtk_box_pack_start(GTK_BOX(root), sc, TRUE, TRUE, 0);
    return root;
}

static GtkWidget *build_editor_page(HikmahNotes *hn) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(top), "hn-topbar");

    GtkWidget *b_home = gtk_button_new_with_label("< Notes");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_home), "hn-btn");
    g_signal_connect(b_home, "clicked", G_CALLBACK(on_ed_back_home), hn);

    GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    hn->ed_title_lbl = gtk_label_new("Untitled.txt");
    gtk_label_set_xalign(GTK_LABEL(hn->ed_title_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hn->ed_title_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->ed_title_lbl), "hn-note-title");
    hn->ed_path_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hn->ed_path_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hn->ed_path_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->ed_path_lbl), "hn-sub");
    gtk_box_pack_start(GTK_BOX(tcol), hn->ed_title_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tcol), hn->ed_path_lbl,  FALSE, FALSE, 0);

    GtkWidget *b_new    = gtk_button_new_with_label("New");
    GtkWidget *b_open   = gtk_button_new_with_label("Open");
    GtkWidget *b_save   = gtk_button_new_with_label("Save");
    GtkWidget *b_saveas = gtk_button_new_with_label("Save As");
    GtkWidget *b_find   = gtk_button_new_with_label("Find");
    hn->ed_wrap_btn     = gtk_button_new_with_label("Wrap");
    hn->ed_mono_btn     = gtk_button_new_with_label("Mono");
    hn->ed_html_btn     = gtk_button_new_with_label("Run HTML");
    gtk_widget_set_no_show_all(hn->ed_html_btn, TRUE);
    hn->ed_theme_btn    = gtk_button_new_with_label("Theme: System");
    GtkWidget *b_abt    = gtk_button_new_with_label("About");

    GtkWidget *ebtns[] = { b_new, b_open, b_save, b_saveas, b_find, hn->ed_wrap_btn, hn->ed_mono_btn, hn->ed_html_btn, hn->ed_theme_btn, b_abt };
    for (int i = 0; i < 10; i++) gtk_style_context_add_class(gtk_widget_get_style_context(ebtns[i]), "hn-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_save), "primary");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->ed_html_btn), "primary");

    g_signal_connect(b_new,            "clicked", G_CALLBACK(on_ed_new_clicked),      hn);
    g_signal_connect(b_open,           "clicked", G_CALLBACK(on_ed_open_any),         hn);
    g_signal_connect(b_save,           "clicked", G_CALLBACK(on_ed_save_clicked),     hn);
    g_signal_connect(b_saveas,         "clicked", G_CALLBACK(on_ed_saveas_clicked),   hn);
    g_signal_connect(b_find,           "clicked", G_CALLBACK(on_ed_find_clicked),     hn);
    g_signal_connect(hn->ed_wrap_btn,  "clicked", G_CALLBACK(on_ed_wrap_clicked),     hn);
    g_signal_connect(hn->ed_mono_btn,  "clicked", G_CALLBACK(on_ed_mono_clicked),     hn);
    g_signal_connect(hn->ed_html_btn,  "clicked", G_CALLBACK(on_ed_run_html),         hn);
    g_signal_connect(hn->ed_theme_btn, "clicked", G_CALLBACK(on_theme_cycle_clicked), hn);
    g_signal_connect(b_abt,            "clicked", G_CALLBACK(on_about_clicked),       hn);

    gtk_box_pack_start(GTK_BOX(top), b_home,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), tcol,             TRUE,  TRUE,  4);
    gtk_box_pack_start(GTK_BOX(top), hn->ed_html_btn,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_new,            FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_open,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_save,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_saveas,         FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), b_find,           FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), hn->ed_wrap_btn,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), hn->ed_mono_btn,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), hn->ed_theme_btn, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(top),   b_abt,            FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), top, FALSE, FALSE, 0);

    hn->ed_find_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_no_show_all(hn->ed_find_bar, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->ed_find_bar), "hn-findbar");
    hn->ed_find_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(hn->ed_find_entry), "Find...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->ed_find_entry), "hn-entry");
    g_signal_connect(hn->ed_find_entry, "activate", G_CALLBACK(on_find_next), hn);
    hn->ed_repl_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(hn->ed_repl_entry), "Replace with...");
    gtk_style_context_add_class(gtk_widget_get_style_context(hn->ed_repl_entry), "hn-entry");

    GtkWidget *bp = gtk_button_new_with_label("Prev");
    GtkWidget *bn = gtk_button_new_with_label("Next");
    GtkWidget *br = gtk_button_new_with_label("Replace");
    GtkWidget *ba = gtk_button_new_with_label("All");
    GtkWidget *bx = gtk_button_new_with_label("X");
    GtkWidget *fbtns[] = { bp, bn, br, ba, bx };
    for (int i = 0; i < 5; i++) gtk_style_context_add_class(gtk_widget_get_style_context(fbtns[i]), "hn-btn");
    g_signal_connect(bp, "clicked", G_CALLBACK(on_find_prev),   hn);
    g_signal_connect(bn, "clicked", G_CALLBACK(on_find_next),   hn);
    g_signal_connect(br, "clicked", G_CALLBACK(on_replace_one), hn);
    g_signal_connect(ba, "clicked", G_CALLBACK(on_replace_all), hn);
    g_signal_connect(bx, "clicked", G_CALLBACK(on_find_close),  hn);

    gtk_box_pack_start(GTK_BOX(hn->ed_find_bar), hn->ed_find_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hn->ed_find_bar), hn->ed_repl_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hn->ed_find_bar), bp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hn->ed_find_bar), bn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hn->ed_find_bar), br, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hn->ed_find_bar), ba, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hn->ed_find_bar),   bx, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), hn->ed_find_bar, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    hn->ed_text_view = gtk_text_view_new();
    gtk_widget_set_name(hn->ed_text_view, "hn-editor-view");
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(hn->ed_text_view), 16);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(hn->ed_text_view), 16);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(hn->ed_text_view), 12);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(hn->ed_text_view), 12);
    gtk_widget_add_events(hn->ed_text_view, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(hn->ed_text_view, "scroll-event", G_CALLBACK(on_ed_scroll_zoom), hn);

    hn->ed_buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(hn->ed_text_view));
    g_signal_connect(hn->ed_buf, "changed",  G_CALLBACK(on_ed_buf_changed), hn);
    g_signal_connect(hn->ed_buf, "mark-set", G_CALLBACK(on_ed_mark_set),    hn);
    gtk_container_add(GTK_CONTAINER(sc), hn->ed_text_view);
    gtk_box_pack_start(GTK_BOX(root), sc, TRUE, TRUE, 0);

    GtkWidget *st = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(st), "hn-statusbar");
    hn->ed_status_left = gtk_label_new("Ln 1, Col 1   |   Lines: 1   |   Chars: 0   |   Words: 0");
    gtk_label_set_xalign(GTK_LABEL(hn->ed_status_left), 0.0f);
    hn->ed_status_right = gtk_label_new("TXT   |   Wrap: ON   |   Zoom: 100% (13 pt)   |   UTF-8");
    gtk_label_set_xalign(GTK_LABEL(hn->ed_status_right), 1.0f);
    gtk_box_pack_start(GTK_BOX(st), hn->ed_status_left, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(st),   hn->ed_status_right, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), st, FALSE, FALSE, 0);

    return root;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    HikmahNotes hn;
    memset(&hn, 0, sizeof(hn));
    hn.undo_top = -1;
    hn.undo_idx = -1;
    snprintf(hn.active_rel_dir, sizeof(hn.active_rel_dir), "*");

    const char *hd = g_get_home_dir();
    snprintf(hn.home_dir, sizeof(hn.home_dir), "%s", (hd && hd[0]) ? hd : "/home/admin");
    hn_ensure_dirs(hn.home_dir);
    hn_trash_purge_expired(hn.home_dir);
    hn_load_prefs(hn.home_dir, &hn.prefs);
    hn_read_system_theme(hn.home_dir, &hn.sys_dark, hn.accent_hex, sizeof(hn.accent_hex), &hn.sys_conf_mtime);

    hn.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(hn.win, "hikmah-notes-win");
    gtk_window_set_title(GTK_WINDOW(hn.win), "Hikmah Notes");
    gtk_window_set_default_size(GTK_WINDOW(hn.win), 1040, 680);
    gtk_window_set_icon_name(GTK_WINDOW(hn.win), "accessories-text-editor");
    g_signal_connect(hn.win, "delete-event",    G_CALLBACK(on_win_delete_event), &hn);
    g_signal_connect(hn.win, "destroy",         G_CALLBACK(gtk_main_quit),       NULL);
    g_signal_connect(hn.win, "key-press-event", G_CALLBACK(on_win_key_press),    &hn);

    hn.root_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hn.root_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hn.root_stack), 150);
    gtk_stack_add_named(GTK_STACK(hn.root_stack), build_home_page(&hn),   "home");
    gtk_stack_add_named(GTK_STACK(hn.root_stack), build_trash_page(&hn),  "trash");
    gtk_stack_add_named(GTK_STACK(hn.root_stack), build_editor_page(&hn), "editor");
    gtk_container_add(GTK_CONTAINER(hn.win), hn.root_stack);

    hn_apply_editor_modes(&hn);
    gtk_widget_show_all(hn.win);
    gtk_widget_hide(hn.ed_find_bar);
    gtk_widget_hide(hn.ed_html_btn);

    if (argc > 1 && argv[1][0]) {
        if (!hn_open_file_in_editor(&hn, argv[1])) {
            snprintf(hn.cur_file_path, sizeof(hn.cur_file_path), "%.767s", argv[1]);
            hn.prefs.mono_mode = hn_is_code_ext(argv[1]);
            hn_apply_editor_modes(&hn);
            hn_update_editor_header(&hn);
            gtk_stack_set_visible_child_name(GTK_STACK(hn.root_stack), "editor");
        }
    } else {
        hn_refresh_home(&hn);
        gtk_stack_set_visible_child_name(GTK_STACK(hn.root_stack), "home");
    }

    g_timeout_add(700, on_sys_theme_poll, &hn);
    gtk_main();
    hn_undo_clear(&hn);
    return 0;
}
