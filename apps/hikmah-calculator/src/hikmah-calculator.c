/*
 * Hikmah Calculator v1.0.0 — Samsung One UI Calculator for Hikmah OS 2.0 (Zahida)
 *   - Exact Samsung One UI Dark & Light design + LIVE Accent Color sync (~/.config/hikmah/taskbar.conf)
 *   - Long expressions with colored operators + minimal horizontal scrollbar + live preview answer
 *   - Persistent History Drawer + Clear History | Portrait <-> Landscape Scientific | Unit Converter
 */

#define _GNU_SOURCE
#include "calc_engine.h"

#include <ctype.h>
#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define HC_VER            "1.1.1"
#define MAX_EXPR_LEN      1024
#define MAX_HIST_ITEMS    60
#define DEFAULT_ACCENT    "#3b82f6"

typedef struct {
    char expr[256];
    char result[128];
} HistEntry;

typedef enum {
    TB_IC_HISTORY = 1,
    TB_IC_RULER   = 2,
    TB_IC_SCI     = 3,
    TB_IC_BACKSP  = 4
} TbIconKind;

typedef struct {
    GtkWidget *win;
    GtkWidget *root_stack;
    GtkCssProvider *css_prov;

    char home_dir[512];
    char conf_path[640];
    char hist_path[640];
    time_t conf_mtime;
    bool dark_theme;
    char accent_hex[16];

    char expr[MAX_EXPR_LEN];
    bool just_evaluated;
    bool sci_mode;
    bool sci_inv;
    bool use_rad;
    bool hist_open;

    GtkWidget *expr_scroll;
    GtkWidget *expr_lbl;
    GtkWidget *preview_lbl;

    GtkWidget *tb_hist_da;
    GtkWidget *tb_ruler_da;
    GtkWidget *tb_sci_da;
    GtkWidget *tb_bksp_btn;
    GtkWidget *tb_bksp_da;

    GtkWidget *keypad_holder;
    GtkWidget *std_grid;
    GtkWidget *sci_grid;
    GtkWidget *sci_rad_btn;
    GtkWidget *sci_inv_btn;
    GtkWidget *sci_fn_btns[9];
    GtkWidget *left3_stack;
    GtkWidget *hist_list_box;
    GtkWidget *hist_scroll;
    GtkWidget *hist_clear_btn;

    HistEntry history[MAX_HIST_ITEMS];
    int hist_count;

    int conv_cat;
    int conv_active_field;
    char conv_buf[2][64];
    GtkWidget *conv_cat_btns[10];
    GtkWidget *conv_combo[2];
    GtkWidget *conv_val_lbl[2];
    GtkWidget *conv_sym_lbl[2];
    GtkWidget *conv_box[2];
    bool conv_updating;
} HikmahCalc;

static volatile sig_atomic_t g_reload_theme = 0;
static void on_sigusr1(int sig) { (void)sig; g_reload_theme = 1; }

static void hc_update_expr_display(HikmahCalc *hc);
static void hc_refresh_conv_ui(HikmahCalc *hc);

/* ==================== THEME & ACCENT CONFIG SYNC ==================== */
static void hc_read_theme_conf(HikmahCalc *hc) {
    bool dk = true;
    char acc[16] = DEFAULT_ACCENT;
    FILE *f = fopen(hc->conf_path, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "THEME=", 6) == 0) {
                dk = (strcasecmp(line + 6, "light") != 0);
            } else if (strncmp(line, "ACCENT_COLOR=", 13) == 0 && line[13] == '#' && strlen(line + 13) >= 4) {
                snprintf(acc, sizeof(acc), "%.15s", line + 13);
            }
        }
        fclose(f);
    }
    struct stat st;
    if (stat(hc->conf_path, &st) == 0) hc->conf_mtime = st.st_mtime;
    hc->dark_theme = dk;
    snprintf(hc->accent_hex, sizeof(hc->accent_hex), "%.15s", acc);
}

static void hc_apply_css(HikmahCalc *hc) {
    bool dk = hc->dark_theme;
    const char *win_bg   = dk ? "#050608" : "#fafafa";
    const char *btn_bg   = dk ? "#1a1c20" : "#f0f2f6";
    const char *btn_hov  = dk ? "#262a30" : "#e3e7ee";
    const char *btn_act  = dk ? "#323740" : "#d5dce6";
    const char *sci_bg   = dk ? "#14161a" : "#e9edf3";
    const char *fg       = dk ? "#f3f6fa" : "#15181e";
    const char *fg_sub   = dk ? "#8c96a5" : "#647080";
    const char *sep_col  = dk ? "#1f2329" : "#e2e6ed";
    const char *bdr_col  = dk ? "#303642" : "#cfd7e3";
    const char *menu_bg  = dk ? "#181b21" : "#ffffff";
    const char *sb_th    = dk ? "rgba(255,255,255,0.28)" : "rgba(20,25,35,0.28)";
    const char *clr_fg   = dk ? "#ee675c" : "#dc4c3e";
    const char *accent   = hc->accent_hex[0] ? hc->accent_hex : DEFAULT_ACCENT;
    const char *rad_btn  = hc->sci_mode ? "25px" : "999px";
    const char *num_fsz  = hc->sci_mode ? "19px" : "23px";
    const char *op_fsz   = hc->sci_mode ? "21px" : "25px";

    gchar *css = g_strdup_printf(
        "#hikmah-calc-win { background-color: %s; color: %s; background-image: none; }\n"
        "#hikmah-calc-win button { background-image: none; text-shadow: none; -gtk-icon-shadow: none; outline: none; box-shadow: none; }\n"
        ".hc-expr-lbl { font-size: 32px; font-weight: 400; color: %s; padding: 6px 4px 2px 4px; }\n"
        ".hc-preview-lbl { font-size: 19px; font-weight: 500; color: %s; padding: 0 4px 6px 4px; }\n"
        ".hc-preview-err { font-size: 14px; font-weight: 600; color: %s; padding: 0 4px 6px 4px; }\n"
        ".hc-sep { background-color: %s; min-height: 1px; margin: 4px 0 8px 0; }\n"
        ".hc-vsep { background-color: %s; min-width: 1px; margin: 6px 6px; }\n"
        ".hc-tb-btn { background-color: transparent; border: none; border-radius: 16px; padding: 6px 10px; min-width: 34px; min-height: 32px; }\n"
        ".hc-tb-btn:hover { background-color: %s; }\n"
        ".hc-tb-btn:disabled { opacity: 0.30; }\n"
        ".hc-key { background-color: %s; color: %s; border: none; border-radius: %s; font-size: %s; font-weight: 500; padding: 0; min-width: 52px; min-height: 46px; }\n"
        ".hc-key:hover { background-color: %s; }\n"
        ".hc-key:active { background-color: %s; }\n"
        ".hc-key-op { color: %s; font-size: %s; font-weight: 600; }\n"
        ".hc-key-clear { color: %s; font-weight: 700; }\n"
        ".hc-key-eq { background-color: %s; color: #ffffff; font-size: %s; font-weight: 700; }\n"
        ".hc-key-eq:hover { background-color: %s; opacity: 0.90; }\n"
        ".hc-key-sci { background-color: %s; color: %s; border: none; border-radius: 22px; font-size: 14px; font-weight: 600; padding: 0; min-width: 56px; min-height: 44px; }\n"
        ".hc-key-sci:hover { background-color: %s; }\n"
        ".hc-key-sci.active { background-color: %s; color: #ffffff; }\n"
        ".hc-hist-item { background-color: transparent; border: none; border-radius: 12px; padding: 6px 8px; }\n"
        ".hc-hist-item:hover { background-color: %s; }\n"
        ".hc-hist-expr { font-size: 13px; color: %s; }\n"
        ".hc-hist-res { font-size: 18px; font-weight: 600; color: %s; }\n"
        ".hc-hist-empty { font-size: 13px; color: %s; }\n"
        ".hc-hist-clear { background-color: %s; color: %s; border: none; border-radius: 18px; padding: 8px 18px; font-size: 13px; font-weight: 600; }\n"
        ".hc-hist-clear:hover { background-color: %s; }\n"
        ".hc-conv-title { font-size: 17px; font-weight: 700; color: %s; }\n"
        ".hc-conv-tab { background-color: transparent; color: %s; border: 1px solid transparent; border-radius: 16px; padding: 5px 12px; font-size: 12.5px; font-weight: 600; }\n"
        ".hc-conv-tab:hover { background-color: %s; }\n"
        ".hc-conv-tab.active { color: %s; border-color: %s; background-color: %s; }\n"
        ".hc-conv-row { background-color: transparent; border-radius: 12px; padding: 6px 8px; }\n"
        ".hc-conv-val { font-size: 26px; font-weight: 500; color: %s; }\n"
        ".hc-conv-val.active { color: %s; font-weight: 600; }\n"
        ".hc-conv-sym { font-size: 14px; font-weight: 600; color: %s; }\n"
        "#hikmah-calc-win combobox button.combo { background-image: none; background-color: %s; color: %s; border: 1px solid %s; border-radius: 10px; padding: 5px 12px; font-size: 13.5px; font-weight: 600; box-shadow: none; }\n"
        "#hikmah-calc-win combobox button.combo:hover { background-color: %s; border-color: %s; }\n"
        "#hikmah-calc-win combobox cellview, #hikmah-calc-win combobox button.combo label, #hikmah-calc-win combobox arrow { color: %s; opacity: 1; }\n"
        "#hikmah-calc-win menu { background-color: %s; color: %s; border: 1px solid %s; }\n"
        "#hikmah-calc-win menu menuitem { color: %s; padding: 6px 12px; }\n"
        "#hikmah-calc-win menu menuitem:hover { background-color: %s; color: #ffffff; }\n"
        "#hikmah-calc-win scrollbar { background-color: transparent; border: none; min-width: 5px; min-height: 5px; -GtkScrollbar-has-backward-stepper: 0; -GtkScrollbar-has-forward-stepper: 0; }\n"
        "#hikmah-calc-win scrollbar trough { background-color: transparent; border: none; }\n"
        "#hikmah-calc-win scrollbar slider { background-color: %s; border: none; border-radius: 3px; min-width: 4px; min-height: 4px; margin: 1px; }\n"
        "#hikmah-calc-win scrollbar slider:hover, #hikmah-calc-win scrollbar slider:active { background-color: %s; }\n",
        win_bg, fg,
        fg, fg_sub, clr_fg, sep_col, sep_col, btn_bg,
        btn_bg, fg, rad_btn, num_fsz, btn_hov, btn_act,
        accent, op_fsz, clr_fg, accent, op_fsz, accent,
        sci_bg, fg, btn_hov, accent,
        btn_bg, fg_sub, accent, fg_sub, btn_bg, fg, btn_hov,
        fg, fg_sub, btn_bg, accent, accent, btn_bg, fg, accent, fg_sub,
        btn_bg, fg, bdr_col, btn_hov, accent, fg, menu_bg, fg, bdr_col, fg, accent,
        sb_th, accent
    );

    if (!hc->css_prov) {
        hc->css_prov = gtk_css_provider_new();
        GdkScreen *scr = gdk_screen_get_default();
        if (scr) {
            gtk_style_context_add_provider_for_screen(
                scr, GTK_STYLE_PROVIDER(hc->css_prov), GTK_STYLE_PROVIDER_PRIORITY_USER + 2);
        }
    }
    gtk_css_provider_load_from_data(hc->css_prov, css, -1, NULL);
    g_free(css);

    hc_update_expr_display(hc);
    hc_refresh_conv_ui(hc);
    if (hc->tb_hist_da)  gtk_widget_queue_draw(hc->tb_hist_da);
    if (hc->tb_ruler_da) gtk_widget_queue_draw(hc->tb_ruler_da);
    if (hc->tb_sci_da)   gtk_widget_queue_draw(hc->tb_sci_da);
    if (hc->tb_bksp_da)  gtk_widget_queue_draw(hc->tb_bksp_da);
}

