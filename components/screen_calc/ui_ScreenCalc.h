// Каркас - SquareLine Studio 1.6.1; клавиатура (ТЗ п. 3.8) строится таблицей в ui_ScreenCalc.c

#ifndef UI_SCREENCALC_H
#define UI_SCREENCALC_H

#ifdef __cplusplus
extern "C" {
#endif

// SCREEN: ui_ScreenCalc
extern void ui_ScreenCalc_screen_init(void);
extern void ui_ScreenCalc_screen_destroy(void);
extern void ui_event_ScreenCalc(lv_event_t * e);
extern lv_obj_t * ui_ScreenCalc;
extern lv_obj_t * ui_Container1;
extern lv_obj_t * ui_Label19;      // выражение
extern lv_obj_t * ui_Label20;      // результат
extern lv_obj_t * ui_Container2;   // клавиатура

// Строит 20 кнопок (5 x 4) по таблице; cb получает в user_data код кнопки (const char *)
void ui_ScreenCalc_build_keys(lv_event_cb_t cb);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
