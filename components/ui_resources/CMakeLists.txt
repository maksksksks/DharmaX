idf_component_register(
    SRCS "fonts/lv_font_montserrat_14_cyrillic.c"
         "fonts/lv_font_montserrat_72_digits.c"
         "fonts/lv_font_montserrat_56_digits.c"
         "fonts/lv_font_montserrat_26_cyrillic.c"
         "fonts/lv_font_montserrat_20_cyrillic.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
)