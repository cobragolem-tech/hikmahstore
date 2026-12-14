#define _GNU_SOURCE
#include "calc_engine.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef M_E
#define M_E  2.71828182845904523536
#endif

typedef struct {
    const char *p;
    bool use_rad;
    bool error;
    char err_msg[64];
} Parser;

static void skip_ws(Parser *ps) {
    while (*ps->p == ' ' || *ps->p == '\t' || *ps->p == ',') ps->p++;
}

static bool match_str(Parser *ps, const char *s) {
    size_t n = strlen(s);
    if (strncmp(ps->p, s, n) == 0) { ps->p += n; return true; }
    return false;
}

static bool peek_str(const Parser *ps, const char *s) {
    return strncmp(ps->p, s, strlen(s)) == 0;
}

static void set_err(Parser *ps, const char *msg) {
    if (!ps->error) { ps->error = true; snprintf(ps->err_msg, sizeof(ps->err_msg), "%s", msg); }
}

static double parse_expr(Parser *ps);
static double parse_term(Parser *ps);
static double parse_power(Parser *ps);
static double parse_unary(Parser *ps);
static double parse_postfix(Parser *ps);
static double parse_primary(Parser *ps);

static bool starts_implicit_mul(const Parser *ps) {
    const char *s = ps->p;
    while (*s == ' ' || *s == '\t') s++;
    return (*s == '(' || isalpha((unsigned char)*s) ||
            strncmp(s, "\xCF\x80", 2) == 0 || strncmp(s, "\xE2\x88\x9A", 3) == 0);
}

static bool parse_term_with_pct_flag(Parser *ps, double *out_val, bool *was_simple_pct) {
    *was_simple_pct = false;
    skip_ws(ps);
    const char *save = ps->p;
    if (isdigit((unsigned char)*ps->p) || *ps->p == '.') {
        char *endp = NULL;
        double v = strtod(ps->p, &endp);
        if (endp && endp > ps->p) {
            const char *q = endp;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '%') {
                q++;
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '\0' || *q == '+' || *q == '-' || *q == ')' || strncmp(q, "\xE2\x88\x92", 3) == 0) {
                    ps->p = q; *out_val = v; *was_simple_pct = true; return true;
                }
            }
        }
    }
    ps->p = save;
    *out_val = parse_term(ps);
    return !ps->error;
}

static double parse_expr(Parser *ps) {
    double val = parse_term(ps);
    while (!ps->error) {
        skip_ws(ps);
        bool is_add = false;
        if (*ps->p == '+') { ps->p++; is_add = true; }
        else if (*ps->p == '-') { ps->p++; }
        else if (match_str(ps, "\xE2\x88\x92")) {}
        else break;

        double rhs = 0.0;
        bool is_pct = false;
        parse_term_with_pct_flag(ps, &rhs, &is_pct);
        if (ps->error) return 0.0;
        if (is_pct) rhs = val * (rhs / 100.0);
        val = is_add ? (val + rhs) : (val - rhs);
    }
    return val;
}

static double parse_term(Parser *ps) {
    double val = parse_power(ps);
    while (!ps->error) {
        skip_ws(ps);
        if (*ps->p == '*' || match_str(ps, "\xC3\x97")) {
            if (*ps->p == '*') ps->p++;
            val *= parse_power(ps);
        } else if (*ps->p == '/' || match_str(ps, "\xC3\xB7")) {
            if (*ps->p == '/') ps->p++;
            double rhs = parse_power(ps);
            if (fabs(rhs) < 1e-300) { set_err(ps, "Can't divide by 0"); return 0.0; }
            val /= rhs;
        } else if (starts_implicit_mul(ps)) {
            val *= parse_power(ps);
        } else break;
    }
    return val;
}

