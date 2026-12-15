#include "hikmah-gallery.h"

static const char *ED_FILTER_NAMES[9] = {
    "Original", "Classic Film", "Crystal", "Balance", "Pop Film",
    "Mono", "Warm", "Cool", "Vivid"
};

static const char *ED_ADJ_NAMES[11] = {
    "Light Balance", "Brightness", "Exposure", "Contrast",
    "Highlights", "Shadows", "Saturation", "Tint",
    "Temperature", "Sharpness", "Definition"
};

static const double ED_SWATCHES[8][3] = {
    { 1.00, 1.00, 1.00 }, { 0.08, 0.08, 0.10 }, { 0.94, 0.25, 0.25 }, { 0.98, 0.78, 0.12 },
    { 0.20, 0.80, 0.42 }, { 0.18, 0.56, 0.98 }, { 0.68, 0.34, 0.96 }, { 0.98, 0.52, 0.16 }
};

static inline double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
static inline uint8_t to_u8(double v) {
    int i = (int)(v * 255.0 + 0.5);
    return (uint8_t)(i < 0 ? 0 : (i > 255 ? 255 : i));
}

static void ed_sync_ui_widgets(PhotoEditor *ed);

static GdkPixbuf *ed_apply_transform(GdkPixbuf *src, int rot_deg, bool flip_h, bool flip_v) {
    if (!src) return NULL;
    GdkPixbuf *cur = g_object_ref(src);
    GdkPixbufRotation r = GDK_PIXBUF_ROTATE_NONE;
    int deg = ((rot_deg % 360) + 360) % 360;
    if (deg == 90)       r = GDK_PIXBUF_ROTATE_CLOCKWISE;
    else if (deg == 180) r = GDK_PIXBUF_ROTATE_UPSIDEDOWN;
    else if (deg == 270) r = GDK_PIXBUF_ROTATE_COUNTERCLOCKWISE;
    if (r != GDK_PIXBUF_ROTATE_NONE) { GdkPixbuf *nx = gdk_pixbuf_rotate_simple(cur, r); g_object_unref(cur); cur = nx; }
    if (flip_h) { GdkPixbuf *nx = gdk_pixbuf_flip(cur, TRUE);  g_object_unref(cur); cur = nx; }
    if (flip_v) { GdkPixbuf *nx = gdk_pixbuf_flip(cur, FALSE); g_object_unref(cur); cur = nx; }
    return cur;
}

static void apply_filter_rgb(int fid, double str, double *r, double *g, double *b) {
    if (fid <= 0 || str <= 0.001) return;
    double sr = *r, sg = *g, sb = *b, tr = sr, tg = sg, tb = sb;
    double lum = 0.299 * sr + 0.587 * sg + 0.114 * sb;
    switch (fid) {
        case 1: tr = clamp01(0.05 + sr * 0.96 + 0.04 * (1.0 - sr)); tg = clamp01(0.04 + sg * 0.93 + 0.01); tb = clamp01(0.07 + sb * 0.82); break;
        case 2: tr = clamp01((sr - 0.5) * 1.18 + 0.49); tg = clamp01((sg - 0.5) * 1.18 + 0.53); tb = clamp01((sb - 0.5) * 1.20 + 0.55); break;
        case 3: tr = clamp01(lum + (sr - lum) * 0.92 + 0.02); tg = clamp01(lum + (sg - lum) * 0.95 + 0.02); tb = clamp01(lum + (sb - lum) * 0.92 + 0.01); break;
        case 4: tr = clamp01((lum + (sr - lum) * 1.38 - 0.5) * 1.18 + 0.51); tg = clamp01((lum + (sg - lum) * 1.32 - 0.5) * 1.16 + 0.50); tb = clamp01((lum + (sb - lum) * 1.40 - 0.5) * 1.18 + 0.50); break;
        case 5: tr = tg = tb = clamp01((lum - 0.5) * 1.16 + 0.5); break;
        case 6: tr = clamp01(sr * 1.10 + 0.03); tg = clamp01(sg * 1.03); tb = clamp01(sb * 0.88); break;
        case 7: tr = clamp01(sr * 0.88); tg = clamp01(sg * 1.01); tb = clamp01(sb * 1.14 + 0.02); break;
        case 8: tr = clamp01(lum + (sr - lum) * 1.48); tg = clamp01(lum + (sg - lum) * 1.48); tb = clamp01(lum + (sb - lum) * 1.48); break;
        default: break;
    }
    *r = sr + (tr - sr) * str; *g = sg + (tg - sg) * str; *b = sb + (tb - sb) * str;
}

static GdkPixbuf *ed_process_pixels(const PhotoEditor *ed, GdkPixbuf *base) {
    if (!base) return NULL;
    GdkPixbuf *out = gdk_pixbuf_copy(base);
    int w = gdk_pixbuf_get_width(out), h = gdk_pixbuf_get_height(out);
    int nch = gdk_pixbuf_get_n_channels(out), rs = gdk_pixbuf_get_rowstride(out);
    guchar *px = gdk_pixbuf_get_pixels(out);

    double auto_lo = 0.0, auto_hi = 1.0, auto_gamma = 1.0;
    if (ed->auto_enhance) {
        int hist[256] = { 0 };
        int step = (w * h > 400000) ? 4 : 1;
        long total = 0;
        for (int y = 0; y < h; y += step) {
            guchar *row = px + y * rs;
            for (int x = 0; x < w; x += step) {
                guchar *p = row + x * nch;
                int l = (int)(0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]);
                hist[l < 0 ? 0 : (l > 255 ? 255 : l)]++;
                total++;
            }
        }
        if (total > 0) {
            long acc = 0, lo_t = total / 50, hi_t = (total * 49) / 50;
            int lo_i = 0, hi_i = 255;
            for (int i = 0; i < 256; i++) { acc += hist[i]; if (acc >= lo_t) { lo_i = i; break; } }
            acc = 0;
            for (int i = 0; i < 256; i++) { acc += hist[i]; if (acc >= hi_t) { hi_i = i; break; } }
            if (hi_i - lo_i >= 24) { auto_lo = lo_i / 255.0; auto_hi = hi_i / 255.0; }
            auto_gamma = 0.94;
        }
    }

    double light_bal = ed->adj[0] / 100.0, bright = ed->adj[1] / 100.0;
    double exp_mult  = pow(2.0, ed->adj[2] / 65.0), contrast = 1.0 + (ed->adj[3] / 100.0);
    double highl     = ed->adj[4] / 100.0, shadows = ed->adj[5] / 100.0;
    double sat       = 1.0 + (ed->adj[6] / 100.0), tint = ed->adj[7] / 100.0;
    double temp      = ed->adj[8] / 100.0, sharp = ed->adj[9] / 100.0, def = ed->adj[10] / 100.0;
    double lb_gamma  = pow(2.0, -light_bal * 0.75);

    for (int y = 0; y < h; y++) {
        guchar *row = px + y * rs;
        for (int x = 0; x < w; x++) {
            guchar *p = row + x * nch;
            double r = p[0] / 255.0, g = p[1] / 255.0, b = p[2] / 255.0;
            if (ed->auto_enhance) {
                double inv = 1.0 / (auto_hi - auto_lo);
                r = pow(clamp01((r - auto_lo) * inv), auto_gamma);
                g = pow(clamp01((g - auto_lo) * inv), auto_gamma);
                b = pow(clamp01((b - auto_lo) * inv), auto_gamma);
                double l = 0.299 * r + 0.587 * g + 0.114 * b;
                r = clamp01(l + (r - l) * 1.12); g = clamp01(l + (g - l) * 1.12); b = clamp01(l + (b - l) * 1.12);
            }
            if (ed->filter_id > 0) apply_filter_rgb(ed->filter_id, ed->filter_strength, &r, &g, &b);
            r = clamp01(r * exp_mult + bright * 0.45);
            g = clamp01(g * exp_mult + bright * 0.45);
            b = clamp01(b * exp_mult + bright * 0.45);
            if (fabs(light_bal) > 0.005) { r = pow(r, lb_gamma); g = pow(g, lb_gamma); b = pow(b, lb_gamma); }
            if (fabs(highl) > 0.005 || fabs(shadows) > 0.005) {
                double l = 0.299 * r + 0.587 * g + 0.114 * b;
                double delta = shadows * 0.42 * (1.0 - l) * (1.0 - l) + highl * 0.42 * l * l;
                r = clamp01(r + delta); g = clamp01(g + delta); b = clamp01(b + delta);
            }
            if (fabs(ed->adj[3]) > 0.5) {
                r = clamp01((r - 0.5) * contrast + 0.5);
                g = clamp01((g - 0.5) * contrast + 0.5);
                b = clamp01((b - 0.5) * contrast + 0.5);
            }
            if (fabs(temp) > 0.005 || fabs(tint) > 0.005) {
                r = clamp01(r + temp * 0.16 + tint * 0.07);
                g = clamp01(g - tint * 0.14);
                b = clamp01(b - temp * 0.16 + tint * 0.07);
            }
            if (fabs(ed->adj[6]) > 0.5) {
                double l = 0.299 * r + 0.587 * g + 0.114 * b;
                r = clamp01(l + (r - l) * sat); g = clamp01(l + (g - l) * sat); b = clamp01(l + (b - l) * sat);
            }
            p[0] = to_u8(r); p[1] = to_u8(g); p[2] = to_u8(b);
        }
    }

    if ((sharp > 0.01 || fabs(def) > 0.01) && w >= 3 && h >= 3) {
        size_t bsz = (size_t)h * (size_t)rs;
        guchar *src_c = (guchar *)malloc(bsz);
        if (src_c) {
            memcpy(src_c, px, bsz);
            double amt = sharp * 1.45 + def * 0.55;
            for (int y = 1; y < h - 1; y++) {
                guchar *dst_r = px + y * rs, *r0 = src_c + (y - 1) * rs, *r1 = src_c + y * rs, *r2 = src_c + (y + 1) * rs;
                for (int x = 1; x < w - 1; x++) {
                    int idx = x * nch;
                    for (int c = 0; c < 3; c++) {
                        int blur = (r0[idx-nch+c] + r0[idx+c] + r0[idx+nch+c] +
                                    r1[idx-nch+c] + r1[idx+c] + r1[idx+nch+c] +
                                    r2[idx-nch+c] + r2[idx+c] + r2[idx+nch+c]) / 9;
                        double val = r1[idx+c] + (r1[idx+c] - blur) * amt;
                        if (fabs(def) > 0.01) val = (((val / 255.0 - 0.5) * (1.0 + def * 0.28)) + 0.5) * 255.0;
                        int iv = (int)(val + 0.5);
                        dst_r[idx+c] = (guchar)(iv < 0 ? 0 : (iv > 255 ? 255 : iv));
                    }
                }
            }
            free(src_c);
        }
    }
    return out;
}

