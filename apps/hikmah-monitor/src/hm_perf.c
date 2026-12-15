#include "hikmah-monitor.h"

static inline double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

/* Resource signature colors (Windows 11 Task Manager palette) */
static void perf_color_rgb(PerfKind k, double *r, double *g, double *b) {
    switch (k) {
        case PERF_CPU:  *r = 0.22; *g = 0.68; *b = 0.98; break; /* Cyan-Blue */
        case PERF_MEM:  *r = 0.64; *g = 0.40; *b = 0.98; break; /* Violet    */
        case PERF_DISK: *r = 0.16; *g = 0.78; *b = 0.48; break; /* Emerald   */
        case PERF_NET:  *r = 0.96; *g = 0.60; *b = 0.18; break; /* Amber     */
        case PERF_GPU:  *r = 0.94; *g = 0.34; *b = 0.56; break; /* Rose      */
        default:        *r = 0.22; *g = 0.68; *b = 0.98; break;
    }
}

static double perf_net_scale_max(const PerfState *pf) {
    double mx = 128.0; /* min 128 KB/s scale */
    for (int i = 0; i < HM_HIST_LEN; i++) {
        if (pf->hist_net_rx[i] > mx) mx = pf->hist_net_rx[i];
        if (pf->hist_net_tx[i] > mx) mx = pf->hist_net_tx[i];
    }
    double ceil_v = 128.0;
    while (ceil_v < mx * 1.15 && ceil_v < 10485760.0) ceil_v *= 2.0;
    return ceil_v;
}

/* ==================== CAIRO GRAPH PRIMITIVES ==================== */
static void draw_single_graph(cairo_t *cr, double x, double y, double w, double h,
                              const double *vals, const double *vals2, double max_val,
                              double r, double g, double b, bool dark, bool show_grid,
                              const char *corner_lbl) {
    if (w < 8.0 || h < 8.0) return;
    if (max_val <= 0.01) max_val = 100.0;

    /* Background fill */
    if (dark) cairo_set_source_rgba(cr, 0.085, 0.095, 0.118, 1.0);
    else      cairo_set_source_rgba(cr, 0.975, 0.980, 0.992, 1.0);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);

    /* Subtle Windows-style grid lines */
    if (show_grid) {
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgba(cr, r, g, b, dark ? 0.14 : 0.18);
        int rows = 4, cols = 6;
        for (int i = 1; i < rows; i++) {
            double gy = floor(y + h * (double)i / (double)rows) + 0.5;
            cairo_move_to(cr, x, gy);
            cairo_line_to(cr, x + w, gy);
        }
        for (int i = 1; i < cols; i++) {
            double gx = floor(x + w * (double)i / (double)cols) + 0.5;
            cairo_move_to(cr, gx, y);
            cairo_line_to(cr, gx, y + h);
        }
        cairo_stroke(cr);
    }

    /* Primary area fill + stroke */
    if (vals) {
        cairo_save(cr);
        cairo_rectangle(cr, x + 1, y + 1, w - 2, h - 2);
        cairo_clip(cr);

        cairo_new_path(cr);
        for (int i = 0; i < HM_HIST_LEN; i++) {
            double px = x + w * ((double)i / (double)(HM_HIST_LEN - 1));
            double v = clamp01(vals[i] / max_val);
            double py = y + h - v * (h - 3.0) - 1.5;
            if (i == 0) cairo_move_to(cr, px, py);
            else        cairo_line_to(cr, px, py);
        }

        cairo_path_t *line_path = cairo_copy_path(cr);
        cairo_line_to(cr, x + w, y + h);
        cairo_line_to(cr, x, y + h);
        cairo_close_path(cr);
        cairo_pattern_t *grad = cairo_pattern_create_linear(0, y, 0, y + h);
        cairo_pattern_add_color_stop_rgba(grad, 0.0, r, g, b, dark ? 0.34 : 0.28);
        cairo_pattern_add_color_stop_rgba(grad, 1.0, r, g, b, 0.04);
        cairo_set_source(cr, grad);
        cairo_fill(cr);
        cairo_pattern_destroy(grad);

        cairo_new_path(cr);
        cairo_append_path(cr, line_path);
        cairo_path_destroy(line_path);
        cairo_set_source_rgba(cr, r, g, b, 0.96);
        cairo_set_line_width(cr, show_grid ? 1.8 : 1.4);
        cairo_stroke(cr);

        /* Secondary dashed line (Network Send) */
        if (vals2) {
            double dashes[2] = { 5.0, 3.5 };
            cairo_set_dash(cr, dashes, 2, 0.0);
            cairo_new_path(cr);
            for (int i = 0; i < HM_HIST_LEN; i++) {
                double px = x + w * ((double)i / (double)(HM_HIST_LEN - 1));
                double v = clamp01(vals2[i] / max_val);
                double py = y + h - v * (h - 3.0) - 1.5;
                if (i == 0) cairo_move_to(cr, px, py);
                else        cairo_line_to(cr, px, py);
            }
            cairo_set_source_rgba(cr, 0.36, 0.86, 0.98, 0.92);
            cairo_set_line_width(cr, 1.6);
            cairo_stroke(cr);
            cairo_set_dash(cr, NULL, 0, 0.0);
        }
        cairo_restore(cr);
    }

    /* Outer border */
    cairo_set_source_rgba(cr, r, g, b, dark ? 0.55 : 0.65);
    cairo_set_line_width(cr, 1.0);
    cairo_rectangle(cr, x + 0.5, y + 0.5, w - 1.0, h - 1.0);
    cairo_stroke(cr);

    if (corner_lbl && corner_lbl[0]) {
        cairo_save(cr);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 10.5);
        if (dark) cairo_set_source_rgba(cr, 0.85, 0.89, 0.95, 0.88);
        else      cairo_set_source_rgba(cr, 0.15, 0.18, 0.24, 0.88);
        cairo_move_to(cr, x + 7.0, y + 15.0);
        cairo_show_text(cr, corner_lbl);
        cairo_restore(cr);
    }
}