static gboolean on_theme_poll(gpointer data) {
    HikmahCalc *hc = (HikmahCalc *)data;
    bool need = (g_reload_theme != 0);
    g_reload_theme = 0;
    struct stat st;
    if (!need && stat(hc->conf_path, &st) == 0 && st.st_mtime != hc->conf_mtime) need = true;
    if (need) {
        bool old_dk = hc->dark_theme;
        char old_acc[16];
        snprintf(old_acc, sizeof(old_acc), "%s", hc->accent_hex);
        hc_read_theme_conf(hc);
        if (old_dk != hc->dark_theme || strcasecmp(old_acc, hc->accent_hex) != 0) hc_apply_css(hc);
    }
    return G_SOURCE_CONTINUE;
}

/* ==================== TOOLBAR VECTOR ICONS ==================== */
static gboolean on_tb_icon_draw(GtkWidget *da, cairo_t *cr, gpointer data) {
    HikmahCalc *hc = (HikmahCalc *)data;
    TbIconKind kind = (TbIconKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(da), "tb-kind"));
    int w = gtk_widget_get_allocated_width(da);
    int h = gtk_widget_get_allocated_height(da);
    double sz = (double)(w < h ? w : h);
    if (sz < 6.0) return FALSE;

    GdkRGBA col;
    bool use_accent = (kind == TB_IC_BACKSP) || (kind == TB_IC_HISTORY && hc->hist_open) || (kind == TB_IC_SCI && hc->sci_mode);
    gdk_rgba_parse(&col, use_accent ? (hc->accent_hex[0] ? hc->accent_hex : DEFAULT_ACCENT)
                                    : (hc->dark_theme ? "#9aa5b4" : "#5c6776"));
    cairo_set_source_rgba(cr, col.red, col.green, col.blue, 1.0);
    cairo_scale(cr, sz / 24.0, sz / 24.0);
    cairo_set_line_width(cr, 1.8);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    if (kind == TB_IC_HISTORY) {
        cairo_arc(cr, 12.0, 12.0, 8.5, 0.0, 6.2831853);
        cairo_stroke(cr);
        cairo_move_to(cr, 12.0, 7.2); cairo_line_to(cr, 12.0, 12.0); cairo_line_to(cr, 15.6, 14.0);
        cairo_stroke(cr);
    } else if (kind == TB_IC_RULER) {
        cairo_rectangle(cr, 2.5, 7.5, 19.0, 9.0);
        cairo_stroke(cr);
        cairo_move_to(cr, 6.5, 7.5);  cairo_line_to(cr, 6.5, 11.5);
        cairo_move_to(cr, 10.2, 7.5); cairo_line_to(cr, 10.2, 10.2);
        cairo_move_to(cr, 13.8, 7.5); cairo_line_to(cr, 13.8, 11.5);
        cairo_move_to(cr, 17.5, 7.5); cairo_line_to(cr, 17.5, 10.2);
        cairo_stroke(cr);
    } else if (kind == TB_IC_SCI) {
        cairo_rectangle(cr, 3.5, 3.5, 17.0, 17.0);
        cairo_stroke(cr);
        cairo_set_line_width(cr, 1.5);
        cairo_move_to(cr, 6.2, 9.8); cairo_line_to(cr, 7.4, 11.4); cairo_line_to(cr, 9.2, 6.8); cairo_line_to(cr, 12.0, 6.8);
        cairo_stroke(cr);
        cairo_move_to(cr, 13.0, 14.2); cairo_line_to(cr, 17.5, 14.2);
        cairo_move_to(cr, 13.0, 16.8); cairo_line_to(cr, 17.5, 16.8);
        cairo_stroke(cr);
    } else if (kind == TB_IC_BACKSP) {
        cairo_move_to(cr, 8.2, 5.5); cairo_line_to(cr, 20.5, 5.5); cairo_line_to(cr, 20.5, 18.5);
        cairo_line_to(cr, 8.2, 18.5); cairo_line_to(cr, 3.0, 12.0); cairo_close_path(cr);
        cairo_stroke(cr);
        cairo_move_to(cr, 11.5, 9.3); cairo_line_to(cr, 16.5, 14.7);
        cairo_move_to(cr, 16.5, 9.3); cairo_line_to(cr, 11.5, 14.7);
        cairo_stroke(cr);
    }
    return FALSE;
}

static GtkWidget *make_tb_icon_btn(HikmahCalc *hc, TbIconKind kind, const char *tip,
                                   GCallback cb, GtkWidget **out_da) {
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_widget_set_tooltip_text(btn, tip);
    gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hc-tb-btn");
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, 20, 20);
    g_object_set_data(G_OBJECT(da), "tb-kind", GINT_TO_POINTER((int)kind));
    g_signal_connect(da, "draw", G_CALLBACK(on_tb_icon_draw), hc);
    gtk_container_add(GTK_CONTAINER(btn), da);
    g_signal_connect(btn, "clicked", cb, hc);
    if (out_da) *out_da = da;
    return btn;
}