static double parse_power(Parser *ps) {
    double base = parse_unary(ps);
    skip_ws(ps);
    if (!ps->error && *ps->p == '^') {
        ps->p++;
        double ex = parse_power(ps);
        if (ps->error) return 0.0;
        double res = pow(base, ex);
        if (isnan(res) || isinf(res)) { set_err(ps, "Math error"); return 0.0; }
        return res;
    }
    return base;
}

static double parse_unary(Parser *ps) {
    skip_ws(ps);
    if (*ps->p == '+') { ps->p++; return parse_unary(ps); }
    if (*ps->p == '-' || match_str(ps, "\xE2\x88\x92")) {
        if (*ps->p == '-') ps->p++;
        return -parse_unary(ps);
    }
    if (match_str(ps, "\xE2\x88\x9A")) {
        double v = parse_unary(ps);
        if (v < 0.0) { set_err(ps, "Invalid input"); return 0.0; }
        return sqrt(v);
    }
    return parse_postfix(ps);
}

static double parse_postfix(Parser *ps) {
    double val = parse_primary(ps);
    while (!ps->error) {
        skip_ws(ps);
        if (*ps->p == '%') { ps->p++; val /= 100.0; }
        else if (*ps->p == '!') {
            ps->p++;
            if (val < 0.0 || val > 170.0 || fabs(val - floor(val)) > 1e-9) { set_err(ps, "Invalid factorial"); return 0.0; }
            double f = 1.0;
            for (int i = 2; i <= (int)(val + 0.5); i++) f *= (double)i;
            val = f;
        } else if (match_str(ps, "\xC2\xB2")) { val = val * val; }
        else break;
    }
    return val;
}

static double apply_func(Parser *ps, const char *fn, double arg) {
    double ang = ps->use_rad ? arg : (arg * M_PI / 180.0);
    double r = 0.0;
    if (strcmp(fn, "sin") == 0) { r = sin(ang); if (fabs(r) < 1e-14) r = 0.0; }
    else if (strcmp(fn, "cos") == 0) { r = cos(ang); if (fabs(r) < 1e-14) r = 0.0; }
    else if (strcmp(fn, "tan") == 0) {
        if (fabs(cos(ang)) < 1e-14) { set_err(ps, "Domain error"); return 0.0; }
        r = tan(ang); if (fabs(r) < 1e-14) r = 0.0;
    } else if (strcmp(fn, "asin") == 0 || strcmp(fn, "sin\xE2\x81\xBB\xC2\xB9") == 0) {
        if (arg < -1.0 || arg > 1.0) { set_err(ps, "Domain error"); return 0.0; }
        r = asin(arg); if (!ps->use_rad) r = r * 180.0 / M_PI;
    } else if (strcmp(fn, "acos") == 0 || strcmp(fn, "cos\xE2\x81\xBB\xC2\xB9") == 0) {
        if (arg < -1.0 || arg > 1.0) { set_err(ps, "Domain error"); return 0.0; }
        r = acos(arg); if (!ps->use_rad) r = r * 180.0 / M_PI;
    } else if (strcmp(fn, "atan") == 0 || strcmp(fn, "tan\xE2\x81\xBB\xC2\xB9") == 0) {
        r = atan(arg); if (!ps->use_rad) r = r * 180.0 / M_PI;
    } else if (strcmp(fn, "ln") == 0) {
        if (arg <= 0.0) { set_err(ps, "Domain error"); return 0.0; }
        r = log(arg);
    } else if (strcmp(fn, "log") == 0) {
        if (arg <= 0.0) { set_err(ps, "Domain error"); return 0.0; }
        r = log10(arg);
    } else if (strcmp(fn, "sqrt") == 0) {
        if (arg < 0.0) { set_err(ps, "Invalid input"); return 0.0; }
        r = sqrt(arg);
    } else if (strcmp(fn, "abs") == 0) { r = fabs(arg); }
    else if (strcmp(fn, "exp") == 0)   { r = exp(arg); }
    else if (strcmp(fn, "sinh") == 0)  { r = sinh(arg); }
    else if (strcmp(fn, "cosh") == 0)  { r = cosh(arg); }
    else if (strcmp(fn, "tanh") == 0)  { r = tanh(arg); }
    else { set_err(ps, "Unknown function"); return 0.0; }

    if (isnan(r) || isinf(r)) { set_err(ps, "Math error"); return 0.0; }
    return r;
}