/* ==================== SPARKLINE DRAW CALLBACK ==================== */
static gboolean on_spark_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    MonApp *app = (MonApp *)data;
    PerfKind k = (PerfKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "perf-kind"));
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    double r, g, b;
    perf_color_rgb(k, &r, &g, &b);

    const double *v1 = NULL, *v2 = NULL;
    double mx = 100.0;
    if (k == PERF_CPU)       v1 = app->perf.hist_cpu;
    else if (k == PERF_MEM)  v1 = app->perf.hist_mem;
    else if (k == PERF_DISK) v1 = app->perf.hist_disk;
    else if (k == PERF_NET) {
        v1 = app->perf.hist_net_rx;
        v2 = app->perf.hist_net_tx;
        mx = perf_net_scale_max(&app->perf);
    } else if (k == PERF_GPU) {
        v1 = app->perf.hist_gpu;
    }

    draw_single_graph(cr, 0, 0, aw, ah, v1, v2, mx, r, g, b, app->sys_dark, false, NULL);
    return FALSE;
}

/* ==================== MAIN BIG GRAPH DRAW CALLBACK ==================== */
static gboolean on_big_graph_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    MonApp *app = (MonApp *)data;
    PerfState *pf = &app->perf;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    double r, g, b;
    perf_color_rgb(app->perf_sel, &r, &g, &b);

    if (app->perf_sel == PERF_CPU && app->cpu_logical_view && pf->logical_cores > 1) {
        int n = pf->logical_cores;
        int cols = (n <= 2) ? 2 : (n <= 4 ? 2 : (n <= 6 ? 3 : (n <= 12 ? 4 : 6)));
        int rows = (n + cols - 1) / cols;
        double gap = 6.0;
        double cw = (aw - gap * (cols - 1)) / (double)cols;
        double ch = (ah - gap * (rows - 1)) / (double)rows;
        for (int i = 0; i < n; i++) {
            int col = i % cols, row = i / cols;
            char cl[32];
            snprintf(cl, sizeof(cl), "CPU %d  %.0f%%", i, pf->core_pct[i]);
            draw_single_graph(cr, col * (cw + gap), row * (ch + gap), cw, ch,
                              pf->hist_core[i], NULL, 100.0, r, g, b, app->sys_dark, true, cl);
        }
        return FALSE;
    }

    const double *v1 = NULL, *v2 = NULL;
    double mx = 100.0;
    char top_lbl[96] = "100%";

    if (app->perf_sel == PERF_CPU) {
        v1 = pf->hist_cpu;
        snprintf(top_lbl, sizeof(top_lbl), "%% Utilization — 100%% (60 seconds)");
    } else if (app->perf_sel == PERF_MEM) {
        v1 = pf->hist_mem;
        snprintf(top_lbl, sizeof(top_lbl), "Memory Usage — %.1f GB Total", pf->mem_total_gb);
    } else if (app->perf_sel == PERF_DISK) {
        v1 = pf->hist_disk;
        snprintf(top_lbl, sizeof(top_lbl), "Active Time — 100%% (%s)", pf->disk_dev);
    } else if (app->perf_sel == PERF_NET) {
        v1 = pf->hist_net_rx;
        v2 = pf->hist_net_tx;
        mx = perf_net_scale_max(pf);
        char sbuf[32];
        hm_fmt_speed_kbps(mx, sbuf, sizeof(sbuf));
        snprintf(top_lbl, sizeof(top_lbl), "Throughput (Solid: Recv, Dashed: Send) — Scale %s", sbuf);
    } else if (app->perf_sel == PERF_GPU) {
        v1 = pf->hist_gpu;
        snprintf(top_lbl, sizeof(top_lbl), "GPU Utilization — 100%%");
    }

    draw_single_graph(cr, 0, 0, aw, ah, v1, v2, mx, r, g, b, app->sys_dark, true, top_lbl);
    return FALSE;
}