/* ==================== EXPRESSION DISPLAY (COLORED OPERATORS + HORIZONTAL SCROLL) ==================== */
static gboolean scroll_expr_right_idle(gpointer data) {
    HikmahCalc *hc = (HikmahCalc *)data;
    if (hc->expr_scroll) {
        GtkAdjustment *hadj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(hc->expr_scroll));
        if (hadj) {
            double upper = gtk_adjustment_get_upper(hadj);
            double page  = gtk_adjustment_get_page_size(hadj);
            gtk_adjustment_set_value(hadj, upper > page ? (upper - page) : 0.0);
        }
    }
    return G_SOURCE_REMOVE;
}

static void hc_update_expr_display(HikmahCalc *hc) {
    if (!hc->expr_lbl) return;
    const char *accent = hc->accent_hex[0] ? hc->accent_hex : DEFAULT_ACCENT;
    if (hc->tb_bksp_btn) gtk_widget_set_sensitive(hc->tb_bksp_btn, hc->expr[0] != '\0' ? TRUE : FALSE);

    if (!hc->expr[0]) {
        gchar *mk = g_strdup_printf("<span foreground='%s'>|</span>", accent);
        gtk_label_set_markup(GTK_LABEL(hc->expr_lbl), mk);
        g_free(mk);
        if (hc->preview_lbl) {
            gtk_style_context_remove_class(gtk_widget_get_style_context(hc->preview_lbl), "hc-preview-err");
            gtk_label_set_text(GTK_LABEL(hc->preview_lbl), "");
        }
        return;
    }

    GString *gs = g_string_sized_new(strlen(hc->expr) * 2 + 64);
    const char *p = hc->expr;
    while (*p) {
        if (*p == '+' || *p == '%' || *p == '^' || *p == '(' || *p == ')') {
            g_string_append_printf(gs, "<span foreground='%s'>%c</span>", accent, *p); p++;
        } else if (strncmp(p, "\xC3\x97", 2) == 0) {
            g_string_append_printf(gs, "<span foreground='%s'>\xC3\x97</span>", accent); p += 2;
        } else if (strncmp(p, "\xC3\xB7", 2) == 0) {
            g_string_append_printf(gs, "<span foreground='%s'>\xC3\xB7</span>", accent); p += 2;
        } else if (strncmp(p, "\xE2\x88\x92", 3) == 0) {
            g_string_append_printf(gs, "<span foreground='%s'>\xE2\x88\x92</span>", accent); p += 3;
        } else if (strncmp(p, "\xE2\x88\x9A", 3) == 0) {
            g_string_append_printf(gs, "<span foreground='%s'>\xE2\x88\x9A</span>", accent); p += 3;
        } else if (*p == '<') { g_string_append(gs, "&lt;"); p++; }
        else if (*p == '>')   { g_string_append(gs, "&gt;"); p++; }
        else if (*p == '&')   { g_string_append(gs, "&amp;"); p++; }
        else { g_string_append_c(gs, *p++); }
    }
    gtk_label_set_markup(GTK_LABEL(hc->expr_lbl), gs->str);
    g_string_free(gs, TRUE);
    g_idle_add(scroll_expr_right_idle, hc);

    if (hc->preview_lbl) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(hc->preview_lbl), "hc-preview-err");
        if (hc_expression_has_operator_or_func(hc->expr)) {
            double val = 0.0;
            char err[64] = "";
            if (hc_eval_expression(hc->expr, hc->use_rad, &val, err, sizeof(err))) {
                char fbuf[96];
                hc_format_number(val, fbuf, sizeof(fbuf), true);
                gtk_label_set_text(GTK_LABEL(hc->preview_lbl), fbuf);
            } else {
                gtk_label_set_text(GTK_LABEL(hc->preview_lbl), "");
            }
        } else {
            gtk_label_set_text(GTK_LABEL(hc->preview_lbl), "");
        }
    }
}

/* ==================== PERSISTENT HISTORY ==================== */
static void hc_rebuild_history_ui(HikmahCalc *hc);

static void hc_load_history(HikmahCalc *hc) {
    hc->hist_count = 0;
    FILE *f = fopen(hc->hist_path, "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f) && hc->hist_count < MAX_HIST_ITEMS) {
        line[strcspn(line, "\r\n")] = '\0';
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = '\0';
        if (line[0] && tab[1]) {
            snprintf(hc->history[hc->hist_count].expr,   sizeof(hc->history[0].expr),   "%.255s", line);
            snprintf(hc->history[hc->hist_count].result, sizeof(hc->history[0].result), "%.127s", tab + 1);
            hc->hist_count++;
        }
    }
    fclose(f);
}

static void hc_save_history(HikmahCalc *hc) {
    char d1[600], d2[640];
    snprintf(d1, sizeof(d1), "%s/.config", hc->home_dir);
    snprintf(d2, sizeof(d2), "%s/.config/hikmah", hc->home_dir);
    mkdir(d1, 0700);
    mkdir(d2, 0700);
    FILE *f = fopen(hc->hist_path, "w");
    if (!f) return;
    for (int i = 0; i < hc->hist_count; i++) {
        fprintf(f, "%s\t%s\n", hc->history[i].expr, hc->history[i].result);
    }
    fclose(f);
}

static void hc_push_history(HikmahCalc *hc, const char *expr, const char *res) {
    if (!expr || !expr[0] || !res || !res[0]) return;
    if (hc->hist_count >= MAX_HIST_ITEMS) {
        memmove(&hc->history[0], &hc->history[1], sizeof(HistEntry) * (MAX_HIST_ITEMS - 1));
        hc->hist_count = MAX_HIST_ITEMS - 1;
    }
    snprintf(hc->history[hc->hist_count].expr,   sizeof(hc->history[0].expr),   "%.255s", expr);
    snprintf(hc->history[hc->hist_count].result, sizeof(hc->history[0].result), "%.127s", res);
    hc->hist_count++;
    hc_save_history(hc);
    hc_rebuild_history_ui(hc);
}

static void on_hist_item_clicked(GtkWidget *btn, gpointer data) {
    HikmahCalc *hc = (HikmahCalc *)data;
    const char *res = (const char *)g_object_get_data(G_OBJECT(btn), "h-res");
    if (!res || !res[0]) return;
    char clean[128];
    size_t ci = 0;
    for (const char *p = res; *p && ci < sizeof(clean) - 1; p++) {
        if (*p != ',') clean[ci++] = *p;
    }
    clean[ci] = '\0';
    if (hc->just_evaluated || !hc->expr[0]) snprintf(hc->expr, sizeof(hc->expr), "%s", clean);
    else if (strlen(hc->expr) + strlen(clean) < MAX_EXPR_LEN - 2) strcat(hc->expr, clean);
    hc->just_evaluated = false;
    hc_update_expr_display(hc);
}

static void on_hist_clear_clicked(GtkWidget *btn, gpointer data) {
    (void)btn;
    HikmahCalc *hc = (HikmahCalc *)data;
    hc->hist_count = 0;
    hc_save_history(hc);
    hc_rebuild_history_ui(hc);
}

static gboolean scroll_hist_bottom_idle(gpointer data) {
    HikmahCalc *hc = (HikmahCalc *)data;
    if (hc->hist_scroll) {
        GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(hc->hist_scroll));
        if (vadj) {
            double u = gtk_adjustment_get_upper(vadj), p = gtk_adjustment_get_page_size(vadj);
            if (u > p) gtk_adjustment_set_value(vadj, u - p);
        }
    }
    return G_SOURCE_REMOVE;
}