static double parse_primary(Parser *ps) {
    skip_ws(ps);
    if (*ps->p == '(') {
        ps->p++;
        double v = parse_expr(ps);
        skip_ws(ps);
        if (*ps->p == ')') ps->p++;
        return v;
    }
    if (match_str(ps, "\xCF\x80")) return M_PI;
    if (strncmp(ps->p, "pi", 2) == 0 && !isalpha((unsigned char)ps->p[2])) { ps->p += 2; return M_PI; }
    if (*ps->p == 'e' && !isalpha((unsigned char)ps->p[1])) { ps->p++; return M_E; }

    const char *funcs[] = {
        "sin\xE2\x81\xBB\xC2\xB9", "cos\xE2\x81\xBB\xC2\xB9", "tan\xE2\x81\xBB\xC2\xB9",
        "asin", "acos", "atan", "sinh", "cosh", "tanh",
        "sin", "cos", "tan", "sqrt", "log", "ln", "abs", "exp", NULL
    };
    for (int i = 0; funcs[i] != NULL; i++) {
        if (peek_str(ps, funcs[i])) {
            size_t flen = strlen(funcs[i]);
            if (!isalpha((unsigned char)ps->p[flen])) {
                ps->p += flen;
                skip_ws(ps);
                double arg = 0.0;
                if (*ps->p == '(') {
                    ps->p++; arg = parse_expr(ps); skip_ws(ps);
                    if (*ps->p == ')') ps->p++;
                } else {
                    arg = parse_unary(ps);
                }
                if (ps->error) return 0.0;
                return apply_func(ps, funcs[i], arg);
            }
        }
    }

    if (isdigit((unsigned char)*ps->p) || *ps->p == '.') {
        char nbuf[64];
        size_t ni = 0;
        bool has_dot = false;
        while ((isdigit((unsigned char)*ps->p) || (*ps->p == '.' && !has_dot) || *ps->p == ',') && ni < sizeof(nbuf) - 1) {
            if (*ps->p == ',') { ps->p++; continue; }
            if (*ps->p == '.') has_dot = true;
            nbuf[ni++] = *ps->p++;
        }
        if ((*ps->p == 'E') && (ps->p[1] == '+' || ps->p[1] == '-' || isdigit((unsigned char)ps->p[1])) && ni < sizeof(nbuf) - 4) {
            nbuf[ni++] = *ps->p++;
            if (*ps->p == '+' || *ps->p == '-') nbuf[ni++] = *ps->p++;
            while (isdigit((unsigned char)*ps->p) && ni < sizeof(nbuf) - 1) nbuf[ni++] = *ps->p++;
        }
        nbuf[ni] = '\0';
        if (ni == 0 || (ni == 1 && nbuf[0] == '.')) { set_err(ps, "Syntax error"); return 0.0; }
        char *endp = NULL;
        double v = strtod(nbuf, &endp);
        if (!endp || *endp != '\0' || isnan(v) || isinf(v)) { set_err(ps, "Overflow"); return 0.0; }
        return v;
    }

    set_err(ps, "Syntax error");
    return 0.0;
}

