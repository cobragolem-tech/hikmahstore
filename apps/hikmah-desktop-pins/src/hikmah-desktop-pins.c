#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <gdk/gdk.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#define ICON_DIR  "/usr/share/icons/hicolor/scalable/apps"
#define PIN_W     88
#define PIN_H     94
#define CELL_W    96
#define CELL_H    104
#define MARGIN_X  12
#define MARGIN_Y  12
#define DOCK_PAD  52
#define MAX_OCC   256

typedef struct {
    int col;
    int row;
} GridCell;

typedef struct {
    bool is_trash;
    GtkWidget *win;
    GtkWidget *da;
    int col, row;
    int prev_col, prev_row;
    double cur_x, cur_y;
    double target_x, target_y;
    bool anim_active;
    bool hover;
    bool drop_hover;
    bool dragging;
    double press_rx, press_ry;
    double start_x, start_y;
    bool moved;
    GdkPixbuf *pb_main;
    GdkPixbuf *pb_full;
} PinItem;

typedef struct {
    PinItem mypc;
    PinItem trash;
    bool trash_full;
    char home_dir[512];
    char conf_path[600];
    char trash_files[640];
    char xf_desk_dir[640];
    int inotify_fd;
    int wd_trash;
    int wd_desk_rc;
    int wd_desk_dir;
    GridCell occ[MAX_OCC];
    int occ_cnt;
    GtkCssProvider *css;
} PinsApp;

static PinsApp g_app;

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0,           M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r, M_PI * 0.5,  M_PI);
    cairo_arc(cr, x + r,     y + r,     r, M_PI,        M_PI * 1.5);
    cairo_close_path(cr);
}

static void spawn_cmd(const char *cmd) {
    gchar *argv[] = { "/bin/sh", "-c", (gchar *)cmd, NULL };
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static bool check_trash_full(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return false;
    struct dirent *de;
    bool full = false;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        full = true;
        break;
    }
    closedir(d);
    return full;
}

static GdkPixbuf *load_svg_icon(const char *name, int sz) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s.svg", ICON_DIR, name);
    if (access(p, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(p, sz, sz, TRUE, NULL);
        if (pb) return pb;
    }
    snprintf(p, sizeof(p), "%s/.local/share/icons/hicolor/scalable/apps/%s.svg", g_app.home_dir, name);
    if (access(p, R_OK) == 0) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(p, sz, sz, TRUE, NULL);
        if (pb) return pb;
    }
    GtkIconTheme *th = gtk_icon_theme_get_default();
    if (th && gtk_icon_theme_has_icon(th, name)) {
        return gtk_icon_theme_load_icon(th, name, sz, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
    }
    return NULL;
}

/* ==================== DESKTOP GRID & XFDESKTOP ICON COLLISION SYNC ==================== */
static void get_primary_geo(GdkRectangle *out) {
    out->x = 0; out->y = 0; out->width = 1280; out->height = 720;
    GdkDisplay *dp = gdk_display_get_default();
    if (!dp) return;
    GdkMonitor *mn = gdk_display_get_primary_monitor(dp);
    if (!mn) mn = gdk_display_get_monitor(dp, 0);
    if (mn) gdk_monitor_get_geometry(mn, out);
}

static void get_grid_dims(int *max_cols, int *max_rows) {
    GdkRectangle g;
    get_primary_geo(&g);
    int usable_w = g.width  - MARGIN_X * 2;
    int usable_h = g.height - MARGIN_Y - DOCK_PAD;
    int c = usable_w / CELL_W;
    int r = usable_h / CELL_H;
    *max_cols = (c < 2) ? 2 : c;
    *max_rows = (r < 2) ? 2 : r;
}