static void hc_rebuild_history_ui(HikmahCalc *hc) {
    if (!hc->hist_list_box) return;
    GList *old = gtk_container_get_children(GTK_CONTAINER(hc->hist_list_box));
    for (GList *l = old; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(old);

    if (hc->hist_count == 0) {
        GtkWidget *el = gtk_label_new("No calculation history");
        gtk_style_context_add_class(gtk_widget_get_style_context(el), "hc-hist-empty");
        gtk_widget_set_valign(el, GTK_ALIGN_CENTER);
        gtk_box_pack_start(GTK_BOX(hc->hist_list_box), el, TRUE, TRUE, 16);
        if (hc->hist_clear_btn) gtk_widget_set_sensitive(hc->hist_clear_btn, FALSE);
    } else {
        for (int i = 0; i < hc->hist_count; i++) {
            GtkWidget *btn = gtk_button_new();
            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
            gtk_widget_set_can_focus(btn, FALSE);
            gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hc-hist-item");

            GtkWidget *col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
            GtkWidget *el = gtk_label_new(hc->history[i].expr);
            gtk_label_set_xalign(GTK_LABEL(el), 1.0f);
            gtk_label_set_ellipsize(GTK_LABEL(el), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(el), "hc-hist-expr");

            char rtxt[140];
            snprintf(rtxt, sizeof(rtxt), "= %s", hc->history[i].result);
            GtkWidget *rl = gtk_label_new(rtxt);
            gtk_label_set_xalign(GTK_LABEL(rl), 1.0f);
            gtk_label_set_ellipsize(GTK_LABEL(rl), PANGO_ELLIPSIZE_END);
            gtk_style_context_add_class(gtk_widget_get_style_context(rl), "hc-hist-res");

            gtk_box_pack_start(GTK_BOX(col), el, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(col), rl, FALSE, FALSE, 0);
            gtk_container_add(GTK_CONTAINER(btn), col);

            g_object_set_data_full(G_OBJECT(btn), "h-res", g_strdup(hc->history[i].result), g_free);
            g_signal_connect(btn, "clicked", G_CALLBACK(on_hist_item_clicked), hc);
            gtk_box_pack_start(GTK_BOX(hc->hist_list_box), btn, FALSE, FALSE, 2);
        }
        if (hc->hist_clear_btn) gtk_widget_set_sensitive(hc->hist_clear_btn, TRUE);
    }
    gtk_widget_show_all(hc->hist_list_box);
    g_idle_add(scroll_hist_bottom_idle, hc);
}

/* ==================== EXPRESSION EDITING LOGIC ==================== */
static void hc_close_history_if_open(HikmahCalc *hc) {
    if (hc->hist_open) {
        hc->hist_open = false;
        if (hc->left3_stack) gtk_stack_set_visible_child_name(GTK_STACK(hc->left3_stack), "keypad");
        if (hc->tb_hist_da) gtk_widget_queue_draw(hc->tb_hist_da);
    }
}

static bool ends_with_op(const char *s) {
    size_t n = strlen(s);
    if (n == 0) return false;
    if (s[n - 1] == '+' || s[n - 1] == '-' || s[n - 1] == '^') return true;
    if (n >= 2 && strcmp(s + n - 2, "\xC3\x97") == 0) return true;
    if (n >= 2 && strcmp(s + n - 2, "\xC3\xB7") == 0) return true;
    if (n >= 3 && strcmp(s + n - 3, "\xE2\x88\x92") == 0) return true;
    return false;
}

static void hc_backspace(HikmahCalc *hc) {
    size_t n = strlen(hc->expr);
    if (n == 0) return;
    hc->just_evaluated = false;

    const char *toks[] = {
        "sin\xE2\x81\xBB\xC2\xB9(", "cos\xE2\x81\xBB\xC2\xB9(", "tan\xE2\x81\xBB\xC2\xB9(",
        "sinh(", "cosh(", "tanh(", "sin(", "cos(", "tan(", "log(", "abs(", "ln(", "\xE2\x88\x9A(", NULL
    };
    for (int i = 0; toks[i] != NULL; i++) {
        size_t tl = strlen(toks[i]);
        if (n >= tl && strcmp(hc->expr + n - tl, toks[i]) == 0) {
            hc->expr[n - tl] = '\0';
            hc_update_expr_display(hc);
            return;
        }
    }
    size_t i = n - 1;
    while (i > 0 && ((unsigned char)hc->expr[i] & 0xC0) == 0x80) i--;
    hc->expr[i] = '\0';
    hc_update_expr_display(hc);
}

static void hc_append_token(HikmahCalc *hc, const char *tok, bool is_op) {
    if (!tok || !tok[0]) return;
    if (hc->just_evaluated && !is_op) hc->expr[0] = '\0';
    hc->just_evaluated = false;

    if (is_op) {
        if (!hc->expr[0]) {
            if (strcmp(tok, "\xE2\x88\x92") == 0 || strcmp(tok, "-") == 0) {
                snprintf(hc->expr, sizeof(hc->expr), "\xE2\x88\x92");
                hc_update_expr_display(hc);
            }
            return;
        }
        if (ends_with_op(hc->expr)) hc_backspace(hc);
    }

    if (strcmp(tok, ".") == 0) {
        size_t n = strlen(hc->expr);
        bool has_dot = false;
        for (size_t i = n; i > 0; i--) {
            char ch = hc->expr[i - 1];
            if (ch == '.') { has_dot = true; break; }
            if (!isdigit((unsigned char)ch)) break;
        }
        if (has_dot) return;
        if (n == 0 || !isdigit((unsigned char)hc->expr[n - 1])) {
            if (n + 2 < MAX_EXPR_LEN) strcat(hc->expr, "0.");
            hc_update_expr_display(hc);
            return;
        }
    }

    if (strlen(hc->expr) + strlen(tok) < MAX_EXPR_LEN - 2) strcat(hc->expr, tok);
    hc_update_expr_display(hc);
}

static void hc_smart_paren(HikmahCalc *hc) {
    if (hc->just_evaluated) { hc->expr[0] = '\0'; hc->just_evaluated = false; }
    int open_cnt = 0;
    for (const char *p = hc->expr; *p; p++) {
        if (*p == '(') open_cnt++;
        else if (*p == ')') open_cnt--;
    }
    size_t n = strlen(hc->expr);
    bool can_close = (open_cnt > 0 && n > 0 && hc->expr[n - 1] != '(' && !ends_with_op(hc->expr));
    hc_append_token(hc, can_close ? ")" : "(", false);
}

static void hc_toggle_sign(HikmahCalc *hc) {
    hc->just_evaluated = false;
    size_t n = strlen(hc->expr);
    if (n == 0) { snprintf(hc->expr, sizeof(hc->expr), "(\xE2\x88\x92"); hc_update_expr_display(hc); return; }
    if (n >= 4 && strcmp(hc->expr + n - 4, "(\xE2\x88\x92") == 0) {
        hc->expr[n - 4] = '\0'; hc_update_expr_display(hc); return;
    }
    size_t start = n;
    while (start > 0 && (isdigit((unsigned char)hc->expr[start - 1]) || hc->expr[start - 1] == '.')) start--;
    if (start >= 4 && strncmp(hc->expr + start - 4, "(\xE2\x88\x92", 4) == 0) {
        memmove(hc->expr + start - 4, hc->expr + start, n - start + 1);
    } else if (n + 5 < MAX_EXPR_LEN) {
        memmove(hc->expr + start + 4, hc->expr + start, n - start + 1);
        memcpy(hc->expr + start, "(\xE2\x88\x92", 4);
    }
    hc_update_expr_display(hc);
}

static void hc_evaluate_commit(HikmahCalc *hc) {
    if (!hc->expr[0]) return;
    double val = 0.0;
    char err[64] = "";
    if (!hc_eval_expression(hc->expr, hc->use_rad, &val, err, sizeof(err))) {
        if (hc->preview_lbl) {
            gtk_style_context_add_class(gtk_widget_get_style_context(hc->preview_lbl), "hc-preview-err");
            gtk_label_set_text(GTK_LABEL(hc->preview_lbl), err[0] ? err : "Format error");
        }
        return;
    }
    char fmt_commas[96], fmt_raw[96];
    hc_format_number(val, fmt_commas, sizeof(fmt_commas), true);
    hc_format_number(val, fmt_raw,    sizeof(fmt_raw),    false);
    if (hc_expression_has_operator_or_func(hc->expr)) hc_push_history(hc, hc->expr, fmt_commas);
    snprintf(hc->expr, sizeof(hc->expr), "%s", fmt_raw);
    hc->just_evaluated = true;
    hc_update_expr_display(hc);
}

/* ==================== KEYPAD & SCIENTIFIC CALLBACKS ==================== */
static void on_key_clicked(GtkWidget *btn, gpointer data) {
    HikmahCalc *hc = (HikmahCalc *)data;
    const char *act = (const char *)g_object_get_data(G_OBJECT(btn), "k-act");
    if (!act) return;
    if (strcmp(act, "C") == 0) { hc->expr[0] = '\0'; hc->just_evaluated = false; hc_update_expr_display(hc); }
    else if (strcmp(act, "()") == 0)  hc_smart_paren(hc);
    else if (strcmp(act, "+/-") == 0) hc_toggle_sign(hc);
    else if (strcmp(act, "=") == 0)   hc_evaluate_commit(hc);
    else if (strcmp(act, "+") == 0 || strcmp(act, "\xE2\x88\x92") == 0 ||
             strcmp(act, "\xC3\x97") == 0 || strcmp(act, "\xC3\xB7") == 0 || strcmp(act, "^") == 0)
        hc_append_token(hc, act, true);
    else hc_append_token(hc, act, false);
}

static void on_tb_history_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahCalc *hc = (HikmahCalc *)data;
    hc->hist_open = !hc->hist_open;
    if (hc->hist_open) {
        hc_rebuild_history_ui(hc);
        gtk_stack_set_visible_child_name(GTK_STACK(hc->left3_stack), "history");
    } else {
        gtk_stack_set_visible_child_name(GTK_STACK(hc->left3_stack), "keypad");
    }
    if (hc->tb_hist_da) gtk_widget_queue_draw(hc->tb_hist_da);
}