/* ==================== MEMORY COMPOSITION BAR (WINDOWS 11 STYLE) ==================== */
static gboolean on_mem_bar_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    MonApp *app = (MonApp *)data;
    PerfState *pf = &app->perf;
    int aw = gtk_widget_get_allocated_width(w);
    int ah = gtk_widget_get_allocated_height(w);
    if (aw < 10 || ah < 6 || pf->mem_total_gb <= 0.01) return FALSE;

    if (app->sys_dark) cairo_set_source_rgba(cr, 0.14, 0.16, 0.20, 1.0);
    else               cairo_set_source_rgba(cr, 0.88, 0.90, 0.94, 1.0);
    cairo_rectangle(cr, 0, 0, aw, ah);
    cairo_fill(cr);

    double u_frac = clamp01(pf->mem_used_gb / pf->mem_total_gb);
    double c_frac = clamp01(pf->mem_cached_gb / pf->mem_total_gb);
    if (u_frac + c_frac > 1.0) c_frac = 1.0 - u_frac;

    double uw = aw * u_frac;
    double cw = aw * c_frac;

    cairo_set_source_rgba(cr, 0.64, 0.40, 0.98, 0.92);
    cairo_rectangle(cr, 0, 0, uw, ah);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 0.45, 0.56, 0.96, 0.55);
    cairo_rectangle(cr, uw, 0, cw, ah);
    cairo_fill(cr);

    cairo_set_source_rgba(cr, 0.64, 0.40, 0.98, 0.65);
    cairo_set_line_width(cr, 1.0);
    cairo_rectangle(cr, 0.5, 0.5, aw - 1.0, ah - 1.0);
    cairo_stroke(cr);

    char leg[128];
    snprintf(leg, sizeof(leg), "In use: %.2f GB   |   Cached: %.2f GB   |   Available: %.2f GB",
             pf->mem_used_gb, pf->mem_cached_gb, pf->mem_avail_gb);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 11.0);
    if (app->sys_dark) cairo_set_source_rgb(cr, 0.96, 0.97, 1.0);
    else               cairo_set_source_rgb(cr, 0.12, 0.14, 0.18);
    cairo_move_to(cr, 10.0, ah * 0.5 + 4.0);
    cairo_show_text(cr, leg);
    return FALSE;
}