static void cell_to_xy(int col, int row, double *ox, double *oy) {
    GdkRectangle g;
    get_primary_geo(&g);
    int mc = 2, mr = 2;
    get_grid_dims(&mc, &mr);
    if (col < 0) col = 0;
    if (row < 0) row = 0;
    if (col >= mc) col = mc - 1;
    if (row >= mr) row = mr - 1;
    *ox = (double)(g.x + MARGIN_X + col * CELL_W + (CELL_W - PIN_W) / 2);
    *oy = (double)(g.y + MARGIN_Y + row * CELL_H + (CELL_H - PIN_H) / 2);
}

static void xy_to_cell(double x, double y, int *ocol, int *orow) {
    GdkRectangle g;
    get_primary_geo(&g);
    int mc = 2, mr = 2;
    get_grid_dims(&mc, &mr);
    double cx = x + PIN_W * 0.5 - (g.x + MARGIN_X);
    double cy = y + PIN_H * 0.5 - (g.y + MARGIN_Y);
    int c = (int)floor(cx / (double)CELL_W);
    int r = (int)floor(cy / (double)CELL_H);
    if (c < 0) c = 0;
    if (r < 0) r = 0;
    if (c >= mc) c = mc - 1;
    if (r >= mr) r = mr - 1;
    *ocol = c;
    *orow = r;
}

/* Parse xfdesktop's icons.screen*.rc so we know EVERY grid cell occupied by Desktop files/folders */
static void scan_xfdesktop_occupied_cells(void) {
    g_app.occ_cnt = 0;
    DIR *d = opendir(g_app.xf_desk_dir);
    if (!d) return;

    char best_rc[700] = "";
    time_t best_mt = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strncmp(de->d_name, "icons.screen", 12) != 0) continue;
        size_t len = strlen(de->d_name);
        if (len < 4 || strcmp(de->d_name + len - 3, ".rc") != 0) continue;
        char fp[700];
        snprintf(fp, sizeof(fp), "%s/%s", g_app.xf_desk_dir, de->d_name);
        struct stat st;
        if (stat(fp, &st) == 0 && st.st_mtime >= best_mt) {
            best_mt = st.st_mtime;
            snprintf(best_rc, sizeof(best_rc), "%s", fp);
        }
    }
    closedir(d);

    if (!best_rc[0]) return;
    FILE *f = fopen(best_rc, "r");
    if (!f) return;

    char line[512];
    char cur_item[512] = "";
    int cur_row = -1, cur_col = -1;
    bool cur_valid = false;

    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '[') {
            if (cur_valid && cur_row >= 0 && cur_col >= 0 && g_app.occ_cnt < MAX_OCC) {
                g_app.occ[g_app.occ_cnt].col = cur_col;
                g_app.occ[g_app.occ_cnt].row = cur_row;
                g_app.occ_cnt++;
            }
            cur_row = -1; cur_col = -1; cur_valid = false;
            snprintf(cur_item, sizeof(cur_item), "%s", line + 1);
            char *rb = strrchr(cur_item, ']');
            if (rb) *rb = '\0';
            if (cur_item[0] == '/' && access(cur_item, F_OK) == 0) cur_valid = true;
        } else if (strncmp(line, "row=", 4) == 0) {
            cur_row = atoi(line + 4);
        } else if (strncmp(line, "col=", 4) == 0) {
            cur_col = atoi(line + 4);
        }
    }
    if (cur_valid && cur_row >= 0 && cur_col >= 0 && g_app.occ_cnt < MAX_OCC) {
        g_app.occ[g_app.occ_cnt].col = cur_col;
        g_app.occ[g_app.occ_cnt].row = cur_row;
        g_app.occ_cnt++;
    }
    fclose(f);
}

static bool is_cell_occupied(int col, int row, const PinItem *ignore_pin) {
    const PinItem *other = (ignore_pin == &g_app.mypc) ? &g_app.trash : &g_app.mypc;
    if (other && other->col == col && other->row == row) return true;

    for (int i = 0; i < g_app.occ_cnt; i++) {
        if (g_app.occ[i].col == col && g_app.occ[i].row == row) return true;
    }
    return false;
}