static void on_tb_bksp_clicked(GtkWidget *b, gpointer data) { (void)b; hc_backspace((HikmahCalc *)data); }

static void hc_sync_sci_labels(HikmahCalc *hc) {
    const char *norm_lbl[9] = { "sin", "cos", "tan", "ln", "log", "1/x", "e\xCB\xA3", "x\xC2\xB2", "x\xCA\xB8" };
    const char *norm_act[9] = { "sin(", "cos(", "tan(", "ln(", "log(", "1\xC3\xB7", "e^(", "^2", "^(" };
    const char *inv_lbl[9]  = { "sin\xE2\x81\xBB\xC2\xB9", "cos\xE2\x81\xBB\xC2\xB9", "tan\xE2\x81\xBB\xC2\xB9",
                                "sinh", "cosh", "tanh", "2\xCB\xA3", "x\xC2\xB3", "x!" };
    const char *inv_act[9]  = { "sin\xE2\x81\xBB\xC2\xB9(", "cos\xE2\x81\xBB\xC2\xB9(", "tan\xE2\x81\xBB\xC2\xB9(",
                                "sinh(", "cosh(", "tanh(", "2^(", "^3", "!" };
    for (int i = 0; i < 9; i++) {
        if (!hc->sci_fn_btns[i]) continue;
        gtk_button_set_label(GTK_BUTTON(hc->sci_fn_btns[i]), hc->sci_inv ? inv_lbl[i] : norm_lbl[i]);
        g_object_set_data(G_OBJECT(hc->sci_fn_btns[i]), "k-act", (gpointer)(hc->sci_inv ? inv_act[i] : norm_act[i]));
    }
    if (hc->sci_inv_btn) {
        GtkStyleContext *sc = gtk_widget_get_style_context(hc->sci_inv_btn);
        if (hc->sci_inv) gtk_style_context_add_class(sc, "active");
        else gtk_style_context_remove_class(sc, "active");
    }
}

static void on_sci_inv_clicked(GtkWidget *b, gpointer data) {
    (void)b; HikmahCalc *hc = (HikmahCalc *)data; hc->sci_inv = !hc->sci_inv; hc_sync_sci_labels(hc);
}

static void on_sci_rad_clicked(GtkWidget *b, gpointer data) {
    (void)b; HikmahCalc *hc = (HikmahCalc *)data; hc->use_rad = !hc->use_rad;
    if (hc->sci_rad_btn) gtk_button_set_label(GTK_BUTTON(hc->sci_rad_btn), hc->use_rad ? "Rad" : "Deg");
    hc_update_expr_display(hc);
}

static void hc_apply_window_mode(HikmahCalc *hc) {
    if (!hc->win) return;
    int wa_w = 1366, wa_h = 768;
    GdkDisplay *disp = gdk_display_get_default();
    if (disp) {
        GdkMonitor *mon = gdk_display_get_primary_monitor(disp);
        if (!mon) mon = gdk_display_get_monitor(disp, 0);
        if (mon) {
            GdkRectangle wa = {0, 0, 0, 0};
            gdk_monitor_get_workarea(mon, &wa);
            if (wa.width > 200)  wa_w = wa.width;
            if (wa.height > 200) wa_h = wa.height;
        }
    }

    gtk_window_unmaximize(GTK_WINDOW(hc->win));
    gtk_window_set_resizable(GTK_WINDOW(hc->win), FALSE);

    if (hc->sci_mode) {
        int sw = (wa_w - 32 < 700) ? (wa_w - 32) : 700;
        int sh = (wa_h - 48 < 480) ? (wa_h - 48) : 480;
        if (sw < 600) sw = 600;
        if (sh < 410) sh = 410;

        int kh_w  = sw - 28;
        if (kh_w > 662) kh_w = 662;
        int sci_w = ((kh_w - 10) * 3) / 7;
        int std_w = (kh_w - 10) - sci_w;

        if (hc->sci_grid) {
            gtk_widget_set_no_show_all(hc->sci_grid, FALSE);
            gtk_widget_show_all(hc->sci_grid);
            gtk_widget_set_size_request(hc->sci_grid, sci_w, -1);
        }
        if (hc->std_grid) {
            gtk_widget_set_size_request(hc->std_grid, std_w, -1);
        }
        if (hc->keypad_holder) {
            gtk_widget_set_halign(hc->keypad_holder, GTK_ALIGN_CENTER);
            gtk_widget_set_valign(hc->keypad_holder, GTK_ALIGN_FILL);
            gtk_widget_set_size_request(hc->keypad_holder, kh_w, -1);
        }

        GdkGeometry geom;
        memset(&geom, 0, sizeof(geom));
        geom.min_width  = sw;
        geom.min_height = sh;
        geom.max_width  = sw;
        geom.max_height = sh;
        gtk_window_set_geometry_hints(GTK_WINDOW(hc->win), NULL, &geom,
                                      GDK_HINT_MIN_SIZE | GDK_HINT_MAX_SIZE);
        gtk_widget_set_size_request(hc->win, sw, sh);
        gtk_window_resize(GTK_WINDOW(hc->win), sw, sh);
    } else {
        int pw = (wa_w - 24 < 356) ? (wa_w - 24) : 356;
        int ph = (wa_h - 44 < 580) ? (wa_h - 44) : 580;
        if (pw < 290) pw = 290;
        if (ph < 460) ph = 460;

        if (hc->sci_grid) {
            gtk_widget_set_no_show_all(hc->sci_grid, TRUE);
            gtk_widget_hide(hc->sci_grid);
            gtk_widget_set_size_request(hc->sci_grid, -1, -1);
        }
        if (hc->std_grid) {
            gtk_widget_set_size_request(hc->std_grid, -1, -1);
        }
        if (hc->keypad_holder) {
            gtk_widget_set_halign(hc->keypad_holder, GTK_ALIGN_FILL);
            gtk_widget_set_valign(hc->keypad_holder, GTK_ALIGN_FILL);
            gtk_widget_set_size_request(hc->keypad_holder, -1, -1);
        }

        GdkGeometry geom;
        memset(&geom, 0, sizeof(geom));
        geom.min_width  = pw;
        geom.min_height = ph;
        geom.max_width  = pw;
        geom.max_height = ph;
        gtk_window_set_geometry_hints(GTK_WINDOW(hc->win), NULL, &geom,
                                      GDK_HINT_MIN_SIZE | GDK_HINT_MAX_SIZE);
        gtk_widget_set_size_request(hc->win, pw, ph);
        gtk_window_resize(GTK_WINDOW(hc->win), pw, ph);
    }
    hc_apply_css(hc);
}

static void on_tb_sci_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahCalc *hc = (HikmahCalc *)data;
    hc->sci_mode = !hc->sci_mode;
    hc_apply_window_mode(hc);
}

/* ==================== UNIT CONVERTER (EXACT SAMSUNG ONE UI) ==================== */
static void hc_refresh_conv_ui(HikmahCalc *hc) {
    if (!hc->conv_val_lbl[0] || !hc->conv_val_lbl[1]) return;
    const UnitCategory *cat = hc_unit_get_category(hc->conv_cat);
    int idx0 = gtk_combo_box_get_active(GTK_COMBO_BOX(hc->conv_combo[0]));
    int idx1 = gtk_combo_box_get_active(GTK_COMBO_BOX(hc->conv_combo[1]));
    if (idx0 < 0 || idx0 >= cat->count) idx0 = 0;
    if (idx1 < 0 || idx1 >= cat->count) idx1 = 0;

    int src = hc->conv_active_field;
    int dst = 1 - src;
    double in_v = strtod(hc->conv_buf[src], NULL);
    double out_v = hc_unit_convert(hc->conv_cat, src == 0 ? idx0 : idx1, src == 0 ? idx1 : idx0, in_v);

    char out_fmt[96], in_fmt[96];
    hc_format_number(out_v, out_fmt, sizeof(out_fmt), true);
    snprintf(in_fmt, sizeof(in_fmt), "%s", hc->conv_buf[src][0] ? hc->conv_buf[src] : "0");

    gtk_label_set_text(GTK_LABEL(hc->conv_val_lbl[src]), in_fmt);
    gtk_label_set_text(GTK_LABEL(hc->conv_val_lbl[dst]), out_fmt);
    gtk_label_set_text(GTK_LABEL(hc->conv_sym_lbl[0]), cat->units[idx0].symbol);
    gtk_label_set_text(GTK_LABEL(hc->conv_sym_lbl[1]), cat->units[idx1].symbol);

    for (int i = 0; i < 2; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(hc->conv_val_lbl[i]);
        if (i == src) gtk_style_context_add_class(sc, "active");
        else gtk_style_context_remove_class(sc, "active");
    }
}