/* ==================== STATS GRID POPULATOR ==================== */
void hm_perf_update_layout(MonApp *app, int content_w) {
    if (!app->perf_root) return;
    int want_cols = (content_w < 740) ? 2 : 4;
    if (app->perf_left_sc) {
        gtk_widget_set_size_request(app->perf_left_sc, (content_w < 740) ? 168 : 192, -1);
    }
    if (want_cols != app->perf_stats_cols) {
        app->perf_stats_cols = want_cols;
        if (app->active_nav == NAV_PERF) hm_perf_refresh_ui(app);
    }
}

static void add_stat_cell_idx(MonApp *app, int idx, const char *key, const char *val) {
    int cols = (app->perf_stats_cols == 2) ? 2 : 4;
    int col = idx % cols;
    int row = idx / cols;
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(vb, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vb), "hm-stat-box");

    GtkWidget *lk = gtk_label_new(key);
    gtk_label_set_xalign(GTK_LABEL(lk), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lk), "hm-sub");

    GtkWidget *lv = gtk_label_new(val);
    gtk_label_set_xalign(GTK_LABEL(lv), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(lv), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(lv), "hm-stat-val");

    gtk_box_pack_start(GTK_BOX(vb), lk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), lv, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(app->perf_stats_grid), vb, col, row, 1, 1);
}

static void add_stat_cell(GtkWidget *grid, int col, int row, const char *key, const char *val) {
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(vb, TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(vb), "hm-stat-box");

    GtkWidget *lk = gtk_label_new(key);
    gtk_label_set_xalign(GTK_LABEL(lk), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(lk), "hm-sub");

    GtkWidget *lv = gtk_label_new(val);
    gtk_label_set_xalign(GTK_LABEL(lv), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(lv), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(lv), "hm-stat-val");

    gtk_box_pack_start(GTK_BOX(vb), lk, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vb), lv, FALSE, FALSE, 0);
    gtk_grid_attach(GTK_GRID(grid), vb, col, row, 1, 1);
}

static void on_perf_card_clicked(GtkButton *b, gpointer data) {
    MonApp *app = (MonApp *)data;
    app->perf_sel = (PerfKind)GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "perf-kind"));
    hm_perf_refresh_ui(app);
}

static void on_toggle_logical_cores(GtkButton *b, gpointer data) {
    (void)b;
    MonApp *app = (MonApp *)data;
    app->cpu_logical_view = !app->cpu_logical_view;
    gtk_button_set_label(GTK_BUTTON(app->perf_btn_cores),
        app->cpu_logical_view ? "Overall Graph" : "Per-Core Graph");
    if (app->perf_big_canvas) gtk_widget_queue_draw(app->perf_big_canvas);
}