bool hc_eval_expression(const char *expr, bool use_rad, double *out_val, char *err_buf, size_t err_sz) {
    if (err_buf && err_sz > 0) err_buf[0] = '\0';
    if (!expr || !expr[0]) return false;
    Parser ps;
    memset(&ps, 0, sizeof(ps));
    ps.p = expr;
    ps.use_rad = use_rad;
    double v = parse_expr(&ps);
    skip_ws(&ps);
    if (!ps.error && *ps.p != '\0') set_err(&ps, "Format error");
    if (ps.error || isnan(v) || isinf(v)) {
        if (err_buf && err_sz > 0) snprintf(err_buf, err_sz, "%s", ps.err_msg[0] ? ps.err_msg : "Format error");
        return false;
    }
    if (fabs(v) < 1e-15) v = 0.0;
    if (out_val) *out_val = v;
    return true;
}

bool hc_expression_has_operator_or_func(const char *expr) {
    if (!expr || !expr[0]) return false;
    for (const char *p = expr; *p; p++) {
        unsigned char ch = (unsigned char)*p;
        if (ch == '+' || ch == '*' || ch == '/' || ch == '^' || ch == '%' || ch == '(' || ch == '!' || isalpha(ch)) return true;
        if (ch == '-' && p != expr) return true;
        if (ch >= 0x80) return true;
    }
    return false;
}

void hc_format_number(double val, char *out, size_t out_sz, bool with_commas) {
    if (!out || out_sz == 0) return;
    if (isnan(val) || isinf(val)) { snprintf(out, out_sz, "Error"); return; }
    if (fabs(val) < 1e-15) val = 0.0;
    double av = fabs(val);
    if (av != 0.0 && (av >= 1e12 || av < 1e-8)) {
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "%.8E", val);
        char *ep = strchr(tmp, 'E');
        if (ep) {
            char *p = ep - 1;
            while (p > tmp && *p == '0') p--;
            if (*p == '.') p--;
            memmove(p + 1, ep, strlen(ep) + 1);
        }
        snprintf(out, out_sz, "%s", tmp);
        return;
    }
    char raw[96];
    snprintf(raw, sizeof(raw), "%.10f", val);
    char *dot = strchr(raw, '.');
    if (dot) {
        char *end = raw + strlen(raw) - 1;
        while (end > dot && *end == '0') *end-- = '\0';
        if (end == dot) *dot = '\0';
    }
    if (strcmp(raw, "-0") == 0) strcpy(raw, "0");
    if (!with_commas) { snprintf(out, out_sz, "%s", raw); return; }

    bool neg = (raw[0] == '-');
    const char *int_start = neg ? (raw + 1) : raw;
    const char *frac = strchr(int_start, '.');
    size_t int_len = frac ? (size_t)(frac - int_start) : strlen(int_start);
    char res[128];
    size_t ri = 0;
    if (neg && ri < sizeof(res) - 1) res[ri++] = '-';
    for (size_t i = 0; i < int_len && ri < sizeof(res) - 2; i++) {
        if (i > 0 && ((int_len - i) % 3 == 0)) res[ri++] = ',';
        res[ri++] = int_start[i];
    }
    if (frac) {
        for (const char *q = frac; *q && ri < sizeof(res) - 1; q++) res[ri++] = *q;
    }
    res[ri] = '\0';
    snprintf(out, out_sz, "%s", res);
}