static void hc_load_conv_category(HikmahCalc *hc, int cat_idx) {
    hc->conv_cat = cat_idx;
    hc->conv_updating = true;
    const UnitCategory *cat = hc_unit_get_category(cat_idx);
    for (int i = 0; i < hc_unit_category_count() && i < 10; i++) {
        if (!hc->conv_cat_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(hc->conv_cat_btns[i]);
        if (i == cat_idx) gtk_style_context_add_class(sc, "active");
        else gtk_style_context_remove_class(sc, "active");
    }
    for (int k = 0; k < 2; k++) {
        gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(hc->conv_combo[k]));
        for (int u = 0; u < cat->count; u++) {
            gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(hc->conv_combo[k]), cat->units[u].name);
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(hc->conv_combo[k]), k == 0 ? cat->default_from : cat->default_to);
    }
    snprintf(hc->conv_buf[0], sizeof(hc->conv_buf[0]), "1");
    snprintf(hc->conv_buf[1], sizeof(hc->conv_buf[1]), "0");
    hc->conv_active_field = 0;
    hc->conv_updating = false;
    hc_refresh_conv_ui(hc);
}

static void on_conv_cat_clicked(GtkWidget *btn, gpointer data) {
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "cat-idx"));
    hc_load_conv_category((HikmahCalc *)data, idx);
}

static void on_conv_combo_changed(GtkComboBox *cb, gpointer data) {
    (void)cb;
    HikmahCalc *hc = (HikmahCalc *)data;
    if (!hc->conv_updating) hc_refresh_conv_ui(hc);
}

static gboolean on_conv_row_click(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)ev;
    HikmahCalc *hc = (HikmahCalc *)data;
    int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "row-idx"));
    if (idx != hc->conv_active_field) {
        const char *txt = gtk_label_get_text(GTK_LABEL(hc->conv_val_lbl[idx]));
        size_t j = 0;
        for (const char *p = txt; p && *p && j < sizeof(hc->conv_buf[0]) - 1; p++) {
            if (*p != ',') hc->conv_buf[idx][j++] = *p;
        }
        hc->conv_buf[idx][j] = '\0';
        hc->conv_active_field = idx;
        hc_refresh_conv_ui(hc);
    }
    return TRUE;
}

static void hc_conv_input(HikmahCalc *hc, const char *act) {
    int f = hc->conv_active_field;
    char *buf = hc->conv_buf[f];
    size_t n = strlen(buf);

    if (strcmp(act, "C") == 0) {
        snprintf(buf, 64, "0");
    } else if (strcmp(act, "BK") == 0) {
        if (n <= 1 || (n == 2 && buf[0] == '-')) snprintf(buf, 64, "0");
        else buf[n - 1] = '\0';
    } else if (strcmp(act, "UP") == 0) {
        hc->conv_active_field = 0;
    } else if (strcmp(act, "DN") == 0) {
        hc->conv_active_field = 1;
    } else if (strcmp(act, "+/-") == 0) {
        if (buf[0] == '-') memmove(buf, buf + 1, n);
        else if (strcmp(buf, "0") != 0 && n + 2 < 64) { memmove(buf + 1, buf, n + 1); buf[0] = '-'; }
    } else if (strcmp(act, ".") == 0) {
        if (!strchr(buf, '.') && n + 2 < 64) strcat(buf, ".");
    } else if (isdigit((unsigned char)act[0])) {
        if (strcmp(buf, "0") == 0) snprintf(buf, 64, "%s", act);
        else if (strcmp(buf, "-0") == 0) snprintf(buf, 64, "-%s", act);
        else if (n + 2 < 64) strcat(buf, act);
    }
    hc_refresh_conv_ui(hc);
}

static void on_conv_key_clicked(GtkWidget *btn, gpointer data) {
    const char *act = (const char *)g_object_get_data(G_OBJECT(btn), "c-act");
    if (act) hc_conv_input((HikmahCalc *)data, act);
}

static void on_tb_ruler_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahCalc *hc = (HikmahCalc *)data;
    if (hc->sci_mode) {
        hc->sci_mode = false;
        hc_apply_window_mode(hc);
    }
    hc_refresh_conv_ui(hc);
    gtk_stack_set_visible_child_name(GTK_STACK(hc->root_stack), "converter");
}

static void on_conv_back_clicked(GtkWidget *b, gpointer data) {
    (void)b;
    HikmahCalc *hc = (HikmahCalc *)data;
    gtk_stack_set_visible_child_name(GTK_STACK(hc->root_stack), "calc");
}

/* ==================== KEYBOARD SHORTCUTS ==================== */
static gboolean on_win_key_press(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    HikmahCalc *hc = (HikmahCalc *)data;
    if (ev->keyval == GDK_KEY_F11) return TRUE;
    if (ev->state & GDK_CONTROL_MASK) return FALSE;

    const char *cur = gtk_stack_get_visible_child_name(GTK_STACK(hc->root_stack));
    bool in_conv = (cur && strcmp(cur, "converter") == 0);
    guint k = ev->keyval;

    if (in_conv) {
        if (k == GDK_KEY_Escape) { on_conv_back_clicked(NULL, hc); return TRUE; }
        if (k >= GDK_KEY_0 && k <= GDK_KEY_9) { char d[2] = { (char)('0' + (k - GDK_KEY_0)), 0 }; hc_conv_input(hc, d); return TRUE; }
        if (k >= GDK_KEY_KP_0 && k <= GDK_KEY_KP_9) { char d[2] = { (char)('0' + (k - GDK_KEY_KP_0)), 0 }; hc_conv_input(hc, d); return TRUE; }
        if (k == GDK_KEY_period || k == GDK_KEY_KP_Decimal) { hc_conv_input(hc, "."); return TRUE; }
        if (k == GDK_KEY_BackSpace) { hc_conv_input(hc, "BK"); return TRUE; }
        if (k == GDK_KEY_Delete || k == GDK_KEY_c || k == GDK_KEY_C) { hc_conv_input(hc, "C"); return TRUE; }
        if (k == GDK_KEY_Up)   { hc_conv_input(hc, "UP"); return TRUE; }
        if (k == GDK_KEY_Down) { hc_conv_input(hc, "DN"); return TRUE; }
        return FALSE;
    }

    if (k >= GDK_KEY_0 && k <= GDK_KEY_9) {
        char d[2] = { (char)('0' + (k - GDK_KEY_0)), 0 };
        hc_close_history_if_open(hc);
        hc_append_token(hc, d, false);
        return TRUE;
    }
    if (k >= GDK_KEY_KP_0 && k <= GDK_KEY_KP_9) {
        char d[2] = { (char)('0' + (k - GDK_KEY_KP_0)), 0 };
        hc_close_history_if_open(hc);
        hc_append_token(hc, d, false);
        return TRUE;
    }
    switch (k) {
        case GDK_KEY_plus: case GDK_KEY_KP_Add:         hc_append_token(hc, "+", true); return TRUE;
        case GDK_KEY_minus: case GDK_KEY_KP_Subtract:   hc_append_token(hc, "\xE2\x88\x92", true); return TRUE;
        case GDK_KEY_asterisk: case GDK_KEY_KP_Multiply:hc_append_token(hc, "\xC3\x97", true); return TRUE;
        case GDK_KEY_slash: case GDK_KEY_KP_Divide:     hc_append_token(hc, "\xC3\xB7", true); return TRUE;
        case GDK_KEY_period: case GDK_KEY_KP_Decimal:   hc_append_token(hc, ".", false); return TRUE;
        case GDK_KEY_parenleft:                         hc_append_token(hc, "(", false); return TRUE;
        case GDK_KEY_parenright:                        hc_append_token(hc, ")", false); return TRUE;
        case GDK_KEY_percent:                           hc_append_token(hc, "%", false); return TRUE;
        case GDK_KEY_asciicircum:                       hc_append_token(hc, "^", true); return TRUE;
        case GDK_KEY_Return: case GDK_KEY_KP_Enter: case GDK_KEY_equal:
            hc_evaluate_commit(hc); return TRUE;
        case GDK_KEY_BackSpace:                         hc_backspace(hc); return TRUE;
        case GDK_KEY_Escape: case GDK_KEY_Delete:
            hc->expr[0] = '\0'; hc->just_evaluated = false; hc_update_expr_display(hc); return TRUE;
        default: break;
    }
    return FALSE;
}