static void find_nearest_free_cell(int pref_col, int pref_row, const PinItem *ignore_pin,
                                   int *out_col, int *out_row) {
    int mc = 2, mr = 2;
    get_grid_dims(&mc, &mr);
    if (pref_col < 0) pref_col = mc - 1;
    if (pref_row < 0) pref_row = 0;
    if (pref_col >= mc) pref_col = mc - 1;
    if (pref_row >= mr) pref_row = mr - 1;

    if (!is_cell_occupied(pref_col, pref_row, ignore_pin)) {
        *out_col = pref_col;
        *out_row = pref_row;
        return;
    }

    int best_c = pref_col, best_r = pref_row, best_dist = 999999;
    for (int c = mc - 1; c >= 0; c--) {
        for (int r = 0; r < mr; r++) {
            if (is_cell_occupied(c, r, ignore_pin)) continue;
            int dist = abs(c - pref_col) * 3 + abs(r - pref_row) * 2;
            if (dist < best_dist) {
                best_dist = dist;
                best_c = c;
                best_r = r;
            }
        }
    }
    *out_col = best_c;
    *out_row = best_r;
}

static void save_positions(void) {
    char d1[560];
    snprintf(d1, sizeof(d1), "%s/.config/hikmah", g_app.home_dir);
    mkdir(d1, 0755);
    FILE *f = fopen(g_app.conf_path, "w");
    if (!f) return;
    fprintf(f, "mypc_col=%d\nmypc_row=%d\ntrash_col=%d\ntrash_row=%d\n",
            g_app.mypc.col, g_app.mypc.row, g_app.trash.col, g_app.trash.row);
    fclose(f);
}

static void animate_pin_to_cell(PinItem *p, int col, int row) {
    p->col = col;
    p->row = row;
    cell_to_xy(col, row, &p->target_x, &p->target_y);
    p->anim_active = true;
}

static void load_positions(void) {
    int mc = 2, mr = 2;
    get_grid_dims(&mc, &mr);
    scan_xfdesktop_occupied_cells();

    int pc = mc - 1, pr = 0;
    int tc = mc - 1, tr = (mr > 1) ? 1 : 0;

    FILE *f = fopen(g_app.conf_path, "r");
    if (f) {
        char ln[128];
        while (fgets(ln, sizeof(ln), f)) {
            int v = 0;
            if (sscanf(ln, "mypc_col=%d",  &v) == 1) pc = v;
            if (sscanf(ln, "mypc_row=%d",  &v) == 1) pr = v;
            if (sscanf(ln, "trash_col=%d", &v) == 1) tc = v;
            if (sscanf(ln, "trash_row=%d", &v) == 1) tr = v;
        }
        fclose(f);
    }

    g_app.trash.col = -99; g_app.trash.row = -99;
    find_nearest_free_cell(pc, pr, &g_app.mypc, &g_app.mypc.col, &g_app.mypc.row);
    find_nearest_free_cell(tc, tr, &g_app.trash, &g_app.trash.col, &g_app.trash.row);

    cell_to_xy(g_app.mypc.col,  g_app.mypc.row,  &g_app.mypc.cur_x,  &g_app.mypc.cur_y);
    cell_to_xy(g_app.trash.col, g_app.trash.row, &g_app.trash.cur_x, &g_app.trash.cur_y);
    g_app.mypc.target_x  = g_app.mypc.cur_x;  g_app.mypc.target_y  = g_app.mypc.cur_y;
    g_app.trash.target_x = g_app.trash.cur_x; g_app.trash.target_y = g_app.trash.cur_y;
    save_positions();
}

