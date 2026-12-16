#define _GNU_SOURCE
#include <cairo.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r) {
    if (r > h * 0.5) r = h * 0.5;
    if (r > w * 0.5) r = w * 0.5;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI * 0.5, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0,           M_PI * 0.5);
    cairo_arc(cr, x + r,     y + h - r, r, M_PI * 0.5,  M_PI);
    cairo_arc(cr, x + r,     y + r,     r, M_PI,        M_PI * 1.5);
    cairo_close_path(cr);
}

static void render_text_png(const char *out_path, int w, int h,
                            const char *text, const char *font_desc,
                            double r, double g, double b, double a,
                            int glow) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    if (glow) {
        cairo_pattern_t *gp = cairo_pattern_create_radial(w * 0.5, h * 0.52, 8, w * 0.5, h * 0.52, w * 0.44);
        cairo_pattern_add_color_stop_rgba(gp, 0.0, 0.14, 0.55, 0.98, 0.24);
        cairo_pattern_add_color_stop_rgba(gp, 0.55, 0.08, 0.32, 0.78, 0.08);
        cairo_pattern_add_color_stop_rgba(gp, 1.0, 0.0, 0.0, 0.0, 0.0);
        cairo_set_source(cr, gp);
        cairo_paint(cr);
        cairo_pattern_destroy(gp);
    }

    PangoLayout *lay = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_from_string(font_desc);
    pango_layout_set_font_description(lay, fd);
    pango_layout_set_text(lay, text, -1);

    int tw = 0, th = 0;
    pango_layout_get_pixel_size(lay, &tw, &th);
    double ox = (w - tw) * 0.5;
    double oy = (h - th) * 0.5;

    if (glow) {
        cairo_set_source_rgba(cr, 0.22, 0.74, 0.97, 0.28);
        for (int dx = -2; dx <= 2; dx += 2) {
            for (int dy = -2; dy <= 2; dy += 2) {
                cairo_move_to(cr, ox + dx, oy + dy);
                pango_cairo_show_layout(cr, lay);
            }
        }
    }

    cairo_set_source_rgba(cr, r, g, b, a);
    cairo_move_to(cr, ox, oy);
    pango_cairo_show_layout(cr, lay);

    pango_font_description_free(fd);
    g_object_unref(lay);
    cairo_destroy(cr);
    cairo_surface_write_to_png(s, out_path);
    cairo_surface_destroy(s);
}

static void render_powered_by(const char *out_path) {
    int w = 420, h = 64;
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    PangoLayout *l1 = pango_cairo_create_layout(cr);
    PangoFontDescription *f1 = pango_font_description_from_string("Sans 13");
    pango_layout_set_font_description(l1, f1);
    pango_layout_set_text(l1, "Powered by ", -1);

    PangoLayout *l2 = pango_cairo_create_layout(cr);
    PangoFontDescription *f2 = pango_font_description_from_string("Sans Bold 14");
    pango_layout_set_font_description(l2, f2);
    pango_layout_set_text(l2, "Debian", -1);

    int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
    pango_layout_get_pixel_size(l1, &w1, &h1);
    pango_layout_get_pixel_size(l2, &w2, &h2);
    double x0 = (w - (w1 + w2)) * 0.5;

    cairo_set_source_rgba(cr, 0.72, 0.78, 0.86, 0.72);
    cairo_move_to(cr, x0, (h - h1) * 0.5 + 1.0);
    pango_cairo_show_layout(cr, l1);

    cairo_set_source_rgba(cr, 0.94, 0.97, 1.0, 0.94);
    cairo_move_to(cr, x0 + w1, (h - h2) * 0.5);
    pango_cairo_show_layout(cr, l2);

    pango_font_description_free(f1);
    pango_font_description_free(f2);
    g_object_unref(l1);
    g_object_unref(l2);
    cairo_destroy(cr);
    cairo_surface_write_to_png(s, out_path);
    cairo_surface_destroy(s);
}