/* ==================== UI BUILDERS ==================== */
static GtkWidget *make_key_btn(HikmahCalc *hc, const char *lbl, const char *act, const char *extra_cls) {
    GtkWidget *b = gtk_button_new_with_label(lbl);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_widget_set_hexpand(b, TRUE);
    gtk_widget_set_vexpand(b, TRUE);
    GtkStyleContext *sc = gtk_widget_get_style_context(b);
    gtk_style_context_add_class(sc, "hc-key");
    if (extra_cls && extra_cls[0]) gtk_style_context_add_class(sc, extra_cls);
    g_object_set_data(G_OBJECT(b), "k-act", (gpointer)act);
    g_signal_connect(b, "clicked", G_CALLBACK(on_key_clicked), hc);
    return b;
}

static GtkWidget *build_calc_page(HikmahCalc *hc) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_set_border_width(GTK_CONTAINER(root), 14);

    GtkWidget *disp = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_size_request(disp, -1, 110);

    hc->expr_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(hc->expr_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(hc->expr_scroll), FALSE);
    gtk_widget_set_size_request(hc->expr_scroll, -1, 62);

    hc->expr_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hc->expr_lbl), 1.0f);
    gtk_label_set_selectable(GTK_LABEL(hc->expr_lbl), TRUE);
    gtk_widget_set_can_focus(hc->expr_lbl, FALSE);
    gtk_widget_set_hexpand(hc->expr_lbl, TRUE);
    gtk_widget_set_halign(hc->expr_lbl, GTK_ALIGN_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->expr_lbl), "hc-expr-lbl");
    gtk_container_add(GTK_CONTAINER(hc->expr_scroll), hc->expr_lbl);

    hc->preview_lbl = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(hc->preview_lbl), 1.0f);
    gtk_label_set_ellipsize(GTK_LABEL(hc->preview_lbl), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->preview_lbl), "hc-preview-lbl");

    gtk_box_pack_start(GTK_BOX(disp), hc->expr_scroll, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(disp), hc->preview_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), disp, FALSE, FALSE, 0);

    GtkWidget *tbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *b_hist  = make_tb_icon_btn(hc, TB_IC_HISTORY, "Calculation history",   G_CALLBACK(on_tb_history_clicked), &hc->tb_hist_da);
    GtkWidget *b_ruler = make_tb_icon_btn(hc, TB_IC_RULER,   "Unit converter",        G_CALLBACK(on_tb_ruler_clicked),   &hc->tb_ruler_da);
    GtkWidget *b_sci   = make_tb_icon_btn(hc, TB_IC_SCI,     "Scientific calculator", G_CALLBACK(on_tb_sci_clicked),     &hc->tb_sci_da);
    hc->tb_bksp_btn    = make_tb_icon_btn(hc, TB_IC_BACKSP,  "Backspace",             G_CALLBACK(on_tb_bksp_clicked),    &hc->tb_bksp_da);

    gtk_box_pack_start(GTK_BOX(tbar), b_hist,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tbar), b_ruler, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tbar), b_sci,   FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tbar), hc->tb_bksp_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), tbar, FALSE, FALSE, 4);

    GtkWidget *sep = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "hc-sep");
    gtk_box_pack_start(GTK_BOX(root), sep, FALSE, FALSE, 0);

    hc->keypad_holder = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_hexpand(hc->keypad_holder, TRUE);
    gtk_widget_set_vexpand(hc->keypad_holder, TRUE);
    gtk_box_pack_start(GTK_BOX(root), hc->keypad_holder, TRUE, TRUE, 4);

    hc->sci_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(hc->sci_grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(hc->sci_grid), 10);
    gtk_grid_set_row_homogeneous(GTK_GRID(hc->sci_grid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(hc->sci_grid), TRUE);

    hc->sci_inv_btn = gtk_button_new_with_label("\xE2\x87\x84");
    gtk_widget_set_can_focus(hc->sci_inv_btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->sci_inv_btn), "hc-key-sci");
    g_signal_connect(hc->sci_inv_btn, "clicked", G_CALLBACK(on_sci_inv_clicked), hc);
    gtk_grid_attach(GTK_GRID(hc->sci_grid), hc->sci_inv_btn, 0, 0, 1, 1);

    hc->sci_rad_btn = gtk_button_new_with_label("Deg");
    gtk_widget_set_can_focus(hc->sci_rad_btn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->sci_rad_btn), "hc-key-sci");
    g_signal_connect(hc->sci_rad_btn, "clicked", G_CALLBACK(on_sci_rad_clicked), hc);
    gtk_grid_attach(GTK_GRID(hc->sci_grid), hc->sci_rad_btn, 1, 0, 1, 1);

    GtkWidget *b_sqrt = gtk_button_new_with_label("\xE2\x88\x9A");
    gtk_widget_set_can_focus(b_sqrt, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_sqrt), "hc-key-sci");
    g_object_set_data(G_OBJECT(b_sqrt), "k-act", (gpointer)"\xE2\x88\x9A(");
    g_signal_connect(b_sqrt, "clicked", G_CALLBACK(on_key_clicked), hc);
    gtk_grid_attach(GTK_GRID(hc->sci_grid), b_sqrt, 2, 0, 1, 1);

    int fi = 0;
    for (int r = 1; r <= 3; r++) {
        for (int c = 0; c < 3; c++) {
            GtkWidget *fb = gtk_button_new_with_label("");
            gtk_widget_set_can_focus(fb, FALSE);
            gtk_style_context_add_class(gtk_widget_get_style_context(fb), "hc-key-sci");
            g_signal_connect(fb, "clicked", G_CALLBACK(on_key_clicked), hc);
            hc->sci_fn_btns[fi++] = fb;
            gtk_grid_attach(GTK_GRID(hc->sci_grid), fb, c, r, 1, 1);
        }
    }
    const char *row4_lbl[3] = { "|x|", "\xCF\x80", "e" };
    const char *row4_act[3] = { "abs(", "\xCF\x80", "e" };
    for (int c = 0; c < 3; c++) {
        GtkWidget *cb = gtk_button_new_with_label(row4_lbl[c]);
        gtk_widget_set_can_focus(cb, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(cb), "hc-key-sci");
        g_object_set_data(G_OBJECT(cb), "k-act", (gpointer)row4_act[c]);
        g_signal_connect(cb, "clicked", G_CALLBACK(on_key_clicked), hc);
        gtk_grid_attach(GTK_GRID(hc->sci_grid), cb, c, 4, 1, 1);
    }
    hc_sync_sci_labels(hc);
    gtk_widget_show_all(hc->sci_grid);
    gtk_widget_set_no_show_all(hc->sci_grid, TRUE);
    gtk_widget_hide(hc->sci_grid);
    gtk_box_pack_start(GTK_BOX(hc->keypad_holder), hc->sci_grid, FALSE, FALSE, 0);

    hc->std_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(hc->std_grid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(hc->std_grid), TRUE);
    gtk_grid_set_row_homogeneous(GTK_GRID(hc->std_grid), TRUE);
    gtk_widget_set_hexpand(hc->std_grid, TRUE);
    gtk_widget_set_vexpand(hc->std_grid, TRUE);
    gtk_box_pack_start(GTK_BOX(hc->keypad_holder), hc->std_grid, TRUE, TRUE, 0);

    hc->left3_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hc->left3_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(hc->left3_stack), 130);

    GtkWidget *kp3 = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(kp3), 10);
    gtk_grid_set_column_spacing(GTK_GRID(kp3), 10);
    gtk_grid_set_row_homogeneous(GTK_GRID(kp3), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(kp3), TRUE);

    const char *k_lbl[5][3] = {
        { "C",   "()", "%" },
        { "7",   "8",  "9" },
        { "4",   "5",  "6" },
        { "1",   "2",  "3" },
        { "+/-", "0",  "." }
    };
    const char *k_cls[5][3] = {
        { "hc-key-clear", "hc-key-op", "hc-key-op" },
        { "", "", "" }, { "", "", "" }, { "", "", "" }, { "", "", "" }
    };
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 3; c++) {
            gtk_grid_attach(GTK_GRID(kp3), make_key_btn(hc, k_lbl[r][c], k_lbl[r][c], k_cls[r][c]), c, r, 1, 1);
        }
    }

    GtkWidget *hist_pane = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    hc->hist_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(hc->hist_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    hc->hist_list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_container_add(GTK_CONTAINER(hc->hist_scroll), hc->hist_list_box);

    hc->hist_clear_btn = gtk_button_new_with_label("Clear history");
    gtk_widget_set_can_focus(hc->hist_clear_btn, FALSE);
    gtk_widget_set_halign(hc->hist_clear_btn, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(hc->hist_clear_btn), "hc-hist-clear");
    g_signal_connect(hc->hist_clear_btn, "clicked", G_CALLBACK(on_hist_clear_clicked), hc);

    gtk_box_pack_start(GTK_BOX(hist_pane), hc->hist_scroll, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(hist_pane), hc->hist_clear_btn, FALSE, FALSE, 4);

    gtk_stack_add_named(GTK_STACK(hc->left3_stack), kp3,       "keypad");
    gtk_stack_add_named(GTK_STACK(hc->left3_stack), hist_pane, "history");
    gtk_widget_set_hexpand(hc->left3_stack, TRUE);
    gtk_widget_set_vexpand(hc->left3_stack, TRUE);
    gtk_grid_attach(GTK_GRID(hc->std_grid), hc->left3_stack, 0, 0, 3, 1);

    GtkWidget *op_col = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(op_col), 10);
    gtk_grid_set_row_homogeneous(GTK_GRID(op_col), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(op_col), TRUE);
    gtk_widget_set_hexpand(op_col, TRUE);
    gtk_widget_set_vexpand(op_col, TRUE);
    const char *ops[5] = { "\xC3\xB7", "\xC3\x97", "\xE2\x88\x92", "+", "=" };
    for (int r = 0; r < 5; r++) {
        gtk_grid_attach(GTK_GRID(op_col),
            make_key_btn(hc, ops[r], ops[r], r == 4 ? "hc-key-eq" : "hc-key-op"),
            0, r, 1, 1);
    }
    gtk_grid_attach(GTK_GRID(hc->std_grid), op_col, 3, 0, 1, 1);

    return root;
}

