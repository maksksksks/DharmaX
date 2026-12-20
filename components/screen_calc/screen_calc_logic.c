#include "screen_calc_logic.h"
#include "ui.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdbool.h>
#include <ctype.h>

static const char *TAG = "SCREEN_CALC";

#define EXPR_BUF_SIZE 48
static char s_expr[EXPR_BUF_SIZE] = "";

// =========================================================
// ВЫЧИСЛЕНИЕ ВЫРАЖЕНИЯ (+ - * / ^, без скобок, унарный минус)
// =========================================================
static int precedence(char op)
{
    switch (op) {
    case '^': return 3;
    case '*': case '/': return 2;
    case '+': case '-': return 1;
    default: return 0;
    }
}

static double apply_op(double a, double b, char op)
{
    switch (op) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': return (b != 0) ? a / b : NAN;
    case '^': return pow(a, b);
    }
    return 0;
}

static bool eval_expr(const char *expr, double *out)
{
    double vals[32]; int vtop = 0;
    char ops[32]; int otop = 0;
    const char *p = expr;
    bool expect_operand = true;

    while (*p) {
        if (*p == ' ') { p++; continue; }

        if ((*p >= '0' && *p <= '9') || *p == '.' || (expect_operand && *p == '-')) {
            char *end;
            double v = strtod(p, &end);
            if (end == p) return false;
            if (vtop >= 32) return false;
            vals[vtop++] = v;
            p = end;
            expect_operand = false;
            continue;
        }

        if (*p == '+' || *p == '-' || *p == '*' || *p == '/' || *p == '^') {
            char op = *p;
            while (otop > 0 && precedence(ops[otop - 1]) >= precedence(op)) {
                if (vtop < 2) return false;
                double b = vals[--vtop], a = vals[--vtop];
                vals[vtop++] = apply_op(a, b, ops[--otop]);
            }
            if (otop >= 32) return false;
            ops[otop++] = op;
            p++;
            expect_operand = true;
            continue;
        }

        return false; // неизвестный символ
    }

    while (otop > 0) {
        if (vtop < 2) return false;
        double b = vals[--vtop], a = vals[--vtop];
        vals[vtop++] = apply_op(a, b, ops[--otop]);
    }

    if (vtop != 1) return false;
    *out = vals[0];
    return isfinite(*out);
}

static void format_number(double v, char *buf, size_t buf_sz)
{
    if (v == (long long)v && fabs(v) < 1e15) {
        snprintf(buf, buf_sz, "%lld", (long long)v);
    } else {
        snprintf(buf, buf_sz, "%.6g", v);
    }
}

// =========================================================
// ОТОБРАЖЕНИЕ
// =========================================================
// Подгонка выражения по ширине (ТЗ п. 3.8): сначала шрифт 44, если не влезает - 34,
// если и так не влезает - обрезаем слева (в выражении важен его конец).
#define EXPR_MAX_W (280 - 2 * 6)

static int32_t text_width(const char *s, const lv_font_t *font)
{
    int32_t w = 0;
    for (; *s; s++) w += lv_font_get_glyph_width(font, (uint8_t)*s, 0);
    return w;
}

static void show_expression(const char *expr)
{
    const lv_font_t *font = &lv_font_montserrat_44;
    if (text_width(expr, font) > EXPR_MAX_W) font = &lv_font_montserrat_34;
    while (*expr && text_width(expr, font) > EXPR_MAX_W) expr++;     // срезаем слева, пока не влезет
    lv_obj_set_style_text_font(ui_Label19, font, LV_PART_MAIN);
    lv_label_set_text(ui_Label19, expr);
}

static void refresh_display(void)
{
    show_expression(s_expr[0] ? s_expr : "0");

    double result;
    if (s_expr[0] && eval_expr(s_expr, &result)) {
        char buf[32];
        format_number(result, buf, sizeof(buf));
        lv_label_set_text(ui_Label20, buf);
    } else {
        lv_label_set_text(ui_Label20, "");
    }
}