static void apply_css(void) {
    static const char *css =
        "window.hp-win { background-color: transparent; }\n"
        "menu.hp-menu { background-color: #161b26; color: #f1f5f9;\n"
        "  border: 1px solid rgba(255,255,255,0.16); border-radius: 10px;\n"
        "  padding: 5px 0; min-width: 176px; }\n"
        "menu.hp-menu > menuitem { padding: 7px 14px; font-size: 12.5px; color: #f1f5f9; }\n"
        "menu.hp-menu > menuitem:hover { background-color: #0284c7; color: #ffffff; }\n"
        "menu.hp-menu > menuitem:disabled { color: rgba(148,163,184,0.48); }\n"
        "menu.hp-menu > separator { background-color: rgba(255,255,255,0.10);\n"
        "  min-height: 1px; margin: 4px 10px; }\n";
    g_app.css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(g_app.css, css, -1, NULL);
    GdkScreen *s = gdk_screen_get_default();
    if (s) gtk_style_context_add_provider_for_screen(
        s, GTK_STYLE_PROVIDER(g_app.css), GTK_STYLE_PROVIDER_PRIORITY_USER + 20);
}

/* ==================== CONTEXT MENUS (100% CLEAN, ZERO BLOAT) ==================== */
static void on_open_mypc(GtkMenuItem *m, gpointer d)  { (void)m; (void)d; spawn_cmd("nautilus --new-window computer:///"); }
static void on_manage_pc(GtkMenuItem *m, gpointer d)  { (void)m; (void)d; spawn_cmd("hikmah-monitor || xfce4-taskmanager"); }
static void on_settings(GtkMenuItem *m, gpointer d)   { (void)m; (void)d; spawn_cmd("hikmah-settings"); }
static void on_about_os(GtkMenuItem *m, gpointer d)   { (void)m; (void)d; spawn_cmd("hikmah-settings about"); }
static void on_open_trash(GtkMenuItem *m, gpointer d) { (void)m; (void)d; spawn_cmd("nautilus --new-window trash:///"); }
static void on_empty_trash(GtkMenuItem *m, gpointer d){ (void)m; (void)d; spawn_cmd("gio trash --empty"); }

static GtkWidget *add_mi(GtkWidget *menu, const char *lbl, GCallback cb, bool sens) {
    GtkWidget *mi = gtk_menu_item_new_with_label(lbl);
    gtk_widget_set_sensitive(mi, sens);
    if (cb) g_signal_connect(mi, "activate", cb, NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static void popup_pin_menu(PinItem *pin, GdkEventButton *ev) {
    GtkWidget *menu = gtk_menu_new();
    gtk_menu_set_reserve_toggle_size(GTK_MENU(menu), FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(menu), "hp-menu");

    if (pin->is_trash) {
        g_app.trash_full = check_trash_full(g_app.trash_files);
        add_mi(menu, "Open",              G_CALLBACK(on_open_trash),  TRUE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_mi(menu, "Empty Recycle Bin", G_CALLBACK(on_empty_trash), g_app.trash_full);
    } else {
        add_mi(menu, "Open",            G_CALLBACK(on_open_mypc), TRUE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_mi(menu, "Manage",          G_CALLBACK(on_manage_pc), TRUE);
        add_mi(menu, "Settings",        G_CALLBACK(on_settings),  TRUE);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        add_mi(menu, "About Hikmah OS", G_CALLBACK(on_about_os),  TRUE);
    }

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
}

/* ==================== RENDER PIN ICON + LABEL ==================== */
static gboolean on_pin_draw(GtkWidget *w, cairo_t *cr, gpointer d) {
    PinItem *pin = (PinItem *)d;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);

    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    if (pin->drop_hover && pin->is_trash) {
        rrect(cr, 2, 2, aw - 4, ah - 4, 10);
        cairo_set_source_rgba(cr, 0.06, 0.65, 0.91, 0.30);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.22, 0.78, 0.99, 0.85);
        cairo_set_line_width(cr, 1.6);
        cairo_stroke(cr);
    } else if (pin->hover || pin->dragging) {
        rrect(cr, 2, 2, aw - 4, ah - 4, 10);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, pin->dragging ? 0.22 : 0.14);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.28);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
    }

    GdkPixbuf *pb = (pin->is_trash && g_app.trash_full && pin->pb_full) ? pin->pb_full : pin->pb_main;
    if (pb) {
        int pw = gdk_pixbuf_get_width(pb), ph = gdk_pixbuf_get_height(pb);
        gdk_cairo_set_source_pixbuf(cr, pb, (aw - pw) * 0.5, 10.0 + (48.0 - ph) * 0.5);
        cairo_paint(cr);
    }

    const char *lbl = pin->is_trash ? "Trash" : "My PC";
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 12.0);
    cairo_text_extents_t ex;
    cairo_text_extents(cr, lbl, &ex);
    double tx = (aw - ex.width) * 0.5 - ex.x_bearing;
    double ty = 78.0;

    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.78);
    cairo_move_to(cr, tx + 1.0, ty + 1.2);
    cairo_show_text(cr, lbl);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.98);
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, lbl);
    return FALSE;
}