/* ==================== REFRESH PERFORMANCE UI ==================== */
void hm_perf_refresh_ui(MonApp *app) {
    PerfState *pf = &app->perf;
    char buf[160];

    snprintf(buf, sizeof(buf), "%.0f%%  %.2f GHz", pf->cpu_pct, pf->cpu_ghz);
    gtk_label_set_text(GTK_LABEL(app->perf_card_sub[PERF_CPU]), buf);

    snprintf(buf, sizeof(buf), "%.1f / %.1f GB (%.0f%%)", pf->mem_used_gb, pf->mem_total_gb, pf->mem_pct);
    gtk_label_set_text(GTK_LABEL(app->perf_card_sub[PERF_MEM]), buf);

    snprintf(buf, sizeof(buf), "%s — %.0f%%", pf->disk_type, pf->disk_active_pct);
    gtk_label_set_text(GTK_LABEL(app->perf_card_sub[PERF_DISK]), buf);

    char rxs[32], txs[32];
    hm_fmt_speed_kbps(pf->net_rx_kbps, rxs, sizeof(rxs));
    hm_fmt_speed_kbps(pf->net_tx_kbps, txs, sizeof(txs));
    snprintf(buf, sizeof(buf), "↓ %s  ↑ %s", rxs, txs);
    gtk_label_set_text(GTK_LABEL(app->perf_card_sub[PERF_NET]), buf);

    if (pf->has_gpu) {
        if (pf->gpu_mhz > 1.0) snprintf(buf, sizeof(buf), "%.0f%%  %.0f MHz", pf->gpu_pct, pf->gpu_mhz);
        else                   snprintf(buf, sizeof(buf), "%.0f%%", pf->gpu_pct);
        gtk_label_set_text(GTK_LABEL(app->perf_card_sub[PERF_GPU]), buf);
        gtk_widget_show(app->perf_cards[PERF_GPU]);
    } else {
        gtk_widget_hide(app->perf_cards[PERF_GPU]);
        if (app->perf_sel == PERF_GPU) app->perf_sel = PERF_CPU;
    }

    for (int i = 0; i < 5; i++) {
        if (!app->perf_cards[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(app->perf_cards[i]);
        if (i == (int)app->perf_sel) gtk_style_context_add_class(sc, "hm-perf-active");
        else                         gtk_style_context_remove_class(sc, "hm-perf-active");
        if (app->perf_sparks[i]) gtk_widget_queue_draw(app->perf_sparks[i]);
    }

    if (app->perf_sel == PERF_CPU) {
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_title), "CPU");
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_hw), pf->cpu_model);
        gtk_widget_show(app->perf_btn_cores);
        gtk_widget_hide(app->perf_mem_bar);
    } else if (app->perf_sel == PERF_MEM) {
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_title), "Memory");
        snprintf(buf, sizeof(buf), "%.1f GB Installed RAM", pf->mem_total_gb);
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_hw), buf);
        gtk_widget_hide(app->perf_btn_cores);
        gtk_widget_show(app->perf_mem_bar);
        gtk_widget_queue_draw(app->perf_mem_bar);
    } else if (app->perf_sel == PERF_DISK) {
        snprintf(buf, sizeof(buf), "Disk (%s)", pf->disk_dev);
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_title), buf);
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_hw), pf->disk_model);
        gtk_widget_hide(app->perf_btn_cores);
        gtk_widget_hide(app->perf_mem_bar);
    } else if (app->perf_sel == PERF_NET) {
        snprintf(buf, sizeof(buf), "%s (%s)", pf->net_type, pf->net_iface);
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_title), buf);
        snprintf(buf, sizeof(buf), "IPv4: %s", pf->net_ipv4);
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_hw), buf);
        gtk_widget_hide(app->perf_btn_cores);
        gtk_widget_hide(app->perf_mem_bar);
    } else if (app->perf_sel == PERF_GPU) {
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_title), "GPU 0");
        gtk_label_set_text(GTK_LABEL(app->perf_lbl_hw), pf->gpu_name);
        gtk_widget_hide(app->perf_btn_cores);
        gtk_widget_hide(app->perf_mem_bar);
    }

    if (app->perf_big_canvas) gtk_widget_queue_draw(app->perf_big_canvas);

    GList *ch = gtk_container_get_children(GTK_CONTAINER(app->perf_stats_grid));
    for (GList *l = ch; l != NULL; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    (void)add_stat_cell;
    char v1[64], v2[64], v3[64], v4[64], v5[64], v6[64], v7[64], v8[64];
    if (app->perf_sel == PERF_CPU) {
        snprintf(v1, sizeof(v1), "%.1f%%", pf->cpu_pct);
        snprintf(v2, sizeof(v2), "%.2f GHz", pf->cpu_ghz);
        snprintf(v3, sizeof(v3), "%d", pf->total_procs);
        snprintf(v4, sizeof(v4), "%d", pf->total_threads);
        hm_fmt_uptime(pf->uptime_sec, v5, sizeof(v5));
        snprintf(v6, sizeof(v6), "%dC / %dT", pf->phys_cores, pf->logical_cores);
        snprintf(v7, sizeof(v7), "%s", pf->cpu_cache);
        if (pf->cpu_temp_c > 1.0) snprintf(v8, sizeof(v8), "%.0f °C · VT %s", pf->cpu_temp_c, strcmp(pf->cpu_virt, "Enabled") == 0 ? "On" : "Off");
        else                      snprintf(v8, sizeof(v8), "VT %s", pf->cpu_virt);

        add_stat_cell_idx(app, 0, "Utilization",  v1);
        add_stat_cell_idx(app, 1, "Speed",        v2);
        add_stat_cell_idx(app, 2, "Processes",    v3);
        add_stat_cell_idx(app, 3, "Threads",      v4);
        add_stat_cell_idx(app, 4, "Up Time",      v5);
        add_stat_cell_idx(app, 5, "Cores",        v6);
        add_stat_cell_idx(app, 6, "Cache",        v7);
        add_stat_cell_idx(app, 7, "Thermal / VT", v8);
    } else if (app->perf_sel == PERF_MEM) {
        snprintf(v1, sizeof(v1), "%.2f GB", pf->mem_used_gb);
        snprintf(v2, sizeof(v2), "%.2f GB", pf->mem_avail_gb);
        snprintf(v3, sizeof(v3), "%.2f GB", pf->mem_cached_gb);
        snprintf(v4, sizeof(v4), "%.2f GB", pf->mem_buffers_gb);
        snprintf(v5, sizeof(v5), "%.1f / %.1f GB", pf->swap_used_gb, pf->swap_total_gb);
        snprintf(v6, sizeof(v6), "%.1f GB", pf->mem_total_gb);
        snprintf(v7, sizeof(v7), "%.1f%%", pf->mem_pct);
        snprintf(v8, sizeof(v8), "%.2f GB", pf->mem_used_gb + pf->swap_used_gb);

        add_stat_cell_idx(app, 0, "In Use",         v1);
        add_stat_cell_idx(app, 1, "Available",      v2);
        add_stat_cell_idx(app, 2, "Cached",         v3);
        add_stat_cell_idx(app, 3, "Buffers",        v4);
        add_stat_cell_idx(app, 4, "Swap Used",      v5);
        add_stat_cell_idx(app, 5, "Total RAM",      v6);
        add_stat_cell_idx(app, 6, "Memory Load",    v7);
        add_stat_cell_idx(app, 7, "Committed",      v8);
    } else if (app->perf_sel == PERF_DISK) {
        snprintf(v1, sizeof(v1), "%.0f%%", pf->disk_active_pct);
        snprintf(v2, sizeof(v2), "%.2f MB/s", pf->disk_read_mbs);
        snprintf(v3, sizeof(v3), "%.2f MB/s", pf->disk_write_mbs);
        snprintf(v4, sizeof(v4), "%s", pf->disk_type);
        snprintf(v5, sizeof(v5), "%.1f GB", pf->disk_cap_gb);
        snprintf(v6, sizeof(v6), "%.1f GB", pf->disk_used_gb);
        snprintf(v7, sizeof(v7), "%.1f GB", pf->disk_free_gb);
        snprintf(v8, sizeof(v8), "/dev/%s", pf->disk_dev);

        add_stat_cell_idx(app, 0, "Active Time", v1);
        add_stat_cell_idx(app, 1, "Read Speed",  v2);
        add_stat_cell_idx(app, 2, "Write Speed", v3);
        add_stat_cell_idx(app, 3, "Drive Type",  v4);
        add_stat_cell_idx(app, 4, "Capacity",    v5);
        add_stat_cell_idx(app, 5, "Root Used",   v6);
        add_stat_cell_idx(app, 6, "Root Free",   v7);
        add_stat_cell_idx(app, 7, "Device",      v8);
    } else if (app->perf_sel == PERF_NET) {
        hm_fmt_speed_kbps(pf->net_rx_kbps, v1, sizeof(v1));
        hm_fmt_speed_kbps(pf->net_tx_kbps, v2, sizeof(v2));
        snprintf(v3, sizeof(v3), "%.1f MB", pf->net_tot_rx_mb);
        snprintf(v4, sizeof(v4), "%.1f MB", pf->net_tot_tx_mb);

        add_stat_cell_idx(app, 0, "Receive",    v1);
        add_stat_cell_idx(app, 1, "Send",       v2);
        add_stat_cell_idx(app, 2, "Total Recv", v3);
        add_stat_cell_idx(app, 3, "Total Sent", v4);
        add_stat_cell_idx(app, 4, "Adapter",    pf->net_iface);
        add_stat_cell_idx(app, 5, "IPv4",       pf->net_ipv4);
        add_stat_cell_idx(app, 6, "MAC",        pf->net_mac);
        add_stat_cell_idx(app, 7, "Link Speed", pf->net_link);
    } else if (app->perf_sel == PERF_GPU) {
        snprintf(v1, sizeof(v1), "%.0f%%", pf->gpu_pct);
        if (pf->gpu_mhz > 1.0 && pf->gpu_max_mhz > 1.0)
            snprintf(v2, sizeof(v2), "%.0f / %.0f MHz", pf->gpu_mhz, pf->gpu_max_mhz);
        else if (pf->gpu_vram_tot_mb > 1.0)
            snprintf(v2, sizeof(v2), "%.0f / %.0f MB", pf->gpu_vram_used_mb, pf->gpu_vram_tot_mb);
        else
            snprintf(v2, sizeof(v2), "Shared System RAM");
        add_stat_cell_idx(app, 0, "GPU Load", v1);
        add_stat_cell_idx(app, 1, pf->gpu_mhz > 1.0 ? "GPU Clock" : "Memory", v2);
        add_stat_cell_idx(app, 2, "Driver",   pf->gpu_driver);
        add_stat_cell_idx(app, 3, "Adapter",  pf->gpu_name);
    }
    gtk_widget_show_all(app->perf_stats_grid);
}