static void ed_compute_text_box(cairo_t *cr, const EdTextItem *ti, double ox, double oy, double ow, double oh,
                                double *out_tx, double *out_ty, double *out_w, double *out_h) {
    double fpx = fmax(12.0, ti->font_size * (oh / 700.0));
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, (ti->style == 0) ? CAIRO_FONT_WEIGHT_NORMAL : CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, fpx);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, ti->text, &ext);

    double tx = ox + ti->x * ow;
    double ty = oy + ti->y * oh;
    if (ti->align == 1)      tx -= ext.width * 0.5;
    else if (ti->align == 2) tx -= ext.width;

    if (tx < ox + 8.0) tx = ox + 8.0;
    if (tx + ext.width > ox + ow - 8.0) tx = fmax(ox + 8.0, ox + ow - 8.0 - ext.width);
    if (ty - ext.height < oy + 8.0) ty = oy + 8.0 + ext.height;
    if (ty > oy + oh - 8.0) ty = oy + oh - 8.0;

    *out_tx = tx; *out_ty = ty; *out_w = ext.width; *out_h = ext.height;
}

static void ed_draw_overlays(cairo_t *cr, const PhotoEditor *ed, double ox, double oy, double ow, double oh, bool show_sel) {
    cairo_save(cr);
    cairo_rectangle(cr, ox, oy, ow, oh);
    cairo_clip(cr);

    if (ed->stroke_count > 0 && ow > 4.0 && oh > 4.0) {
        int sw = (int)ceil(ow), sh = (int)ceil(oh);
        if (sw > 4096) sw = 4096;
        if (sh > 4096) sh = 4096;
        double sx = (double)sw / ow, sy = (double)sh / oh;
        cairo_surface_t *ov = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sw, sh);
        cairo_t *ocr = cairo_create(ov);
        cairo_set_line_cap(ocr, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(ocr, CAIRO_LINE_JOIN_ROUND);
        double sref = fmin((double)sw, (double)sh) / 600.0;
        for (int i = 0; i < ed->stroke_count; i++) {
            const EdStroke *st = &ed->strokes[i];
            if (st->count <= 0) continue;
            if (st->is_eraser) {
                cairo_set_operator(ocr, CAIRO_OPERATOR_CLEAR);
                cairo_set_line_width(ocr, fmax(4.0, st->size * 1.4 * sref));
            } else {
                cairo_set_operator(ocr, CAIRO_OPERATOR_OVER);
                cairo_set_source_rgb(ocr, st->r, st->g, st->b);
                cairo_set_line_width(ocr, fmax(1.5, st->size * sref));
            }
            cairo_move_to(ocr, st->x[0] * sw, st->y[0] * sh);
            if (st->count == 1) cairo_line_to(ocr, st->x[0] * sw + 0.5, st->y[0] * sh + 0.5);
            else for (int k = 1; k < st->count; k++) cairo_line_to(ocr, st->x[k] * sw, st->y[k] * sh);
            cairo_stroke(ocr);
        }
        cairo_destroy(ocr);
        cairo_save(cr);
        cairo_translate(cr, ox, oy);
        cairo_scale(cr, 1.0 / sx, 1.0 / sy);
        cairo_set_source_surface(cr, ov, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_surface_destroy(ov);
    }

    for (int i = 0; i < ed->text_count; i++) {
        const EdTextItem *ti = &ed->texts[i];
        if (!ti->text[0]) continue;
        double fpx = fmax(12.0, ti->font_size * (oh / 700.0));
        double tx = 0, ty = 0, tw = 0, th = 0;
        cairo_save(cr);
        ed_compute_text_box(cr, ti, ox, oy, ow, oh, &tx, &ty, &tw, &th);

        if (ti->style == 2) {
            cairo_set_source_rgba(cr, 0.05, 0.06, 0.09, 0.78);
            cairo_rectangle(cr, tx - 10, ty - th - 8, tw + 20, th + 16);
            cairo_fill(cr);
        } else if (ti->style == 1) {
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.72);
            cairo_move_to(cr, tx + 2.0, ty + 2.0);
            cairo_show_text(cr, ti->text);
        } else if (ti->style == 3) {
            cairo_move_to(cr, tx, ty);
            cairo_text_path(cr, ti->text);
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.90);
            cairo_set_line_width(cr, fmax(2.0, fpx * 0.12));
            cairo_stroke(cr);
        }
        cairo_set_source_rgb(cr, ti->r, ti->g, ti->b);
        cairo_move_to(cr, tx, ty);
        cairo_show_text(cr, ti->text);

        if (show_sel && ed->active_tab == 4 && i == ed->sel_text) {
            cairo_set_source_rgba(cr, 0.25, 0.65, 1.0, 0.92);
            cairo_set_line_width(cr, 1.5);
            cairo_rectangle(cr, tx - 6, ty - th - 6, tw + 12, th + 12);
            cairo_stroke(cr);
        }
        cairo_restore(cr);
    }

    cairo_restore(cr);
}

static void ed_rebuild_work_base(PhotoEditor *ed) {
    if (ed->work_base) { g_object_unref(ed->work_base); ed->work_base = NULL; }
    if (!ed->orig_full) return;
    int fw = gdk_pixbuf_get_width(ed->orig_full), fh = gdk_pixbuf_get_height(ed->orig_full);
    double sc = fmin(1.0, 1280.0 / (double)(fw > fh ? fw : fh));
    GdkPixbuf *scaled = (sc < 0.999)
        ? gdk_pixbuf_scale_simple(ed->orig_full, (int)(fw * sc), (int)(fh * sc), GDK_INTERP_BILINEAR)
        : g_object_ref(ed->orig_full);
    ed->work_base = ed_apply_transform(scaled, ed->rot_deg, ed->flip_h, ed->flip_v);
    g_object_unref(scaled);
}

static void ed_render_now(GalApp *app) {
    PhotoEditor *ed = &app->ed;
    if (ed->work_rendered) { g_object_unref(ed->work_rendered); ed->work_rendered = NULL; }
    if (ed->work_base) ed->work_rendered = ed_process_pixels(ed, ed->work_base);
    if (ed->canvas) gtk_widget_queue_draw(ed->canvas);
}

static gboolean on_ed_render_idle(gpointer data) {
    GalApp *app = (GalApp *)data;
    app->ed.render_tid = 0;
    ed_render_now(app);
    return G_SOURCE_REMOVE;
}

static void ed_schedule_render(GalApp *app) {
    if (app->ed.render_tid > 0) g_source_remove(app->ed.render_tid);
    app->ed.render_tid = g_timeout_add(35, on_ed_render_idle, app);
}

static void ed_set_zoom(PhotoEditor *ed, double nz) {
    if (nz < 0.5) nz = 0.5;
    if (nz > 8.0) nz = 8.0;
    ed->zoom = nz;
    if (nz <= 1.001) { ed->pan_x = 0.0; ed->pan_y = 0.0; }
    if (ed->lbl_ed_zoom) {
        char zb[24];
        snprintf(zb, sizeof(zb), "%d%%", (int)(ed->zoom * 100.0 + 0.5));
        gtk_label_set_text(GTK_LABEL(ed->lbl_ed_zoom), zb);
    }
    if (ed->canvas) gtk_widget_queue_draw(ed->canvas);
}

static void on_ed_zoom_out(GtkButton *b, gpointer d) { (void)b; PhotoEditor *e = &((GalApp *)d)->ed; ed_set_zoom(e, e->zoom / 1.25); }
static void on_ed_zoom_in(GtkButton *b, gpointer d)  { (void)b; PhotoEditor *e = &((GalApp *)d)->ed; ed_set_zoom(e, e->zoom * 1.25); }
static void on_ed_zoom_fit(GtkButton *b, gpointer d) { (void)b; PhotoEditor *e = &((GalApp *)d)->ed; e->pan_x = 0.0; e->pan_y = 0.0; ed_set_zoom(e, 1.0); }
static void on_ed_pan_toggle(GtkButton *b, gpointer d) {
    (void)b;
    PhotoEditor *e = &((GalApp *)d)->ed;
    e->pan_mode = !e->pan_mode;
    ed_sync_ui_widgets(e);
}

void hg_editor_update_layout(GalApp *app, int win_w) {
    PhotoEditor *ed = &app->ed;
    if (!ed->body_box || !ed->panel_box || win_w <= 0) return;
    bool stacked = (win_w < 760);
    if (stacked == ed->is_stacked && ed->layout_init) return;
    ed->is_stacked = stacked;
    ed->layout_init = true;

    if (stacked) {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(ed->body_box), GTK_ORIENTATION_VERTICAL);
        gtk_widget_set_size_request(ed->panel_box, -1, 250);
        gtk_widget_set_hexpand(ed->panel_box, TRUE);
        gtk_widget_set_vexpand(ed->panel_box, FALSE);
        gtk_widget_set_size_request(ed->canvas_wrap, -1, 220);
        gtk_style_context_remove_class(gtk_widget_get_style_context(ed->panel_box), "hg-ed-panel");
        gtk_style_context_add_class(gtk_widget_get_style_context(ed->panel_box), "hg-ed-panel-bottom");
    } else {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(ed->body_box), GTK_ORIENTATION_HORIZONTAL);
        gtk_widget_set_size_request(ed->panel_box, 304, -1);
        gtk_widget_set_hexpand(ed->panel_box, FALSE);
        gtk_widget_set_vexpand(ed->panel_box, TRUE);
        gtk_widget_set_size_request(ed->canvas_wrap, 260, -1);
        gtk_style_context_remove_class(gtk_widget_get_style_context(ed->panel_box), "hg-ed-panel-bottom");
        gtk_style_context_add_class(gtk_widget_get_style_context(ed->panel_box), "hg-ed-panel");
    }
    gtk_widget_queue_resize(ed->body_box);
}