/* ==================== GRID DRAG, BOUNCE-BACK & DROP-SHIELD ==================== */
static gboolean on_enter(GtkWidget *w, GdkEventCrossing *e, gpointer d) {
    (void)w; (void)e; PinItem *p = (PinItem *)d; p->hover = true; gtk_widget_queue_draw(p->da); return FALSE;
}
static gboolean on_leave(GtkWidget *w, GdkEventCrossing *e, gpointer d) {
    (void)w; (void)e; PinItem *p = (PinItem *)d; p->hover = false; gtk_widget_queue_draw(p->da); return FALSE;
}

static gboolean on_press(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    PinItem *p = (PinItem *)d;
    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        popup_pin_menu(p, ev);
        return TRUE;
    }
    if (ev->button == 1) {
        if (ev->type == GDK_2BUTTON_PRESS) {
            p->dragging = false;
            if (p->is_trash) on_open_trash(NULL, NULL);
            else on_open_mypc(NULL, NULL);
            return TRUE;
        }
        if (ev->type == GDK_BUTTON_PRESS) {
            p->dragging = true;
            p->anim_active = false;
            p->moved = false;
            p->press_rx = ev->x_root;
            p->press_ry = ev->y_root;
            p->start_x  = p->cur_x;
            p->start_y  = p->cur_y;
            p->prev_col = p->col;
            p->prev_row = p->row;
            gtk_widget_queue_draw(p->da);
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean on_motion(GtkWidget *w, GdkEventMotion *ev, gpointer d) {
    (void)w;
    PinItem *p = (PinItem *)d;
    if (!p->dragging) return FALSE;
    double dx = ev->x_root - p->press_rx;
    double dy = ev->y_root - p->press_ry;
    if (!p->moved && (fabs(dx) > 5.0 || fabs(dy) > 5.0)) p->moved = true;
    if (p->moved) {
        GdkRectangle g;
        get_primary_geo(&g);
        double nx = p->start_x + dx;
        double ny = p->start_y + dy;
        if (nx < g.x + 6) nx = g.x + 6;
        if (ny < g.y + 6) ny = g.y + 6;
        if (nx > g.x + g.width - PIN_W - 6) nx = g.x + g.width - PIN_W - 6;
        if (ny > g.y + g.height - PIN_H - 52) ny = g.y + g.height - PIN_H - 52;
        p->cur_x = nx;
        p->cur_y = ny;
        gtk_window_move(GTK_WINDOW(p->win), (int)round(nx), (int)round(ny));
    }
    return TRUE;
}

static gboolean on_release(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)w;
    PinItem *p = (PinItem *)d;
    if (ev->button == 1 && p->dragging) {
        p->dragging = false;
        gtk_widget_queue_draw(p->da);
        if (p->moved) {
            scan_xfdesktop_occupied_cells();
            int tcol = p->prev_col, trow = p->prev_row;
            xy_to_cell(p->cur_x, p->cur_y, &tcol, &trow);

            if ((tcol == p->prev_col && trow == p->prev_row) || is_cell_occupied(tcol, trow, p)) {
                /* Occupied by a folder/app or the other pin -> bounce smoothly back! */
                animate_pin_to_cell(p, p->prev_col, p->prev_row);
            } else {
                /* Empty grid cell -> snap cleanly into grid and save */
                animate_pin_to_cell(p, tcol, trow);
                save_positions();
            }
        }
        return TRUE;
    }
    return FALSE;
}

/* Trash accepts dropped files/folders; My PC explicitly rejects all drops so icons bounce back! */
static gboolean on_pin_drag_motion(GtkWidget *w, GdkDragContext *ctx, gint x, gint y, guint t, gpointer d) {
    (void)w; (void)x; (void)y;
    PinItem *p = (PinItem *)d;
    if (p->is_trash) {
        if (!p->drop_hover) { p->drop_hover = true; gtk_widget_queue_draw(p->da); }
        gdk_drag_status(ctx, GDK_ACTION_MOVE, t);
        return TRUE;
    }
    gdk_drag_status(ctx, 0, t);
    return TRUE;
}

static void on_pin_drag_leave(GtkWidget *w, GdkDragContext *ctx, guint t, gpointer d) {
    (void)w; (void)ctx; (void)t;
    PinItem *p = (PinItem *)d;
    if (p->drop_hover) {
        p->drop_hover = false;
        gtk_widget_queue_draw(p->da);
    }
}

static gboolean on_pin_drag_drop(GtkWidget *w, GdkDragContext *ctx, gint x, gint y, guint t, gpointer d) {
    (void)x; (void)y;
    PinItem *p = (PinItem *)d;
    if (!p->is_trash) {
        gtk_drag_finish(ctx, FALSE, FALSE, t);
        return TRUE;
    }
    GdkAtom target = gtk_drag_dest_find_target(w, ctx, NULL);
    if (target != GDK_NONE) {
        gtk_drag_get_data(w, ctx, target, t);
        return TRUE;
    }
    gtk_drag_finish(ctx, FALSE, FALSE, t);
    return TRUE;
}

static void on_pin_drag_data(GtkWidget *w, GdkDragContext *ctx, gint x, gint y,
                             GtkSelectionData *sdata, guint info, guint t, gpointer d) {
    (void)w; (void)x; (void)y; (void)info;
    PinItem *p = (PinItem *)d;
    p->drop_hover = false;
    gtk_widget_queue_draw(p->da);

    if (!p->is_trash) {
        gtk_drag_finish(ctx, FALSE, FALSE, t);
        return;
    }

    gchar **uris = gtk_selection_data_get_uris(sdata);
    bool ok = false;
    if (uris && uris[0]) {
        GPtrArray *av = g_ptr_array_new();
        g_ptr_array_add(av, "gio");
        g_ptr_array_add(av, "trash");
        for (int i = 0; uris[i]; i++) {
            if (strstr(uris[i], "My%20PC.desktop") || strstr(uris[i], "Trash.desktop")) continue;
            g_ptr_array_add(av, uris[i]);
        }
        if (av->len > 2) {
            g_ptr_array_add(av, NULL);
            ok = g_spawn_async(NULL, (gchar **)av->pdata, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
        }
        g_ptr_array_free(av, TRUE);
        g_strfreev(uris);
    }
    gtk_drag_finish(ctx, ok, FALSE, t);
}

static void setup_pin_window(PinItem *p, bool is_trash) {
    p->is_trash = is_trash;
    if (is_trash) {
        p->pb_main = load_svg_icon("hikmah-trash-empty", 48);
        p->pb_full = load_svg_icon("hikmah-trash-full",  48);
    } else {
        p->pb_main = load_svg_icon("hikmah-mycomputer",  48);
    }

    p->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_style_context_add_class(gtk_widget_get_style_context(p->win), "hp-win");
    gtk_widget_set_app_paintable(p->win, TRUE);
    GdkScreen *scr = gtk_widget_get_screen(p->win);
    GdkVisual *vis = scr ? gdk_screen_get_rgba_visual(scr) : NULL;
    if (vis) gtk_widget_set_visual(p->win, vis);

    gtk_window_set_type_hint(GTK_WINDOW(p->win), GDK_WINDOW_TYPE_HINT_DOCK);
    gtk_window_set_position(GTK_WINDOW(p->win), GTK_WIN_POS_NONE);
    gtk_window_set_decorated(GTK_WINDOW(p->win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(p->win), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(p->win), TRUE);
    gtk_window_set_skip_pager_hint(GTK_WINDOW(p->win), TRUE);
    gtk_window_set_accept_focus(GTK_WINDOW(p->win), FALSE);
    gtk_window_set_keep_below(GTK_WINDOW(p->win), TRUE);
    gtk_window_stick(GTK_WINDOW(p->win));
    gtk_window_set_default_size(GTK_WINDOW(p->win), PIN_W, PIN_H);
    gtk_widget_set_size_request(p->win, PIN_W, PIN_H);

    p->da = gtk_drawing_area_new();
    gtk_widget_set_size_request(p->da, PIN_W, PIN_H);
    gtk_widget_add_events(p->da,
        GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
        GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(p->da, "draw",                 G_CALLBACK(on_pin_draw), p);
    g_signal_connect(p->da, "enter-notify-event",   G_CALLBACK(on_enter),    p);
    g_signal_connect(p->da, "leave-notify-event",   G_CALLBACK(on_leave),    p);
    g_signal_connect(p->da, "button-press-event",   G_CALLBACK(on_press),    p);
    g_signal_connect(p->da, "motion-notify-event",  G_CALLBACK(on_motion),   p);
    g_signal_connect(p->da, "button-release-event", G_CALLBACK(on_release),  p);

    static const GtkTargetEntry targets[] = { { "text/uri-list", 0, 0 } };
    gtk_drag_dest_set(p->da, is_trash ? GTK_DEST_DEFAULT_HIGHLIGHT : 0,
                      targets, 1, is_trash ? (GDK_ACTION_MOVE | GDK_ACTION_COPY) : 0);
    g_signal_connect(p->da, "drag-motion",        G_CALLBACK(on_pin_drag_motion), p);
    g_signal_connect(p->da, "drag-leave",         G_CALLBACK(on_pin_drag_leave),  p);
    g_signal_connect(p->da, "drag-drop",          G_CALLBACK(on_pin_drag_drop),   p);
    g_signal_connect(p->da, "drag-data-received", G_CALLBACK(on_pin_drag_data),   p);

    gtk_container_add(GTK_CONTAINER(p->win), p->da);
    gtk_window_move(GTK_WINDOW(p->win), (int)round(p->cur_x), (int)round(p->cur_y));
    gtk_widget_show_all(p->win);
    gtk_window_move(GTK_WINDOW(p->win), (int)round(p->cur_x), (int)round(p->cur_y));
}

/* ==================== 60FPS SNAP / BOUNCE ANIMATION + INOTIFY SYNC ==================== */
static void step_pin_anim(PinItem *p) {
    if (!p->anim_active || p->dragging) return;
    double dx = p->target_x - p->cur_x;
    double dy = p->target_y - p->cur_y;
    if (fabs(dx) < 0.8 && fabs(dy) < 0.8) {
        p->cur_x = p->target_x;
        p->cur_y = p->target_y;
        p->anim_active = false;
    } else {
        p->cur_x += dx * 0.28;
        p->cur_y += dy * 0.28;
    }
    gtk_window_move(GTK_WINDOW(p->win), (int)round(p->cur_x), (int)round(p->cur_y));
}

static gboolean on_anim_tick(gpointer d) {
    (void)d;
    step_pin_anim(&g_app.mypc);
    step_pin_anim(&g_app.trash);
    return G_SOURCE_CONTINUE;
}

static gboolean on_fs_poll(gpointer d) {
    (void)d;
    bool rc_changed = false;
    if (g_app.inotify_fd >= 0) {
        char buf[4096];
        ssize_t n;
        while ((n = read(g_app.inotify_fd, buf, sizeof(buf))) > 0) {
            ssize_t off = 0;
            while (off < n) {
                struct inotify_event *ev = (struct inotify_event *)(buf + off);
                if (ev->wd == g_app.wd_desk_rc || ev->wd == g_app.wd_desk_dir) rc_changed = true;
                off += (ssize_t)sizeof(struct inotify_event) + ev->len;
            }
        }
    }

    bool nf = check_trash_full(g_app.trash_files);
    if (nf != g_app.trash_full) {
        g_app.trash_full = nf;
        gtk_widget_queue_draw(g_app.trash.da);
    }

    /* If user moved a normal Desktop folder onto My PC or Trash's cell, yield smoothly to next free cell */
    if (rc_changed && !g_app.mypc.dragging && !g_app.trash.dragging) {
        scan_xfdesktop_occupied_cells();
        bool moved = false;
        if (is_cell_occupied(g_app.mypc.col, g_app.mypc.row, &g_app.mypc)) {
            int nc = g_app.mypc.col, nr = g_app.mypc.row;
            find_nearest_free_cell(nc, nr, &g_app.mypc, &nc, &nr);
            animate_pin_to_cell(&g_app.mypc, nc, nr);
            moved = true;
        }
        if (is_cell_occupied(g_app.trash.col, g_app.trash.row, &g_app.trash)) {
            int nc = g_app.trash.col, nr = g_app.trash.row;
            find_nearest_free_cell(nc, nr, &g_app.trash, &nc, &nr);
            animate_pin_to_cell(&g_app.trash, nc, nr);
            moved = true;
        }
        if (moved) save_positions();
    }
    return G_SOURCE_CONTINUE;
}

static void ensure_dir(const char *p) {
    struct stat st;
    if (stat(p, &st) != 0) mkdir(p, 0700);
}

int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    memset(&g_app, 0, sizeof(g_app));
    g_app.inotify_fd  = -1;
    g_app.wd_trash    = -1;
    g_app.wd_desk_rc  = -1;
    g_app.wd_desk_dir = -1;

    const char *hd = g_get_home_dir();
    snprintf(g_app.home_dir, sizeof(g_app.home_dir), "%s", (hd && hd[0]) ? hd : "/home/raza");
    snprintf(g_app.conf_path, sizeof(g_app.conf_path), "%s/.config/hikmah/desktop-pins.conf", g_app.home_dir);
    snprintf(g_app.xf_desk_dir, sizeof(g_app.xf_desk_dir), "%s/.config/xfce4/desktop", g_app.home_dir);

    char d1[560], d2[580], d3[600], desk_dir[600];
    snprintf(d1, sizeof(d1), "%s/.local", g_app.home_dir);             ensure_dir(d1);
    snprintf(d2, sizeof(d2), "%s/.local/share", g_app.home_dir);       ensure_dir(d2);
    snprintf(d3, sizeof(d3), "%s/.local/share/Trash", g_app.home_dir); ensure_dir(d3);
    snprintf(g_app.trash_files, sizeof(g_app.trash_files), "%s/files", d3); ensure_dir(g_app.trash_files);
    snprintf(desk_dir, sizeof(desk_dir), "%s/Desktop", g_app.home_dir);

    g_app.trash_full = check_trash_full(g_app.trash_files);
    g_app.inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (g_app.inotify_fd >= 0) {
        g_app.wd_trash    = inotify_add_watch(g_app.inotify_fd, g_app.trash_files,
            IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM);
        g_app.wd_desk_rc  = inotify_add_watch(g_app.inotify_fd, g_app.xf_desk_dir,
            IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE);
        g_app.wd_desk_dir = inotify_add_watch(g_app.inotify_fd, desk_dir,
            IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM);
    }

    apply_css();
    load_positions();
    setup_pin_window(&g_app.mypc,  false);
    setup_pin_window(&g_app.trash, true);

    g_timeout_add(16,  on_anim_tick, NULL);
    g_timeout_add(450, on_fs_poll,   NULL);
    gtk_main();
    return 0;
}
