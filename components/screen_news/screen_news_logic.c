#include "screen_news_logic.h"
#include "ui.h"
#include "store_feed.h"
#include "esp_log.h"

static const char *TAG = "SCREEN_NEWS";

// Все данные - в svc_store; экран только отображает их. Лента наполняется из
// хранилища в create() и подписана на EVT_STORE_* ровно пока экран жив.
static store_feed_t s_feed = NULL;

static void apply_theme(void)
{
    lv_obj_set_style_text_color(ui_Label16, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_y(ui_Label16, -210); // поднимаем заголовок, освобождая место под ленту
}

static void logic_init(void)
{
    apply_theme();
    s_feed = store_feed_create(ui_ScreenNews, STORE_RING_NEWS);
    ESP_LOGI(TAG, "screen created");
}

static void logic_deinit(void)
{
    store_feed_destroy(s_feed);   // 1) подписки  2) карточки и их таймеры
    s_feed = NULL;
}

lv_obj_t *screen_news_create(void)
{
    ui_ScreenNews_screen_init();
    logic_init();
    return ui_ScreenNews;
}

void screen_news_destroy(lv_obj_t *scr)
{
    (void)scr;
    logic_deinit();
    ui_ScreenNews_screen_destroy();   // lv_obj_del + обнуление глобальных ui_*
}