static GtkWidget *build_converter_page(HikmahCalc *hc) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 14);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *bb = gtk_button_new_with_label("\xE2\x80\xB9");
    gtk_button_set_relief(GTK_BUTTON(bb), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(bb, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(bb), "hc-tb-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(bb), "hc-conv-title");
    g_signal_connect(bb, "clicked", G_CALLBACK(on_conv_back_clicked), hc);
    GtkWidget *tl = gtk_label_new("Unit converter");
    gtk_label_set_xalign(GTK_LABEL(tl), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(tl), "hc-conv-title");
    gtk_box_pack_start(GTK_BOX(hdr), bb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), tl, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(root), hdr, FALSE, FALSE, 0);

    GtkWidget *csc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(csc), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(csc), FALSE);
    GtkWidget *crow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    for (int i = 0; i < hc_unit_category_count() && i < 10; i++) {
        const UnitCategory *cat = hc_unit_get_category(i);
        GtkWidget *tb = gtk_button_new_with_label(cat->name);
        gtk_button_set_relief(GTK_BUTTON(tb), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(tb, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(tb), "hc-conv-tab");
        g_object_set_data(G_OBJECT(tb), "cat-idx", GINT_TO_POINTER(i));
        g_signal_connect(tb, "clicked", G_CALLBACK(on_conv_cat_clicked), hc);
        hc->conv_cat_btns[i] = tb;
        gtk_box_pack_start(GTK_BOX(crow), tb, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(csc), crow);
    gtk_box_pack_start(GTK_BOX(root), csc, FALSE, FALSE, 2);

    for (int k = 0; k < 2; k++) {
        if (k == 1) {
            GtkWidget *sp = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
            gtk_style_context_add_class(gtk_widget_get_style_context(sp), "hc-sep");
            gtk_box_pack_start(GTK_BOX(root), sp, FALSE, FALSE, 0);
        }
        GtkWidget *eb = gtk_event_box_new();
        g_object_set_data(G_OBJECT(eb), "row-idx", GINT_TO_POINTER(k));
        g_signal_connect(eb, "button-press-event", G_CALLBACK(on_conv_row_click), hc);
        hc->conv_box[k] = eb;

        GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_style_context_add_class(gtk_widget_get_style_context(vb), "hc-conv-row");
        hc->conv_combo[k] = gtk_combo_box_text_new();
        gtk_widget_set_halign(hc->conv_combo[k], GTK_ALIGN_START);
        g_signal_connect(hc->conv_combo[k], "changed", G_CALLBACK(on_conv_combo_changed), hc);

        GtkWidget *vr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        hc->conv_val_lbl[k] = gtk_label_new("0");
        gtk_label_set_xalign(GTK_LABEL(hc->conv_val_lbl[k]), 1.0f);
        gtk_label_set_ellipsize(GTK_LABEL(hc->conv_val_lbl[k]), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(hc->conv_val_lbl[k]), "hc-conv-val");
        hc->conv_sym_lbl[k] = gtk_label_new("");
        gtk_style_context_add_class(gtk_widget_get_style_context(hc->conv_sym_lbl[k]), "hc-conv-sym");
        gtk_box_pack_start(GTK_BOX(vr), hc->conv_val_lbl[k], TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(vr), hc->conv_sym_lbl[k], FALSE, FALSE, 0);

        gtk_box_pack_start(GTK_BOX(vb), hc->conv_combo[k], FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(vb), vr, FALSE, FALSE, 2);
        gtk_container_add(GTK_CONTAINER(eb), vb);
        gtk_box_pack_start(GTK_BOX(root), eb, FALSE, FALSE, 0);
    }

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);

    const char *clbl[4][4] = {
        { "7",   "8", "9", "\xE2\x8C\xAB" },
        { "4",   "5", "6", "C" },
        { "1",   "2", "3", "\xE2\x86\x91" },
        { "+/-", "0", ".", "\xE2\x86\x93" }
    };
    const char *cact[4][4] = {
        { "7",   "8", "9", "BK" },
        { "4",   "5", "6", "C"  },
        { "1",   "2", "3", "UP" },
        { "+/-", "0", ".", "DN" }
    };
    const char *ccls[4][4] = {
        { "", "", "", "hc-key-op" },
        { "", "", "", "hc-key-clear" },
        { "", "", "", "hc-key-op" },
        { "", "", "", "hc-key-op" }
    };
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            GtkWidget *b = gtk_button_new_with_label(clbl[r][c]);
            gtk_widget_set_can_focus(b, FALSE);
            gtk_widget_set_hexpand(b, TRUE);
            gtk_widget_set_vexpand(b, TRUE);
            GtkStyleContext *sc = gtk_widget_get_style_context(b);
            gtk_style_context_add_class(sc, "hc-key");
            if (ccls[r][c][0]) gtk_style_context_add_class(sc, ccls[r][c]);
            g_object_set_data(G_OBJECT(b), "c-act", (gpointer)cact[r][c]);
            g_signal_connect(b, "clicked", G_CALLBACK(on_conv_key_clicked), hc);
            gtk_grid_attach(GTK_GRID(grid), b, c, r, 1, 1);
        }
    }
    gtk_box_pack_start(GTK_BOX(root), grid, TRUE, TRUE, 6);

    hc_load_conv_category(hc, 0);
    return root;
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);

    HikmahCalc hc;
    memset(&hc, 0, sizeof(hc));
    const char *hd = g_get_home_dir();
    snprintf(hc.home_dir,  sizeof(hc.home_dir),  "%s", (hd && hd[0]) ? hd : "/home/admin");
    snprintf(hc.conf_path, sizeof(hc.conf_path), "%s/.config/hikmah/taskbar.conf", hc.home_dir);
    snprintf(hc.hist_path, sizeof(hc.hist_path), "%s/.config/hikmah/calc-history.txt", hc.home_dir);

    hc_read_theme_conf(&hc);
    hc_load_history(&hc);

    hc.win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_widget_set_name(hc.win, "hikmah-calc-win");
    gtk_window_set_title(GTK_WINDOW(hc.win), "Calculator");
    gtk_window_set_default_size(GTK_WINDOW(hc.win), 360, 585);
    gtk_window_set_icon_name(GTK_WINDOW(hc.win), "accessories-calculator");
    g_signal_connect(hc.win, "destroy",         G_CALLBACK(gtk_main_quit),    NULL);
    g_signal_connect(hc.win, "key-press-event", G_CALLBACK(on_win_key_press), &hc);

    hc.root_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(hc.root_stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(hc.root_stack), 150);
    gtk_stack_add_named(GTK_STACK(hc.root_stack), build_calc_page(&hc),      "calc");
    gtk_stack_add_named(GTK_STACK(hc.root_stack), build_converter_page(&hc), "converter");
    gtk_container_add(GTK_CONTAINER(hc.win), hc.root_stack);

    gtk_widget_show_all(hc.win);
    hc_apply_window_mode(&hc);
    g_timeout_add(600, on_theme_poll, &hc);

    gtk_main();
    return 0;
}