static gboolean on_ed_canvas_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    PhotoEditor *ed = &((GalApp *)data)->ed;
    int aw = gtk_widget_get_allocated_width(w), ah = gtk_widget_get_allocated_height(w);
    cairo_set_source_rgb(cr, 0.055, 0.058, 0.070);
    cairo_rectangle(cr, 0, 0, aw, ah);
    cairo_fill(cr);

    GdkPixbuf *pb = ed->work_rendered ? ed->work_rendered : ed->work_base;
    if (!pb) return FALSE;
    int pw = gdk_pixbuf_get_width(pb), ph = gdk_pixbuf_get_height(pb);
    double fit_s = fmin((double)(aw - 28) / (double)pw, (double)(ah - 28) / (double)ph);
    if (fit_s <= 0.01) fit_s = 0.01;
    double z = (ed->zoom >= 0.5) ? ed->zoom : 1.0;
    double s = fit_s * z;
    double dw = pw * s, dh = ph * s;
    double dx = (aw - dw) * 0.5 + ed->pan_x;
    double dy = (ah - dh) * 0.5 + ed->pan_y;
    ed->img_rx = dx; ed->img_ry = dy; ed->img_rw = dw; ed->img_rh = dh;

    cairo_save(cr);
    cairo_translate(cr, dx, dy);
    cairo_scale(cr, s, s);
    gdk_cairo_set_source_pixbuf(cr, pb, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);

    ed_draw_overlays(cr, ed, dx, dy, dw, dh, true);

    if (ed->active_tab == 0 || ed->cx0 > 0.002 || ed->cy0 > 0.002 || ed->cx1 < 0.998 || ed->cy1 < 0.998) {
        double x0 = dx + ed->cx0 * dw, y0 = dy + ed->cy0 * dh;
        double x1 = dx + ed->cx1 * dw, y1 = dy + ed->cy1 * dh;
        double cw = x1 - x0, ch = y1 - y0;
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, ed->active_tab == 0 ? 0.58 : 0.42);
        cairo_rectangle(cr, dx, dy, dw, y0 - dy);
        cairo_rectangle(cr, dx, y1, dw, (dy + dh) - y1);
        cairo_rectangle(cr, dx, y0, x0 - dx, ch);
        cairo_rectangle(cr, x1, y0, (dx + dw) - x1, ch);
        cairo_fill(cr);

        if (ed->active_tab == 0) {
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.35);
            cairo_set_line_width(cr, 1.0);
            for (int k = 1; k <= 2; k++) {
                cairo_move_to(cr, x0 + cw * k / 3.0, y0); cairo_line_to(cr, x0 + cw * k / 3.0, y1);
                cairo_move_to(cr, x0, y0 + ch * k / 3.0); cairo_line_to(cr, x1, y0 + ch * k / 3.0);
            }
            cairo_stroke(cr);
            cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
            cairo_set_line_width(cr, 2.0);
            cairo_rectangle(cr, x0, y0, cw, ch);
            cairo_stroke(cr);
            double pts[4][2] = { {x0, y0}, {x1, y0}, {x0, y1}, {x1, y1} };
            for (int i = 0; i < 4; i++) {
                cairo_set_source_rgb(cr, 0.13, 0.52, 1.0);
                cairo_arc(cr, pts[i][0], pts[i][1], 7.0, 0, 2 * M_PI);
                cairo_fill_preserve(cr);
                cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
                cairo_set_line_width(cr, 2.0);
                cairo_stroke(cr);
            }
        }
    }

    if (ed->active_tab == 3 && !ed->pan_mode && ed->hover_in_canvas) {
        double rad = fmax(2.0, ed->pen_size * (ed->eraser_mode ? 1.4 : 1.0) * (fmin(dw, dh) / 600.0) * 0.5);
        cairo_save(cr);
        cairo_arc(cr, ed->hover_x, ed->hover_y, rad, 0, 2 * M_PI);
        if (ed->eraser_mode) cairo_set_source_rgba(cr, 1.0, 0.38, 0.38, 0.90);
        else                 cairo_set_source_rgba(cr, ed->pen_r, ed->pen_g, ed->pen_b, 0.92);
        cairo_set_line_width(cr, 1.8);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    return FALSE;
}

static gboolean on_ed_canvas_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data) {
    (void)w;
    PhotoEditor *ed = &((GalApp *)data)->ed;
    if (ev->direction == GDK_SCROLL_UP || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y < 0)) {
        ed_set_zoom(ed, ed->zoom * 1.18);
        return TRUE;
    }
    if (ev->direction == GDK_SCROLL_DOWN || (ev->direction == GDK_SCROLL_SMOOTH && ev->delta_y > 0)) {
        ed_set_zoom(ed, ed->zoom / 1.18);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_ed_canvas_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    GalApp *app = (GalApp *)data;
    PhotoEditor *ed = &app->ed;
    if (app->win) gtk_window_set_focus(GTK_WINDOW(app->win), NULL);
    if (ed->img_rw < 10.0 || ed->img_rh < 10.0) return FALSE;

    bool want_pan = (ev->button == 2 || ev->button == 3)
                 || (ev->button == 1 && (ed->pan_mode || ed->active_tab == 1 || ed->active_tab == 2));
    if (want_pan) {
        ed->panning_now = true;
        ed->pan_sx = ev->x; ed->pan_sy = ev->y;
        ed->pan_ox = ed->pan_x; ed->pan_oy = ed->pan_y;
        return TRUE;
    }

    if (ev->button != 1) return FALSE;
    double nx = clamp01((ev->x - ed->img_rx) / ed->img_rw), ny = clamp01((ev->y - ed->img_ry) / ed->img_rh);

    if (ed->active_tab == 0) {
        double x0 = ed->img_rx + ed->cx0 * ed->img_rw, y0 = ed->img_ry + ed->cy0 * ed->img_rh;
        double x1 = ed->img_rx + ed->cx1 * ed->img_rw, y1 = ed->img_ry + ed->cy1 * ed->img_rh;
        ed->drag_sx = nx; ed->drag_sy = ny;
        ed->drag_cx0 = ed->cx0; ed->drag_cy0 = ed->cy0; ed->drag_cx1 = ed->cx1; ed->drag_cy1 = ed->cy1;
        if (hypot(ev->x - x0, ev->y - y0) < 18.0)      ed->crop_drag_mode = 2;
        else if (hypot(ev->x - x1, ev->y - y0) < 18.0) ed->crop_drag_mode = 3;
        else if (hypot(ev->x - x0, ev->y - y1) < 18.0) ed->crop_drag_mode = 4;
        else if (hypot(ev->x - x1, ev->y - y1) < 18.0) ed->crop_drag_mode = 5;
        else if (ev->x >= x0 && ev->x <= x1 && ev->y >= y0 && ev->y <= y1) ed->crop_drag_mode = 1;
        else ed->crop_drag_mode = 0;
        return TRUE;
    }
    if (ed->active_tab == 3) {
        if (ed->stroke_count < ED_MAX_STROKES) {
            EdStroke *st = &ed->strokes[ed->stroke_count++];
            st->count = 1; st->x[0] = (float)nx; st->y[0] = (float)ny;
            st->r = ed->pen_r; st->g = ed->pen_g; st->b = ed->pen_b;
            st->size = ed->pen_size; st->is_eraser = ed->eraser_mode;
            ed->drawing_now = true;
            gtk_widget_queue_draw(ed->canvas);
        }
        return TRUE;
    }
    if (ed->active_tab == 4 && ed->text_count > 0) {
        cairo_surface_t *tmp_s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 4, 4);
        cairo_t *tmp_cr = cairo_create(tmp_s);
        int best = -1;
        for (int i = ed->text_count - 1; i >= 0; i--) {
            double tx = 0, ty = 0, tw = 0, th = 0;
            ed_compute_text_box(tmp_cr, &ed->texts[i], ed->img_rx, ed->img_ry, ed->img_rw, ed->img_rh, &tx, &ty, &tw, &th);
            if (ev->x >= tx - 14.0 && ev->x <= tx + tw + 14.0 && ev->y >= ty - th - 14.0 && ev->y <= ty + 14.0) {
                best = i; break;
            }
        }
        cairo_destroy(tmp_cr);
        cairo_surface_destroy(tmp_s);

        if (best >= 0) {
            ed->sel_text = best; ed->dragging_text = true; ed->ignore_ui = true;
            gtk_entry_set_text(GTK_ENTRY(ed->txt_entry), ed->texts[best].text);
            gtk_range_set_value(GTK_RANGE(ed->scale_txt_sz), ed->texts[best].font_size);
            gtk_combo_box_set_active(GTK_COMBO_BOX(ed->combo_txt_style), ed->texts[best].style);
            gtk_combo_box_set_active(GTK_COMBO_BOX(ed->combo_txt_align), ed->texts[best].align);
            ed->ignore_ui = false;
            gtk_widget_queue_draw(ed->canvas);
        }
        return TRUE;
    }
    return FALSE;
}