/* ==================== BUILD PERFORMANCE TAB UI ==================== */
GtkWidget *hm_perf_build_ui(MonApp *app) {
    app->perf_sel = PERF_CPU;
    app->cpu_logical_view = false;

    app->perf_root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(app->perf_root), 12);

    GtkWidget *left_sc = gtk_scrolled_window_new(NULL, NULL);
    app->perf_left_sc = left_sc;
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(left_sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(left_sc, 184, -1);
    gtk_widget_set_hexpand(left_sc, FALSE);

    GtkWidget *left_vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    const char *titles[5] = { "CPU", "Memory", "Disk 0", "Network", "GPU 0" };

    for (int i = 0; i < 5; i++) {
        GtkWidget *btn = gtk_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(btn), "hm-perf-card");
        g_object_set_data(G_OBJECT(btn), "perf-kind", GINT_TO_POINTER(i));
        g_signal_connect(btn, "clicked", G_CALLBACK(on_perf_card_clicked), app);

        GtkWidget *hb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *sp = gtk_drawing_area_new();
        gtk_widget_set_size_request(sp, 48, 36);
        g_object_set_data(G_OBJECT(sp), "perf-kind", GINT_TO_POINTER(i));
        g_signal_connect(sp, "draw", G_CALLBACK(on_spark_draw), app);

        GtkWidget *tvb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_widget_set_valign(tvb, GTK_ALIGN_CENTER);
        GtkWidget *lt = gtk_label_new(titles[i]);
        gtk_label_set_xalign(GTK_LABEL(lt), 0.0f);
        gtk_style_context_add_class(gtk_widget_get_style_context(lt), "hm-card-title");

        GtkWidget *ls = gtk_label_new("0%");
        gtk_label_set_xalign(GTK_LABEL(ls), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(ls), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(ls), "hm-sub");

        gtk_box_pack_start(GTK_BOX(tvb), lt, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(tvb), ls, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(hb), sp,  FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(hb), tvb, TRUE,  TRUE,  0);
        gtk_container_add(GTK_CONTAINER(btn), hb);

        app->perf_cards[i]    = btn;
        app->perf_sparks[i]   = sp;
        app->perf_card_sub[i] = ls;
        gtk_box_pack_start(GTK_BOX(left_vb), btn, FALSE, FALSE, 0);
    }
    gtk_container_add(GTK_CONTAINER(left_sc), left_vb);

    GtkWidget *right_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(right_sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(right_sc, TRUE);

    GtkWidget *rvb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);

    GtkWidget *rhdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *rtitle_col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    app->perf_lbl_title = gtk_label_new("CPU");
    gtk_label_set_xalign(GTK_LABEL(app->perf_lbl_title), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->perf_lbl_title), "hm-big-title");

    app->perf_lbl_hw = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->perf_lbl_hw), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(app->perf_lbl_hw), PANGO_ELLIPSIZE_END);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->perf_lbl_hw), "hm-sub");

    gtk_box_pack_start(GTK_BOX(rtitle_col), app->perf_lbl_title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rtitle_col), app->perf_lbl_hw,    FALSE, FALSE, 0);

    app->perf_btn_cores = gtk_button_new_with_label("Per-Core Graph");
    gtk_widget_set_can_focus(app->perf_btn_cores, FALSE);
    gtk_widget_set_valign(app->perf_btn_cores, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(app->perf_btn_cores), "hm-pill-btn");
    g_signal_connect(app->perf_btn_cores, "clicked", G_CALLBACK(on_toggle_logical_cores), app);

    gtk_box_pack_start(GTK_BOX(rhdr), rtitle_col, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(rhdr), app->perf_btn_cores, FALSE, FALSE, 0);

    app->perf_big_canvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(app->perf_big_canvas, -1, 240);
    gtk_widget_set_hexpand(app->perf_big_canvas, TRUE);
    gtk_widget_set_vexpand(app->perf_big_canvas, TRUE);
    g_signal_connect(app->perf_big_canvas, "draw", G_CALLBACK(on_big_graph_draw), app);

    app->perf_mem_bar = gtk_drawing_area_new();
    gtk_widget_set_size_request(app->perf_mem_bar, -1, 28);
    gtk_widget_set_no_show_all(app->perf_mem_bar, TRUE);
    g_signal_connect(app->perf_mem_bar, "draw", G_CALLBACK(on_mem_bar_draw), app);

    app->perf_stats_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(app->perf_stats_grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(app->perf_stats_grid), 10);
    gtk_grid_set_column_homogeneous(GTK_GRID(app->perf_stats_grid), TRUE);

    gtk_box_pack_start(GTK_BOX(rvb), rhdr,                 FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rvb), app->perf_big_canvas, TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(rvb), app->perf_mem_bar,    FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rvb), app->perf_stats_grid, FALSE, FALSE, 2);
    gtk_container_add(GTK_CONTAINER(right_sc), rvb);

    gtk_box_pack_start(GTK_BOX(app->perf_root), left_sc,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(app->perf_root), right_sc, TRUE,  TRUE,  0);
    return app->perf_root;
}
