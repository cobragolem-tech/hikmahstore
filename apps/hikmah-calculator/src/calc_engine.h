#ifndef HIKMAH_CALC_ENGINE_H
#define HIKMAH_CALC_ENGINE_H

#include <stdbool.h>
#include <stddef.h>

bool hc_eval_expression(const char *expr, bool use_rad, double *out_val, char *err_buf, size_t err_sz);
void hc_format_number(double val, char *out, size_t out_sz, bool with_commas);
bool hc_expression_has_operator_or_func(const char *expr);

typedef struct {
    const char *name;
    const char *symbol;
    double to_base;
} UnitDef;

typedef struct {
    const char *name;
    const UnitDef *units;
    int count;
    int default_from;
    int default_to;
    bool is_temp;
} UnitCategory;

int hc_unit_category_count(void);
const UnitCategory *hc_unit_get_category(int cat_idx);
double hc_unit_convert(int cat_idx, int from_idx, int to_idx, double val);

#endif