static gboolean on_ed_canvas_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data) {
    (void)w;
    PhotoEditor *ed = &((GalApp *)data)->ed;
    ed->hover_in_canvas = true;
    ed->hover_x = ev->x; ed->hover_y = ev->y;

    if (ed->panning_now) {
        ed->pan_x = ed->pan_ox + (ev->x - ed->pan_sx);
        ed->pan_y = ed->pan_oy + (ev->y - ed->pan_sy);
        gtk_widget_queue_draw(ed->canvas);
        return TRUE;
    }
    if (ed->img_rw < 10.0 || ed->img_rh < 10.0) return FALSE;
    double nx = clamp01((ev->x - ed->img_rx) / ed->img_rw), ny = clamp01((ev->y - ed->img_ry) / ed->img_rh);

    if (ed->active_tab == 0 && ed->crop_drag_mode > 0) {
        double dx = nx - ed->drag_sx, dy = ny - ed->drag_sy, min_s = 0.08;
        if (ed->crop_drag_mode == 1) {
            double cw = ed->drag_cx1 - ed->drag_cx0, ch = ed->drag_cy1 - ed->drag_cy0;
            double x0 = clamp01(ed->drag_cx0 + dx), y0 = clamp01(ed->drag_cy0 + dy);
            if (x0 + cw > 1.0) x0 = 1.0 - cw;
            if (y0 + ch > 1.0) y0 = 1.0 - ch;
            ed->cx0 = x0; ed->cy0 = y0; ed->cx1 = x0 + cw; ed->cy1 = y0 + ch;
        } else if (ed->crop_drag_mode == 2) { ed->cx0 = fmin(ed->cx1 - min_s, clamp01(ed->drag_cx0 + dx)); ed->cy0 = fmin(ed->cy1 - min_s, clamp01(ed->drag_cy0 + dy)); }
        else if (ed->crop_drag_mode == 3)   { ed->cx1 = fmax(ed->cx0 + min_s, clamp01(ed->drag_cx1 + dx)); ed->cy0 = fmin(ed->cy1 - min_s, clamp01(ed->drag_cy0 + dy)); }
        else if (ed->crop_drag_mode == 4)   { ed->cx0 = fmin(ed->cx1 - min_s, clamp01(ed->drag_cx0 + dx)); ed->cy1 = fmax(ed->cy0 + min_s, clamp01(ed->drag_cy1 + dy)); }
        else if (ed->crop_drag_mode == 5)   { ed->cx1 = fmax(ed->cx0 + min_s, clamp01(ed->drag_cx1 + dx)); ed->cy1 = fmax(ed->cy0 + min_s, clamp01(ed->drag_cy1 + dy)); }
        gtk_widget_queue_draw(ed->canvas);
        return TRUE;
    }
    if (ed->active_tab == 3 && ed->drawing_now && ed->stroke_count > 0) {
        EdStroke *st = &ed->strokes[ed->stroke_count - 1];
        if (st->count < ED_MAX_PTS) { st->x[st->count] = (float)nx; st->y[st->count] = (float)ny; st->count++; }
        gtk_widget_queue_draw(ed->canvas);
        return TRUE;
    }
    if (ed->active_tab == 4 && ed->dragging_text && ed->sel_text >= 0 && ed->sel_text < ed->text_count) {
        ed->texts[ed->sel_text].x = (float)nx; ed->texts[ed->sel_text].y = (float)ny;
        gtk_widget_queue_draw(ed->canvas);
        return TRUE;
    }
    if (ed->active_tab == 3 && !ed->pan_mode) gtk_widget_queue_draw(ed->canvas);
    return FALSE;
}

static gboolean on_ed_canvas_leave(GtkWidget *w, GdkEventCrossing *ev, gpointer data) {
    (void)w; (void)ev;
    PhotoEditor *ed = &((GalApp *)data)->ed;
    ed->hover_in_canvas = false;
    gtk_widget_queue_draw(ed->canvas);
    return FALSE;
}

static gboolean on_ed_canvas_release(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w; (void)ev;
    PhotoEditor *ed = &((GalApp *)data)->ed;
    ed->panning_now = false; ed->crop_drag_mode = 0; ed->drawing_now = false; ed->dragging_text = false;
    return FALSE;
}

static bool ed_save_to_path(GalApp *app, const char *dst_path) {
    PhotoEditor *ed = &app->ed;
    if (!ed->orig_full) return false;
    GdkPixbuf *tr = ed_apply_transform(ed->orig_full, ed->rot_deg, ed->flip_h, ed->flip_v);
    GdkPixbuf *proc = ed_process_pixels(ed, tr);
    g_object_unref(tr);
    if (!proc) return false;

    int fw = gdk_pixbuf_get_width(proc), fh = gdk_pixbuf_get_height(proc);
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, fw, fh);
    cairo_t *cr = cairo_create(surf);
    gdk_cairo_set_source_pixbuf(cr, proc, 0, 0);
    cairo_paint(cr);
    g_object_unref(proc);
    ed_draw_overlays(cr, ed, 0.0, 0.0, (double)fw, (double)fh, false);
    cairo_destroy(cr);

    int x0 = (int)(ed->cx0 * fw + 0.5), y0 = (int)(ed->cy0 * fh + 0.5);
    int cw = (int)((ed->cx1 - ed->cx0) * fw + 0.5), ch = (int)((ed->cy1 - ed->cy0) * fh + 0.5);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (cw < 4) cw = 4; if (ch < 4) ch = 4;
    if (x0 + cw > fw) cw = fw - x0; if (y0 + ch > fh) ch = fh - y0;

    GdkPixbuf *final_pb = gdk_pixbuf_get_from_surface(surf, x0, y0, cw, ch);
    cairo_surface_destroy(surf);
    if (!final_pb) return false;

    const char *dot = strrchr(dst_path, '.');
    bool is_png = (dot && strcasecmp(dot, ".png") == 0);
    bool ok = is_png ? gdk_pixbuf_save(final_pb, dst_path, "png", NULL, NULL)
                     : gdk_pixbuf_save(final_pb, dst_path, "jpeg", NULL, "quality", "94", NULL);
    g_object_unref(final_pb);
    return ok;
}

static void on_ed_save_copy(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    const char *orig = app->ed.filepath, *dot = strrchr(orig, '.');
    char base[900], dst[1060];
    const char *ext = (dot && (strcasecmp(dot, ".png") == 0 || strcasecmp(dot, ".jpg") == 0 || strcasecmp(dot, ".jpeg") == 0)) ? dot : ".jpg";
    size_t bl = dot ? (size_t)(dot - orig) : strlen(orig);
    if (bl >= sizeof(base)) bl = sizeof(base) - 1;
    memcpy(base, orig, bl); base[bl] = '\0';
    snprintf(dst, sizeof(dst), "%s_edited%s", base, ext);
    for (int i = 2; i < 1000 && access(dst, F_OK) == 0; i++) snprintf(dst, sizeof(dst), "%s_edited_%d%s", base, i, ext);
    if (ed_save_to_path(app, dst)) hg_editor_close(app, true, dst);
}

static void on_ed_save_orig(GtkButton *b, gpointer data) {
    (void)b;
    GalApp *app = (GalApp *)data;
    GtkWidget *cf = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
        GTK_MESSAGE_QUESTION, GTK_BUTTONS_YES_NO, "Overwrite original image with your edits?");
    gint r = gtk_dialog_run(GTK_DIALOG(cf));
    gtk_widget_destroy(cf);
    if (r != GTK_RESPONSE_YES) return;
    char dst[1024];
    snprintf(dst, sizeof(dst), "%s", app->ed.filepath);
    if (ed_save_to_path(app, dst)) hg_editor_close(app, true, dst);
}

static void ed_sync_swatch_row(GtkWidget **btns, int active_idx) {
    const char *hex[8] = { "#ffffff","#141418","#ef4040","#fac71f","#33cc6b","#2e8ffa","#ad57f5","#fa8529" };
    for (int i = 0; i < 8; i++) {
        if (!btns[i]) continue;
        bool on = (i == active_idx);
        bool light_bg = (i == 0 || i == 3);
        gtk_button_set_label(GTK_BUTTON(btns[i]), on ? "✓" : "");
        GtkCssProvider *p = gtk_css_provider_new();
        char css[260];
        snprintf(css, sizeof(css),
            "button { background-color: %s; background-image: none; color: %s; font-weight: 900; font-size: 13px; "
            "border-radius: 999px; border: %s; box-shadow: %s; padding: 0; min-width: 26px; min-height: 26px; }",
            hex[i], light_bg ? "#111116" : "#ffffff",
            on ? "2.5px solid #ffffff" : "1.5px solid rgba(255,255,255,0.35)",
            on ? "0 0 0 2px #4c8dff" : "none");
        gtk_css_provider_load_from_data(p, css, -1, NULL);
        gtk_style_context_add_provider(gtk_widget_get_style_context(btns[i]), GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_USER + 25);
        g_object_unref(p);
    }
}

static void ed_sync_ui_widgets(PhotoEditor *ed) {
    ed->ignore_ui = true;
    for (int i = 0; i < 11; i++) {
        if (ed->adj_scales[i]) gtk_range_set_value(GTK_RANGE(ed->adj_scales[i]), ed->adj[i]);
        if (ed->adj_vals[i]) {
            char v[16];
            snprintf(v, sizeof(v), "%+.0f", ed->adj[i]);
            gtk_label_set_text(GTK_LABEL(ed->adj_vals[i]), fabs(ed->adj[i]) < 0.5 ? "0" : v);
        }
    }
    if (ed->scale_filter_str) gtk_range_set_value(GTK_RANGE(ed->scale_filter_str), ed->filter_strength * 100.0);
    if (ed->btn_auto) {
        GtkStyleContext *sc = gtk_widget_get_style_context(ed->btn_auto);
        if (ed->auto_enhance) gtk_style_context_add_class(sc, "hg-pill-active");
        else                  gtk_style_context_remove_class(sc, "hg-pill-active");
    }
    if (ed->btn_pan_mode) {
        GtkStyleContext *sc = gtk_widget_get_style_context(ed->btn_pan_mode);
        if (ed->pan_mode) gtk_style_context_add_class(sc, "hg-pill-active");
        else              gtk_style_context_remove_class(sc, "hg-pill-active");
    }
    for (int i = 0; i < 6; i++) {
        if (!ed->asp_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(ed->asp_btns[i]);
        if (i == ed->crop_aspect) gtk_style_context_add_class(sc, "hg-pill-active");
        else                      gtk_style_context_remove_class(sc, "hg-pill-active");
    }
    for (int i = 0; i < 9; i++) {
        if (!ed->filter_btns[i]) continue;
        GtkStyleContext *sc = gtk_widget_get_style_context(ed->filter_btns[i]);
        if (i == ed->filter_id) {
            char fl[48];
            snprintf(fl, sizeof(fl), "✓ %s", ED_FILTER_NAMES[i]);
            gtk_button_set_label(GTK_BUTTON(ed->filter_btns[i]), fl);
            gtk_style_context_add_class(sc, "hg-pill-active");
        } else {
            gtk_button_set_label(GTK_BUTTON(ed->filter_btns[i]), ED_FILTER_NAMES[i]);
            gtk_style_context_remove_class(sc, "hg-pill-active");
        }
    }
    if (ed->lbl_active_filter) {
        char af[64];
        snprintf(af, sizeof(af), "Selected Filter: %s", ED_FILTER_NAMES[(ed->filter_id >= 0 && ed->filter_id < 9) ? ed->filter_id : 0]);
        gtk_label_set_text(GTK_LABEL(ed->lbl_active_filter), af);
    }
    if (ed->btn_pen && ed->btn_eraser) {
        GtkStyleContext *sp = gtk_widget_get_style_context(ed->btn_pen);
        GtkStyleContext *se = gtk_widget_get_style_context(ed->btn_eraser);
        if (!ed->eraser_mode) { gtk_style_context_add_class(sp, "hg-pill-active"); gtk_style_context_remove_class(se, "hg-pill-active"); }
        else                  { gtk_style_context_remove_class(sp, "hg-pill-active"); gtk_style_context_add_class(se, "hg-pill-active"); }
    }
    ed_sync_swatch_row(ed->pen_swatches, ed->pen_col_idx);
    ed_sync_swatch_row(ed->txt_swatches, ed->txt_col_idx);
    if (ed->lbl_pen_sz) { char b[32]; snprintf(b, sizeof(b), "Brush Size (%d px)", (int)(ed->pen_size + 0.5)); gtk_label_set_text(GTK_LABEL(ed->lbl_pen_sz), b); }
    if (ed->lbl_txt_sz) { char b[32]; snprintf(b, sizeof(b), "Text Size (%d px)",  (int)(ed->txt_size + 0.5)); gtk_label_set_text(GTK_LABEL(ed->lbl_txt_sz), b); }
    if (ed->lbl_ed_zoom) { char b[24]; snprintf(b, sizeof(b), "%d%%", (int)(ed->zoom * 100.0 + 0.5)); gtk_label_set_text(GTK_LABEL(ed->lbl_ed_zoom), b); }
    ed->ignore_ui = false;
}

static void on_ed_tab_btn(GtkButton *b, gpointer data) {
    GalApp *app = (GalApp *)data;
    int t = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "tab-id"));
    app->ed.active_tab = t;
    app->ed.pan_mode = false;
    const char *names[5] = { "crop", "filter", "adjust", "scribble", "text" };
    gtk_stack_set_visible_child_name(GTK_STACK(app->ed.tool_stack), names[t]);
    for (int i = 0; i < 5; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(app->ed.tab_btns[i]);
        if (i == t) gtk_style_context_add_class(sc, "hg-pill-active");
        else        gtk_style_context_remove_class(sc, "hg-pill-active");
    }
    ed_sync_ui_widgets(&app->ed);
    gtk_widget_queue_draw(app->ed.canvas);
}