static void append_str(const char *s)
{
    size_t len = strlen(s_expr);
    size_t add_len = strlen(s);
    if (len + add_len >= EXPR_BUF_SIZE - 1) return;
    strcat(s_expr, s);
    refresh_display();
}

static void do_backspace(void)
{
    size_t len = strlen(s_expr);
    if (len > 0) s_expr[len - 1] = '\0';
    refresh_display();
}

static void do_toggle_sign(void)
{
    size_t len = strlen(s_expr);
    if (len == 0) return;

    // Находим начало последнего числа (идём назад, пока цифры/точка)
    size_t num_start = len;
    while (num_start > 0 && (isdigit((unsigned char)s_expr[num_start - 1]) || s_expr[num_start - 1] == '.')) {
        num_start--;
    }
    if (num_start == len) return; // числа нет - нечего инвертировать

    bool has_unary_minus = (num_start > 0 && s_expr[num_start - 1] == '-' &&
                            (num_start == 1 || strchr("+-*/^", s_expr[num_start - 2]) != NULL));

    if (has_unary_minus) {
        // убираем минус
        memmove(&s_expr[num_start - 1], &s_expr[num_start], len - num_start + 1);
    } else {
        // вставляем минус перед числом
        if (len + 1 >= EXPR_BUF_SIZE - 1) return;
        memmove(&s_expr[num_start + 1], &s_expr[num_start], len - num_start + 1);
        s_expr[num_start] = '-';
    }
    refresh_display();
}

static void do_equals(void)
{
    double result;
    if (eval_expr(s_expr, &result)) {
        char buf[32];
        format_number(result, buf, sizeof(buf));
        strncpy(s_expr, buf, EXPR_BUF_SIZE - 1);
        s_expr[EXPR_BUF_SIZE - 1] = '\0';
    }
    refresh_display();
}

static void do_sqrt(void)
{
    double result;
    if (!eval_expr(s_expr, &result) || result < 0) {
        lv_label_set_text(ui_Label20, "Error");
        return;
    }
    double sq = sqrt(result);
    char buf[32];
    format_number(sq, buf, sizeof(buf));
    strncpy(s_expr, buf, EXPR_BUF_SIZE - 1);
    s_expr[EXPR_BUF_SIZE - 1] = '\0';
    refresh_display();
}

// =========================================================
// ОБРАБОТЧИК КНОПОК
// =========================================================
static void btn_cb(lv_event_t *e)
{
    const char *action = (const char *)lv_event_get_user_data(e);
    if (strcmp(action, "del") == 0) do_backspace();
    else if (strcmp(action, "=") == 0) do_equals();
    else if (strcmp(action, "sqrt") == 0) do_sqrt();
    else if (strcmp(action, "+/-") == 0) do_toggle_sign();
    else append_str(action);
}

static void logic_init(void)
{
    UI_APPLY_SCREEN_BG(ui_ScreenCalc);
    lv_obj_set_style_text_color(ui_Label19, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_color(ui_Label20, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    ui_ScreenCalc_build_keys(btn_cb);     // 20 кнопок по таблице, один общий колбэк

    s_expr[0] = '\0';
    refresh_display();

    ESP_LOGI(TAG, "Calculator screen logic initialized");
}

static void logic_deinit(void)
{
    // ничего своего: ни подписок, ни таймеров; ui_ScreenCalc_screen_destroy() обнулит ui_*
}

lv_obj_t *screen_calc_create(void)
{
    ui_ScreenCalc_screen_init();
    logic_init();
    return ui_ScreenCalc;
}

void screen_calc_destroy(lv_obj_t *scr)
{
    (void)scr;                        // экран - синглтон, его указатель лежит в ui_ScreenCalc
    logic_deinit();                   // 1) подписки  2) таймеры  3) указатели на виджеты
    ui_ScreenCalc_screen_destroy();     // lv_obj_del + обнуление глобальных ui_*
}