static void render_bar_frames(const char *out_dir) {
    int w = 320, h = 26;
    double tx = 20.0, ty = 10.0, tw = 280.0, th = 6.0;
    const int N = 48;

    for (int i = 0; i < N; i++) {
        double t = (double)i / (double)N;
        double ease = 0.5 - 0.5 * cos(t * 2.0 * M_PI);
        double pill_w = 56.0 + 96.0 * sin(t * M_PI);
        double pos = -pill_w + (tw + pill_w) * (t * 0.85 + 0.15 * ease);

        cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
        cairo_t *cr = cairo_create(s);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

        /* Subtle dark track */
        rrect(cr, tx, ty, tw, th, 3.0);
        cairo_set_source_rgba(cr, 0.16, 0.22, 0.34, 0.78);
        cairo_fill(cr);

        double bx1 = tx + pos;
        double bx2 = bx1 + pill_w;
        double cx1 = bx1 < tx ? tx : bx1;
        double cx2 = bx2 > (tx + tw) ? (tx + tw) : bx2;
        if (cx2 > cx1 + 1.0) {
            /* Outer neon cyan-blue glow */
            cairo_save(cr);
            rrect(cr, cx1 - 4.0, ty - 5.0, (cx2 - cx1) + 8.0, th + 10.0, 8.0);
            cairo_pattern_t *gg = cairo_pattern_create_linear(cx1, 0, cx2, 0);
            cairo_pattern_add_color_stop_rgba(gg, 0.0, 0.05, 0.65, 0.91, 0.08);
            cairo_pattern_add_color_stop_rgba(gg, 0.5, 0.22, 0.82, 0.99, 0.36);
            cairo_pattern_add_color_stop_rgba(gg, 1.0, 0.38, 0.65, 0.98, 0.08);
            cairo_set_source(cr, gg);
            cairo_fill(cr);
            cairo_pattern_destroy(gg);
            cairo_restore(cr);

            /* Crisp inner sliding neon pill */
            cairo_save(cr);
            rrect(cr, tx, ty, tw, th, 3.0);
            cairo_clip(cr);
            rrect(cr, bx1, ty, pill_w, th, 3.0);
            cairo_pattern_t *pg = cairo_pattern_create_linear(bx1, 0, bx2, 0);
            cairo_pattern_add_color_stop_rgba(pg, 0.0, 0.02, 0.52, 0.84, 0.95);
            cairo_pattern_add_color_stop_rgba(pg, 0.55, 0.22, 0.86, 0.99, 1.0);
            cairo_pattern_add_color_stop_rgba(pg, 1.0, 0.60, 0.93, 1.0, 1.0);
            cairo_set_source(cr, pg);
            cairo_fill(cr);
            cairo_pattern_destroy(pg);
            cairo_restore(cr);
        }

        char fp[512];
        snprintf(fp, sizeof(fp), "%s/bar-%02d.png", out_dir, i);
        cairo_destroy(cr);
        cairo_surface_write_to_png(s, fp);
        cairo_surface_destroy(s);
    }
}

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    const char *dir = argv[1];
    char p[512];

    snprintf(p, sizeof(p), "%s/logo.png", dir);
    render_text_png(p, 560, 120, "Hikmah OS", "Sans Bold 46", 1.0, 1.0, 1.0, 0.98, 1);

    snprintf(p, sizeof(p), "%s/powered.png", dir);
    render_powered_by(p);

    snprintf(p, sizeof(p), "%s/msg-shutdown.png", dir);
    render_text_png(p, 320, 40, "Shutting down...", "Sans 12", 0.72, 0.80, 0.90, 0.82, 0);

    snprintf(p, sizeof(p), "%s/msg-reboot.png", dir);
    render_text_png(p, 320, 40, "Restarting...", "Sans 12", 0.72, 0.80, 0.90, 0.82, 0);

    render_bar_frames(dir);
    return 0;
}