static void on_ed_aspect_btn(GtkButton *b, gpointer data) {
    PhotoEditor *ed = &((GalApp *)data)->ed;
    int a = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "asp-id"));
    ed->crop_aspect = a;
    ed_sync_ui_widgets(ed);
    if (a == 0 || !ed->work_base) { ed->cx0 = 0; ed->cy0 = 0; ed->cx1 = 1; ed->cy1 = 1; gtk_widget_queue_draw(ed->canvas); return; }
    const double ratios[6] = { 0.0, 1.0, 4.0/3.0, 16.0/9.0, 3.0/4.0, 9.0/16.0 };
    double cur = (double)gdk_pixbuf_get_width(ed->work_base) / (double)gdk_pixbuf_get_height(ed->work_base);
    double nw = (cur > ratios[a]) ? (ratios[a] / cur) : 1.0;
    double nh = (cur > ratios[a]) ? 1.0 : (cur / ratios[a]);
    ed->cx0 = (1.0 - nw) * 0.5; ed->cx1 = 1.0 - ed->cx0;
    ed->cy0 = (1.0 - nh) * 0.5; ed->cy1 = 1.0 - ed->cy0;
    gtk_widget_queue_draw(ed->canvas);
}

static void on_ed_rot_l(GtkButton *b, gpointer d)    { (void)b; GalApp *a = (GalApp *)d; a->ed.rot_deg = (a->ed.rot_deg + 270) % 360; ed_rebuild_work_base(&a->ed); ed_render_now(a); }
static void on_ed_rot_r(GtkButton *b, gpointer d)    { (void)b; GalApp *a = (GalApp *)d; a->ed.rot_deg = (a->ed.rot_deg + 90) % 360;  ed_rebuild_work_base(&a->ed); ed_render_now(a); }
static void on_ed_flip_h(GtkButton *b, gpointer d)   { (void)b; GalApp *a = (GalApp *)d; a->ed.flip_h = !a->ed.flip_h; ed_rebuild_work_base(&a->ed); ed_render_now(a); }
static void on_ed_flip_v(GtkButton *b, gpointer d)   { (void)b; GalApp *a = (GalApp *)d; a->ed.flip_v = !a->ed.flip_v; ed_rebuild_work_base(&a->ed); ed_render_now(a); }
static void on_ed_reset_crop(GtkButton *b, gpointer d){ (void)b; PhotoEditor *e = &((GalApp *)d)->ed; e->crop_aspect = 0; e->cx0 = 0; e->cy0 = 0; e->cx1 = 1; e->cy1 = 1; ed_sync_ui_widgets(e); gtk_widget_queue_draw(e->canvas); }
static void on_ed_filter_btn(GtkButton *b, gpointer d){ GalApp *a = (GalApp *)d; a->ed.filter_id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "flt-id")); ed_sync_ui_widgets(&a->ed); ed_schedule_render(a); }
static void on_ed_filter_str(GtkRange *r, gpointer d) { GalApp *a = (GalApp *)d; if (!a->ed.ignore_ui) { a->ed.filter_strength = gtk_range_get_value(r) / 100.0; ed_schedule_render(a); } }
static void on_ed_auto_btn(GtkButton *b, gpointer d)  { (void)b; GalApp *a = (GalApp *)d; a->ed.auto_enhance = !a->ed.auto_enhance; ed_sync_ui_widgets(&a->ed); ed_schedule_render(a); }
static void on_ed_reset_adj(GtkButton *b, gpointer d) { (void)b; GalApp *a = (GalApp *)d; a->ed.auto_enhance = false; memset(a->ed.adj, 0, sizeof(a->ed.adj)); ed_sync_ui_widgets(&a->ed); ed_render_now(a); }

static void on_ed_adj_changed(GtkRange *r, gpointer d) {
    GalApp *a = (GalApp *)d;
    if (a->ed.ignore_ui) return;
    int id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(r), "adj-id"));
    double v = gtk_range_get_value(r);
    a->ed.adj[id] = v;
    if (a->ed.adj_vals[id]) { char b[16]; snprintf(b, sizeof(b), "%+.0f", v); gtk_label_set_text(GTK_LABEL(a->ed.adj_vals[id]), fabs(v) < 0.5 ? "0" : b); }
    ed_schedule_render(a);
}

static gboolean on_ed_adj_dblclick(GtkWidget *w, GdkEventButton *ev, gpointer d) {
    (void)d;
    if (ev->type == GDK_2BUTTON_PRESS && ev->button == 1) { gtk_range_set_value(GTK_RANGE(w), 0.0); return TRUE; }
    return FALSE;
}

static void on_ed_pen_color(GtkButton *b, gpointer d) { PhotoEditor *e = &((GalApp *)d)->ed; int ci = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "col-id")); e->pen_col_idx = ci; e->pen_r = ED_SWATCHES[ci][0]; e->pen_g = ED_SWATCHES[ci][1]; e->pen_b = ED_SWATCHES[ci][2]; e->eraser_mode = false; e->pan_mode = false; ed_sync_ui_widgets(e); }
static void on_ed_pen_size(GtkRange *r, gpointer d)   { PhotoEditor *e = &((GalApp *)d)->ed; e->pen_size = gtk_range_get_value(r); if (e->lbl_pen_sz) { char b[32]; snprintf(b, sizeof(b), "Brush Size (%d px)", (int)(e->pen_size + 0.5)); gtk_label_set_text(GTK_LABEL(e->lbl_pen_sz), b); } }
static void on_ed_pen_mode(GtkButton *b, gpointer d)  { PhotoEditor *e = &((GalApp *)d)->ed; e->eraser_mode = (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "is-er")) != 0); e->pan_mode = false; ed_sync_ui_widgets(e); }
static void on_ed_undo_stroke(GtkButton *b, gpointer d) { (void)b; PhotoEditor *e = &((GalApp *)d)->ed; if (e->stroke_count > 0) { e->stroke_count--; gtk_widget_queue_draw(e->canvas); } }
static void on_ed_clear_stroke(GtkButton *b, gpointer d){ (void)b; PhotoEditor *e = &((GalApp *)d)->ed; e->stroke_count = 0; gtk_widget_queue_draw(e->canvas); }