/* ==================== UNIT CONVERTER ENGINE ==================== */
static const UnitDef U_AREA[] = {
    { "Acres",              "ac",         4046.8564224 },
    { "Ares",               "a",          100.0 },
    { "Hectares",           "ha",         10000.0 },
    { "Square centimetres", "cm\xC2\xB2", 0.0001 },
    { "Square feet",        "ft\xC2\xB2", 0.09290304 },
    { "Square inches",      "in\xC2\xB2", 0.00064516 },
    { "Square metres",      "m\xC2\xB2",  1.0 },
    { "Square kilometres",  "km\xC2\xB2", 1000000.0 },
};
static const UnitDef U_LENGTH[] = {
    { "Millimetres", "mm", 0.001 }, { "Centimetres", "cm", 0.01 },
    { "Metres",      "m",  1.0 },   { "Kilometres",  "km", 1000.0 },
    { "Inches",      "in", 0.0254 },{ "Feet",        "ft", 0.3048 },
    { "Yards",       "yd", 0.9144 },{ "Miles",       "mi", 1609.344 },
};
static const UnitDef U_TEMP[] = {
    { "Celsius", "\xC2\xB0""C", 1.0 }, { "Fahrenheit", "\xC2\xB0""F", 1.0 }, { "Kelvin", "K", 1.0 },
};
static const UnitDef U_VOLUME[] = {
    { "Millilitres", "ml", 0.001 }, { "Litres", "l", 1.0 },
    { "Cubic centimetres", "cm\xC2\xB3", 0.001 }, { "Cubic metres", "m\xC2\xB3", 1000.0 },
    { "Gallons (US)", "gal", 3.785411784 }, { "Gallons (UK)", "gal UK", 4.54609 },
    { "Fluid ounces (US)", "fl oz", 0.0295735295625 },
};
static const UnitDef U_MASS[] = {
    { "Milligrams", "mg", 0.000001 }, { "Grams", "g", 0.001 },
    { "Kilograms",  "kg", 1.0 },      { "Tonnes", "t", 1000.0 },
    { "Ounces",     "oz", 0.028349523125 }, { "Pounds", "lb", 0.45359237 },
};
static const UnitDef U_DATA[] = {
    { "Bits", "b", 0.125 }, { "Bytes", "B", 1.0 }, { "Kilobytes", "KB", 1024.0 },
    { "Megabytes", "MB", 1048576.0 }, { "Gigabytes", "GB", 1073741824.0 }, { "Terabytes", "TB", 1099511627776.0 },
};
static const UnitDef U_SPEED[] = {
    { "Metres/second", "m/s", 1.0 }, { "Kilometres/hour", "km/h", 1.0 / 3.6 },
    { "Miles/hour", "mph", 0.44704 }, { "Knots", "kn", 1852.0 / 3600.0 },
};
static const UnitDef U_TIME[] = {
    { "Milliseconds", "ms", 0.001 }, { "Seconds", "s", 1.0 }, { "Minutes", "min", 60.0 },
    { "Hours", "h", 3600.0 }, { "Days", "d", 86400.0 }, { "Weeks", "wk", 604800.0 },
};

static const UnitCategory U_CATS[] = {
    { "Area",        U_AREA,   8, 0, 6, false },
    { "Length",      U_LENGTH, 8, 2, 1, false },
    { "Temperature", U_TEMP,   3, 0, 1, true  },
    { "Volume",      U_VOLUME, 7, 1, 0, false },
    { "Mass",        U_MASS,   6, 2, 1, false },
    { "Data",        U_DATA,   6, 4, 3, false },
    { "Speed",       U_SPEED,  4, 1, 0, false },
    { "Time",        U_TIME,   6, 3, 2, false },
};

int hc_unit_category_count(void) { return (int)(sizeof(U_CATS) / sizeof(U_CATS[0])); }

const UnitCategory *hc_unit_get_category(int cat_idx) {
    if (cat_idx < 0 || cat_idx >= hc_unit_category_count()) return &U_CATS[0];
    return &U_CATS[cat_idx];
}

double hc_unit_convert(int cat_idx, int from_idx, int to_idx, double val) {
    const UnitCategory *cat = hc_unit_get_category(cat_idx);
    if (from_idx < 0 || from_idx >= cat->count || to_idx < 0 || to_idx >= cat->count) return val;
    if (from_idx == to_idx) return val;
    if (cat->is_temp) {
        double c = val;
        if (from_idx == 1) c = (val - 32.0) * 5.0 / 9.0;
        else if (from_idx == 2) c = val - 273.15;
        if (to_idx == 0) return c;
        if (to_idx == 1) return (c * 9.0 / 5.0) + 32.0;
        return c + 273.15;
    }
    return (val * cat->units[from_idx].to_base) / cat->units[to_idx].to_base;
}