static void on_ed_txt_add(GtkButton *b, gpointer d) {
    (void)b; PhotoEditor *ed = &((GalApp *)d)->ed;
    if (ed->text_count >= ED_MAX_TEXTS) return;
    const char *s = gtk_entry_get_text(GTK_ENTRY(ed->txt_entry));
    EdTextItem *ti = &ed->texts[ed->text_count];
    snprintf(ti->text, sizeof(ti->text), "%.255s", (s && s[0]) ? s : "Hikmah OS");
    ti->x = 0.5f; ti->y = 0.5f; ti->font_size = ed->txt_size;
    ti->r = ed->txt_r; ti->g = ed->txt_g; ti->b = ed->txt_b; ti->style = ed->txt_style; ti->align = ed->txt_align;
    ed->sel_text = ed->text_count++;
    ed->pan_mode = false;
    ed_sync_ui_widgets(ed);
    gtk_widget_queue_draw(ed->canvas);
}
static void on_ed_txt_del(GtkButton *b, gpointer d) {
    (void)b; PhotoEditor *ed = &((GalApp *)d)->ed;
    if (ed->sel_text < 0 || ed->sel_text >= ed->text_count) return;
    for (int i = ed->sel_text; i + 1 < ed->text_count; i++) ed->texts[i] = ed->texts[i + 1];
    ed->text_count--; ed->sel_text = ed->text_count - 1;
    gtk_widget_queue_draw(ed->canvas);
}
static void on_ed_txt_changed(GtkEditable *e, gpointer d) {
    PhotoEditor *ed = &((GalApp *)d)->ed;
    if (ed->ignore_ui || ed->sel_text < 0 || ed->sel_text >= ed->text_count) return;
    snprintf(ed->texts[ed->sel_text].text, sizeof(ed->texts[ed->sel_text].text), "%.255s", gtk_entry_get_text(GTK_ENTRY(e)));
    gtk_widget_queue_draw(ed->canvas);
}
static void on_ed_txt_sz(GtkRange *r, gpointer d) {
    PhotoEditor *ed = &((GalApp *)d)->ed; ed->txt_size = gtk_range_get_value(r);
    if (ed->lbl_txt_sz) { char b[32]; snprintf(b, sizeof(b), "Text Size (%d px)", (int)(ed->txt_size + 0.5)); gtk_label_set_text(GTK_LABEL(ed->lbl_txt_sz), b); }
    if (!ed->ignore_ui && ed->sel_text >= 0 && ed->sel_text < ed->text_count) { ed->texts[ed->sel_text].font_size = ed->txt_size; gtk_widget_queue_draw(ed->canvas); }
}
static void on_ed_txt_style(GtkComboBox *cb, gpointer d) {
    PhotoEditor *ed = &((GalApp *)d)->ed; int s = gtk_combo_box_get_active(cb); if (s < 0) s = 0; ed->txt_style = s;
    if (!ed->ignore_ui && ed->sel_text >= 0 && ed->sel_text < ed->text_count) { ed->texts[ed->sel_text].style = s; gtk_widget_queue_draw(ed->canvas); }
}
static void on_ed_txt_align(GtkComboBox *cb, gpointer d) {
    PhotoEditor *ed = &((GalApp *)d)->ed; int a = gtk_combo_box_get_active(cb); if (a < 0) a = 1; ed->txt_align = a;
    if (!ed->ignore_ui && ed->sel_text >= 0 && ed->sel_text < ed->text_count) { ed->texts[ed->sel_text].align = a; gtk_widget_queue_draw(ed->canvas); }
}
static void on_ed_txt_color(GtkButton *b, gpointer d) {
    PhotoEditor *ed = &((GalApp *)d)->ed; int ci = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "col-id"));
    ed->txt_col_idx = ci; ed->txt_r = ED_SWATCHES[ci][0]; ed->txt_g = ED_SWATCHES[ci][1]; ed->txt_b = ED_SWATCHES[ci][2];
    if (ed->sel_text >= 0 && ed->sel_text < ed->text_count) { ed->texts[ed->sel_text].r = ed->txt_r; ed->texts[ed->sel_text].g = ed->txt_g; ed->texts[ed->sel_text].b = ed->txt_b; gtk_widget_queue_draw(ed->canvas); }
    ed_sync_ui_widgets(ed);
}
static void on_ed_reset_all(GtkButton *b, gpointer d) {
    (void)b; GalApp *a = (GalApp *)d; PhotoEditor *ed = &a->ed;
    ed->rot_deg = 0; ed->flip_h = false; ed->flip_v = false; ed->crop_aspect = 0; ed->eraser_mode = false; ed->pan_mode = false;
    ed->cx0 = 0; ed->cy0 = 0; ed->cx1 = 1; ed->cy1 = 1; ed->zoom = 1.0; ed->pan_x = 0.0; ed->pan_y = 0.0;
    ed->filter_id = 0; ed->filter_strength = 1.0; ed->auto_enhance = false; memset(ed->adj, 0, sizeof(ed->adj));
    ed->stroke_count = 0; ed->text_count = 0; ed->sel_text = -1;
    ed_rebuild_work_base(ed); ed_sync_ui_widgets(ed); ed_render_now(a);
}
static void on_ed_cancel(GtkButton *b, gpointer d) { (void)b; hg_editor_close((GalApp *)d, false, NULL); }

static GtkWidget *make_swatch_row(GCallback cb, GalApp *app, GtkWidget **out_btns) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    for (int i = 0; i < 8; i++) {
        GtkWidget *btn = gtk_button_new();
        gtk_widget_set_size_request(btn, 28, 28);
        gtk_widget_set_can_focus(btn, FALSE);
        g_object_set_data(G_OBJECT(btn), "col-id", GINT_TO_POINTER(i));
        g_signal_connect(btn, "clicked", cb, app);
        gtk_box_pack_start(GTK_BOX(row), btn, FALSE, FALSE, 0);
        if (out_btns) out_btns[i] = btn;
    }
    return row;
}

GtkWidget *hg_editor_build_ui(GalApp *app) {
    PhotoEditor *ed = &app->ed;
    memset(ed, 0, sizeof(*ed));
    ed->cx1 = 1.0; ed->cy1 = 1.0; ed->filter_strength = 1.0; ed->zoom = 1.0;
    ed->pen_col_idx = 2; ed->pen_r = ED_SWATCHES[2][0]; ed->pen_g = ED_SWATCHES[2][1]; ed->pen_b = ED_SWATCHES[2][2]; ed->pen_size = 8.0;
    ed->txt_col_idx = 0; ed->txt_r = ED_SWATCHES[0][0]; ed->txt_g = ED_SWATCHES[0][1]; ed->txt_b = ED_SWATCHES[0][2]; ed->txt_size = 42.0;
    ed->txt_style = 1; ed->txt_align = 1; ed->sel_text = -1;

    ed->root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "hg-viewer-bar");
    GtkWidget *b_can = gtk_button_new_with_label("Cancel");
    gtk_widget_set_can_focus(b_can, FALSE); gtk_style_context_add_class(gtk_widget_get_style_context(b_can), "hg-pill-btn");
    g_signal_connect(b_can, "clicked", G_CALLBACK(on_ed_cancel), app);

    ed->lbl_status = gtk_label_new("Edit");
    gtk_label_set_ellipsize(GTK_LABEL(ed->lbl_status), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(ed->lbl_status), 0.5f);
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->lbl_status), "hg-title");

    GtkWidget *b_rst = gtk_button_new_with_label("Reset");
    gtk_widget_set_can_focus(b_rst, FALSE); gtk_style_context_add_class(gtk_widget_get_style_context(b_rst), "hg-pill-btn");
    g_signal_connect(b_rst, "clicked", G_CALLBACK(on_ed_reset_all), app);

    GtkWidget *b_sc = gtk_button_new_with_label("Save Copy");
    gtk_widget_set_can_focus(b_sc, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_sc), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_sc), "hg-pill-active");
    g_signal_connect(b_sc, "clicked", G_CALLBACK(on_ed_save_copy), app);

    GtkWidget *b_so = gtk_button_new_with_label("Save");
    gtk_widget_set_can_focus(b_so, FALSE);
    gtk_widget_set_tooltip_text(b_so, "Overwrite Original Image");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_so), "hg-danger-btn");
    g_signal_connect(b_so, "clicked", G_CALLBACK(on_ed_save_orig), app);

    gtk_box_pack_start(GTK_BOX(hdr), b_can, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hdr), ed->lbl_status, TRUE, TRUE, 4);
    gtk_box_pack_end(GTK_BOX(hdr), b_so,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), b_sc,  FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hdr), b_rst, FALSE, FALSE, 0);

    GtkWidget *eh_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(eh_sc), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(eh_sc), FALSE);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(eh_sc), TRUE);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(eh_sc), 120);
    gtk_container_add(GTK_CONTAINER(eh_sc), hdr);

    ed->body_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(ed->body_box, TRUE);
    gtk_widget_set_vexpand(ed->body_box, TRUE);

    ed->canvas_wrap = gtk_overlay_new();
    gtk_widget_set_hexpand(ed->canvas_wrap, TRUE);
    gtk_widget_set_vexpand(ed->canvas_wrap, TRUE);

    ed->canvas = gtk_drawing_area_new();
    gtk_widget_set_hexpand(ed->canvas, TRUE);
    gtk_widget_set_vexpand(ed->canvas, TRUE);
    gtk_widget_add_events(ed->canvas, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
                                      GDK_LEAVE_NOTIFY_MASK | GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(ed->canvas, "draw",                 G_CALLBACK(on_ed_canvas_draw),    app);
    g_signal_connect(ed->canvas, "button-press-event",   G_CALLBACK(on_ed_canvas_press),   app);
    g_signal_connect(ed->canvas, "motion-notify-event",  G_CALLBACK(on_ed_canvas_motion),  app);
    g_signal_connect(ed->canvas, "button-release-event", G_CALLBACK(on_ed_canvas_release), app);
    g_signal_connect(ed->canvas, "leave-notify-event",   G_CALLBACK(on_ed_canvas_leave),   app);
    g_signal_connect(ed->canvas, "scroll-event",         G_CALLBACK(on_ed_canvas_scroll),  app);
    gtk_container_add(GTK_CONTAINER(ed->canvas_wrap), ed->canvas);

    GtkWidget *zbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_halign(zbar, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(zbar, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(zbar, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(zbar), "hg-ed-zoombar");

    GtkWidget *b_zm = gtk_button_new_with_label("−");
    gtk_widget_set_can_focus(b_zm, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_zm), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_zm), "hg-zoom-btn");
    g_signal_connect(b_zm, "clicked", G_CALLBACK(on_ed_zoom_out), app);

    ed->lbl_ed_zoom = gtk_label_new("100%");
    gtk_widget_set_size_request(ed->lbl_ed_zoom, 42, -1);

    GtkWidget *b_zp = gtk_button_new_with_label("+");
    gtk_widget_set_can_focus(b_zp, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_zp), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_zp), "hg-zoom-btn");
    g_signal_connect(b_zp, "clicked", G_CALLBACK(on_ed_zoom_in), app);

    GtkWidget *b_zf = gtk_button_new_with_label("Fit");
    gtk_widget_set_can_focus(b_zf, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_zf), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_zf), "hg-ed-tab");
    g_signal_connect(b_zf, "clicked", G_CALLBACK(on_ed_zoom_fit), app);

    ed->btn_pan_mode = gtk_button_new_with_label("Pan");
    gtk_widget_set_can_focus(ed->btn_pan_mode, FALSE);
    gtk_widget_set_tooltip_text(ed->btn_pan_mode, "Drag image to pan (or middle/right-drag anytime)");
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->btn_pan_mode), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->btn_pan_mode), "hg-ed-tab");
    g_signal_connect(ed->btn_pan_mode, "clicked", G_CALLBACK(on_ed_pan_toggle), app);

    gtk_box_pack_start(GTK_BOX(zbar), b_zm, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(zbar), ed->lbl_ed_zoom, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(zbar), b_zp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(zbar), b_zf, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(zbar), ed->btn_pan_mode, FALSE, FALSE, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(ed->canvas_wrap), zbar);

    ed->panel_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_size_request(ed->panel_box, 304, -1);
    gtk_widget_set_hexpand(ed->panel_box, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->panel_box), "hg-ed-panel");

    GtkWidget *tbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    const char *tlbls[5] = { "Crop", "Filter", "Adjust", "Draw", "Text" };
    for (int i = 0; i < 5; i++) {
        ed->tab_btns[i] = gtk_button_new_with_label(tlbls[i]);
        gtk_widget_set_can_focus(ed->tab_btns[i], FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(ed->tab_btns[i]), "hg-pill-btn");
        gtk_style_context_add_class(gtk_widget_get_style_context(ed->tab_btns[i]), "hg-ed-tab");
        if (i == 0) gtk_style_context_add_class(gtk_widget_get_style_context(ed->tab_btns[i]), "hg-pill-active");
        g_object_set_data(G_OBJECT(ed->tab_btns[i]), "tab-id", GINT_TO_POINTER(i));
        g_signal_connect(ed->tab_btns[i], "clicked", G_CALLBACK(on_ed_tab_btn), app);
        gtk_box_pack_start(GTK_BOX(tbar), ed->tab_btns[i], TRUE, TRUE, 0);
    }

    GtkWidget *panel_sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(panel_sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(panel_sc, TRUE);

    ed->tool_stack = gtk_stack_new();
    gtk_stack_set_homogeneous(GTK_STACK(ed->tool_stack), FALSE);

    GtkWidget *p_crop = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *r_tr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *tr_l[4] = { "↺ 90°", "↻ 90°", "Flip H", "Flip V" };
    GCallback tr_cb[4] = { G_CALLBACK(on_ed_rot_l), G_CALLBACK(on_ed_rot_r), G_CALLBACK(on_ed_flip_h), G_CALLBACK(on_ed_flip_v) };
    for (int i = 0; i < 4; i++) {
        GtkWidget *bt = gtk_button_new_with_label(tr_l[i]);
        gtk_widget_set_can_focus(bt, FALSE); gtk_style_context_add_class(gtk_widget_get_style_context(bt), "hg-pill-btn");
        g_signal_connect(bt, "clicked", tr_cb[i], app);
        gtk_box_pack_start(GTK_BOX(r_tr), bt, TRUE, TRUE, 0);
    }
    GtkWidget *g_asp = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g_asp), 6); gtk_grid_set_column_spacing(GTK_GRID(g_asp), 6);
    gtk_grid_set_column_homogeneous(GTK_GRID(g_asp), TRUE);
    const char *asps[6] = { "Free", "1:1", "4:3", "16:9", "3:4", "9:16" };
    for (int i = 0; i < 6; i++) {
        GtkWidget *ab = gtk_button_new_with_label(asps[i]);
        ed->asp_btns[i] = ab;
        gtk_widget_set_can_focus(ab, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(ab), "hg-pill-btn");
        g_object_set_data(G_OBJECT(ab), "asp-id", GINT_TO_POINTER(i));
        g_signal_connect(ab, "clicked", G_CALLBACK(on_ed_aspect_btn), app);
        gtk_grid_attach(GTK_GRID(g_asp), ab, i % 3, i / 3, 1, 1);
    }
    GtkWidget *b_rc = gtk_button_new_with_label("Reset Crop Area");
    gtk_widget_set_can_focus(b_rc, FALSE); gtk_style_context_add_class(gtk_widget_get_style_context(b_rc), "hg-pill-btn");
    g_signal_connect(b_rc, "clicked", G_CALLBACK(on_ed_reset_crop), app);
    gtk_box_pack_start(GTK_BOX(p_crop), gtk_label_new("Rotate & Flip"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_crop), r_tr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_crop), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p_crop), gtk_label_new("Crop Ratio (Drag corners)"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_crop), g_asp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_crop), b_rc,  FALSE, FALSE, 4);
    gtk_stack_add_named(GTK_STACK(ed->tool_stack), p_crop, "crop");

    GtkWidget *p_flt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    ed->lbl_active_filter = gtk_label_new("Selected Filter: Original");
    gtk_label_set_xalign(GTK_LABEL(ed->lbl_active_filter), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->lbl_active_filter), "hg-sub");

    GtkWidget *g_flt = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g_flt), 6); gtk_grid_set_column_spacing(GTK_GRID(g_flt), 6);
    gtk_grid_set_column_homogeneous(GTK_GRID(g_flt), TRUE);
    for (int i = 0; i < 9; i++) {
        ed->filter_btns[i] = gtk_button_new_with_label(ED_FILTER_NAMES[i]);
        gtk_widget_set_can_focus(ed->filter_btns[i], FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(ed->filter_btns[i]), "hg-pill-btn");
        g_object_set_data(G_OBJECT(ed->filter_btns[i]), "flt-id", GINT_TO_POINTER(i));
        g_signal_connect(ed->filter_btns[i], "clicked", G_CALLBACK(on_ed_filter_btn), app);
        gtk_grid_attach(GTK_GRID(g_flt), ed->filter_btns[i], i % 2, i / 2, 1, 1);
    }
    ed->scale_filter_str = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 100.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(ed->scale_filter_str), FALSE);
    gtk_range_set_value(GTK_RANGE(ed->scale_filter_str), 100.0);
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->scale_filter_str), "hg-vid-seek");
    g_signal_connect(ed->scale_filter_str, "value-changed", G_CALLBACK(on_ed_filter_str), app);
    gtk_box_pack_start(GTK_BOX(p_flt), ed->lbl_active_filter, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_flt), g_flt, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_flt), gtk_label_new("Filter Intensity"), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(p_flt), ed->scale_filter_str, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(ed->tool_stack), p_flt, "filter");

    GtkWidget *p_adj = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *r_auto = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    ed->btn_auto = gtk_button_new_with_label("✦ Auto Enhance");
    gtk_widget_set_can_focus(ed->btn_auto, FALSE); gtk_style_context_add_class(gtk_widget_get_style_context(ed->btn_auto), "hg-pill-btn");
    g_signal_connect(ed->btn_auto, "clicked", G_CALLBACK(on_ed_auto_btn), app);
    GtkWidget *b_ra = gtk_button_new_with_label("Reset");
    gtk_widget_set_can_focus(b_ra, FALSE); gtk_style_context_add_class(gtk_widget_get_style_context(b_ra), "hg-pill-btn");
    g_signal_connect(b_ra, "clicked", G_CALLBACK(on_ed_reset_adj), app);
    gtk_box_pack_start(GTK_BOX(r_auto), ed->btn_auto, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(r_auto), b_ra, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_adj), r_auto, FALSE, FALSE, 2);

    for (int i = 0; i < 11; i++) {
        GtkWidget *lr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
        GtkWidget *nm = gtk_label_new(ED_ADJ_NAMES[i]);
        gtk_label_set_xalign(GTK_LABEL(nm), 0.0f); gtk_style_context_add_class(gtk_widget_get_style_context(nm), "hg-sub");
        ed->adj_vals[i] = gtk_label_new("0"); gtk_style_context_add_class(gtk_widget_get_style_context(ed->adj_vals[i]), "hg-sub");
        gtk_box_pack_start(GTK_BOX(lr), nm, TRUE, TRUE, 0);
        gtk_box_pack_end(GTK_BOX(lr), ed->adj_vals[i], FALSE, FALSE, 0);
        ed->adj_scales[i] = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, (i == 9) ? 0.0 : -100.0, 100.0, 1.0);
        gtk_scale_set_draw_value(GTK_SCALE(ed->adj_scales[i]), FALSE); gtk_range_set_value(GTK_RANGE(ed->adj_scales[i]), 0.0);
        gtk_widget_set_tooltip_text(ed->adj_scales[i], "Double-click to reset to 0");
        gtk_style_context_add_class(gtk_widget_get_style_context(ed->adj_scales[i]), "hg-vid-seek");
        g_object_set_data(G_OBJECT(ed->adj_scales[i]), "adj-id", GINT_TO_POINTER(i));
        g_signal_connect(ed->adj_scales[i], "value-changed",      G_CALLBACK(on_ed_adj_changed),  app);
        g_signal_connect(ed->adj_scales[i], "button-press-event", G_CALLBACK(on_ed_adj_dblclick), app);
        gtk_box_pack_start(GTK_BOX(p_adj), lr, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(p_adj), ed->adj_scales[i], FALSE, FALSE, 0);
    }
    gtk_stack_add_named(GTK_STACK(ed->tool_stack), p_adj, "adjust");

    GtkWidget *p_draw = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *r_pm = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *b_pen = gtk_button_new_with_label("Pencil"), *b_era = gtk_button_new_with_label("Eraser");
    ed->btn_pen = b_pen; ed->btn_eraser = b_era;
    gtk_widget_set_can_focus(b_pen, FALSE); gtk_widget_set_can_focus(b_era, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_pen), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_era), "hg-pill-btn");
    g_object_set_data(G_OBJECT(b_pen), "is-er", GINT_TO_POINTER(0)); g_object_set_data(G_OBJECT(b_era), "is-er", GINT_TO_POINTER(1));
    g_signal_connect(b_pen, "clicked", G_CALLBACK(on_ed_pen_mode), app);
    g_signal_connect(b_era, "clicked", G_CALLBACK(on_ed_pen_mode), app);
    gtk_box_pack_start(GTK_BOX(r_pm), b_pen, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(r_pm), b_era, TRUE, TRUE, 0);

    ed->lbl_pen_sz = gtk_label_new("Brush Size (8 px)");
    gtk_label_set_xalign(GTK_LABEL(ed->lbl_pen_sz), 0.0f);
    GtkWidget *sc_ps = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 2.0, 40.0, 1.0);
    gtk_scale_set_draw_value(GTK_SCALE(sc_ps), FALSE); gtk_range_set_value(GTK_RANGE(sc_ps), 8.0);
    gtk_style_context_add_class(gtk_widget_get_style_context(sc_ps), "hg-vid-seek");
    g_signal_connect(sc_ps, "value-changed", G_CALLBACK(on_ed_pen_size), app);

    GtkWidget *r_pu = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *b_un = gtk_button_new_with_label("Undo"), *b_cl = gtk_button_new_with_label("Clear All");
    gtk_widget_set_can_focus(b_un, FALSE); gtk_widget_set_can_focus(b_cl, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_un), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_cl), "hg-danger-btn");
    g_signal_connect(b_un, "clicked", G_CALLBACK(on_ed_undo_stroke), app);
    g_signal_connect(b_cl, "clicked", G_CALLBACK(on_ed_clear_stroke), app);
    gtk_box_pack_start(GTK_BOX(r_pu), b_un, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(r_pu), b_cl, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(p_draw), r_pm, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_draw), gtk_label_new("Pen Color"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_draw), make_swatch_row(G_CALLBACK(on_ed_pen_color), app, ed->pen_swatches), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_draw), ed->lbl_pen_sz, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_draw), sc_ps, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_draw), r_pu, FALSE, FALSE, 4);
    gtk_stack_add_named(GTK_STACK(ed->tool_stack), p_draw, "scribble");

    GtkWidget *p_txt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    ed->txt_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ed->txt_entry), "Type text to add...");
    g_signal_connect(ed->txt_entry, "changed", G_CALLBACK(on_ed_txt_changed), app);

    GtkWidget *r_ta = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *b_addt = gtk_button_new_with_label("+ Add Text"), *b_delt = gtk_button_new_with_label("Delete");
    gtk_widget_set_can_focus(b_addt, FALSE); gtk_widget_set_can_focus(b_delt, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b_addt), "hg-pill-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_delt), "hg-danger-btn");
    g_signal_connect(b_addt, "clicked", G_CALLBACK(on_ed_txt_add), app);
    g_signal_connect(b_delt, "clicked", G_CALLBACK(on_ed_txt_del), app);
    gtk_box_pack_start(GTK_BOX(r_ta), b_addt, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(r_ta), b_delt, FALSE, FALSE, 0);

    ed->lbl_txt_sz = gtk_label_new("Text Size (42 px)");
    gtk_label_set_xalign(GTK_LABEL(ed->lbl_txt_sz), 0.0f);
    ed->scale_txt_sz = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 16.0, 120.0, 2.0);
    gtk_scale_set_draw_value(GTK_SCALE(ed->scale_txt_sz), FALSE); gtk_range_set_value(GTK_RANGE(ed->scale_txt_sz), 42.0);
    gtk_style_context_add_class(gtk_widget_get_style_context(ed->scale_txt_sz), "hg-vid-seek");
    g_signal_connect(ed->scale_txt_sz, "value-changed", G_CALLBACK(on_ed_txt_sz), app);

    ed->combo_txt_style = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_style), "Style: Clean");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_style), "Style: Bold Shadow");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_style), "Style: Banner Box");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_style), "Style: Outline");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ed->combo_txt_style), 1);
    g_signal_connect(ed->combo_txt_style, "changed", G_CALLBACK(on_ed_txt_style), app);

    ed->combo_txt_align = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_align), "Align: Left");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_align), "Align: Center");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(ed->combo_txt_align), "Align: Right");
    gtk_combo_box_set_active(GTK_COMBO_BOX(ed->combo_txt_align), 1);
    g_signal_connect(ed->combo_txt_align, "changed", G_CALLBACK(on_ed_txt_align), app);

    GtkWidget *l_th = gtk_label_new("Tip: Click & drag any text on the photo to move it.");
    gtk_label_set_line_wrap(GTK_LABEL(l_th), TRUE); gtk_style_context_add_class(gtk_widget_get_style_context(l_th), "hg-sub");

    gtk_box_pack_start(GTK_BOX(p_txt), ed->txt_entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_txt), r_ta, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_txt), ed->lbl_txt_sz, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_txt), ed->scale_txt_sz, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_txt), ed->combo_txt_style, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_txt), ed->combo_txt_align, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_txt), make_swatch_row(G_CALLBACK(on_ed_txt_color), app, ed->txt_swatches), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(p_txt), l_th, FALSE, FALSE, 2);
    gtk_stack_add_named(GTK_STACK(ed->tool_stack), p_txt, "text");

    gtk_container_add(GTK_CONTAINER(panel_sc), ed->tool_stack);
    gtk_box_pack_start(GTK_BOX(ed->panel_box), tbar, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(ed->panel_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(ed->panel_box), panel_sc, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(ed->body_box), ed->canvas_wrap, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(ed->body_box),   ed->panel_box,   FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(ed->root_box), eh_sc,        FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ed->root_box), ed->body_box, TRUE,  TRUE,  0);

    ed_sync_ui_widgets(ed);
    return ed->root_box;
}

void hg_editor_open(GalApp *app, const char *filepath) {
    if (!filepath || !filepath[0]) return;
    PhotoEditor *ed = &app->ed;
    if (ed->render_tid > 0) { g_source_remove(ed->render_tid); ed->render_tid = 0; }
    if (ed->orig_full)     { g_object_unref(ed->orig_full);     ed->orig_full = NULL; }
    if (ed->work_base)     { g_object_unref(ed->work_base);     ed->work_base = NULL; }
    if (ed->work_rendered) { g_object_unref(ed->work_rendered); ed->work_rendered = NULL; }

    GdkPixbuf *raw = gdk_pixbuf_new_from_file(filepath, NULL);
    if (!raw) return;
    ed->orig_full = gdk_pixbuf_apply_embedded_orientation(raw);
    g_object_unref(raw);

    snprintf(ed->filepath, sizeof(ed->filepath), "%.1023s", filepath);
    const char *sl = strrchr(filepath, '/');
    char ttl[300];
    snprintf(ttl, sizeof(ttl), "Edit — %.240s", sl ? (sl + 1) : filepath);
    gtk_label_set_text(GTK_LABEL(ed->lbl_status), ttl);

    ed->active = true; app->in_editor = true;
    ed->rot_deg = 0; ed->flip_h = false; ed->flip_v = false;
    ed->crop_aspect = 0; ed->eraser_mode = false; ed->pan_mode = false;
    ed->cx0 = 0; ed->cy0 = 0; ed->cx1 = 1; ed->cy1 = 1;
    ed->zoom = 1.0; ed->pan_x = 0.0; ed->pan_y = 0.0;
    ed->filter_id = 0; ed->filter_strength = 1.0; ed->auto_enhance = false;
    memset(ed->adj, 0, sizeof(ed->adj));
    ed->stroke_count = 0; ed->text_count = 0; ed->sel_text = -1;

    ed_rebuild_work_base(ed);
    ed_sync_ui_widgets(ed);
    ed_render_now(app);

    gtk_widget_hide(app->left_spacer);
    gtk_widget_hide(app->sidebar_revealer);
    gtk_widget_hide(app->drawer_scrim);
    gtk_stack_set_visible_child_name(GTK_STACK(app->right_stack), "editor");
    int ww = 0, wh = 0;
    gtk_window_get_size(GTK_WINDOW(app->win), &ww, &wh);
    ed->layout_init = false;
    hg_editor_update_layout(app, ww > 0 ? ww : 900);
}

void hg_editor_close(GalApp *app, bool saved, const char *saved_path) {
    PhotoEditor *ed = &app->ed;
    if (ed->render_tid > 0) { g_source_remove(ed->render_tid); ed->render_tid = 0; }
    if (ed->orig_full)     { g_object_unref(ed->orig_full);     ed->orig_full = NULL; }
    if (ed->work_base)     { g_object_unref(ed->work_base);     ed->work_base = NULL; }
    if (ed->work_rendered) { g_object_unref(ed->work_rendered); ed->work_rendered = NULL; }
    ed->active = false;
    app->in_editor = false;
    hg_ui_on_editor_closed(app, saved, saved_path);
}

static void on_ocr_copy_all(GtkButton *b, gpointer data) {
    GtkTextBuffer *tb = GTK_TEXT_BUFFER(data);
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(tb, &s, &e);
    gchar *txt = gtk_text_buffer_get_text(tb, &s, &e, FALSE);
    if (txt && txt[0]) {
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), txt, -1);
        gtk_button_set_label(b, "✓ Copied to Clipboard!");
    }
    g_free(txt);
}

void hg_ocr_show_dialog(GalApp *app, const char *filepath) {
    if (!filepath || !filepath[0]) return;
    if (system("command -v tesseract >/dev/null 2>&1") != 0) {
        GtkWidget *er = gtk_message_dialog_new(GTK_WINDOW(app->win), GTK_DIALOG_MODAL,
            GTK_MESSAGE_WARNING, GTK_BUTTONS_OK, "OCR engine (tesseract-ocr) is not installed.");
        gtk_dialog_run(GTK_DIALOG(er));
        gtk_widget_destroy(er);
        return;
    }

    char esc[1200];
    size_t j = 0;
    for (size_t i = 0; filepath[i] && j + 4 < sizeof(esc); i++) {
        if (filepath[i] == '\'') { memcpy(esc + j, "'\\''", 4); j += 4; }
        else esc[j++] = filepath[i];
    }
    esc[j] = '\0';

    char cmd[1500];
    snprintf(cmd, sizeof(cmd), "tesseract '%s' stdout --psm 3 2>/dev/null", esc);
    GString *out = g_string_new(NULL);
    FILE *pf = popen(cmd, "r");
    if (pf) {
        char buf[1024];
        size_t nr;
        while ((nr = fread(buf, 1, sizeof(buf), pf)) > 0) g_string_append_len(out, buf, (gssize)nr);
        pclose(pf);
    }
    g_strstrip(out->str);

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Extract Text (OCR)", GTK_WINDOW(app->win), GTK_DIALOG_MODAL, "Close", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 500, 360);

    GtkWidget *ca = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(vb), 14);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    GtkWidget *tv = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(tv), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(tv), 10);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(tv), 10);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 8);
    GtkTextBuffer *tb = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    gtk_text_buffer_set_text(tb, out->str[0] ? out->str : "(No readable text detected in this image)", -1);
    gtk_container_add(GTK_CONTAINER(sc), tv);

    GtkWidget *btn_cp = gtk_button_new_with_label("Copy All Extracted Text");
    gtk_widget_set_sensitive(btn_cp, out->str[0] != '\0');
    g_signal_connect(btn_cp, "clicked", G_CALLBACK(on_ocr_copy_all), tb);

    gtk_box_pack_start(GTK_BOX(vb), sc, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(vb), btn_cp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ca), vb, TRUE, TRUE, 0);
    gtk_widget_show_all(ca);

    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    g_string_free(out, TRUE);
}
