#pragma once
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// Общий виджет "лента карточек со свайпом для удаления" - вынесен из
// старой логики экрана уведомлений, чтобы им могли пользоваться
// notifications / events / news без копирования кода.

typedef struct card_feed_s *card_feed_t;

// Создаёт вертикальный скроллируемый список карточек внутри parent
// (например, вкладки TabView или самого экрана).
// auto_delete_ms - через сколько мс карточка исчезнет сама (0 = никогда).
card_feed_t card_feed_create(lv_obj_t *parent, uint32_t auto_delete_ms);

typedef struct {
    const char *id;           // уникальный id карточки (для точечного удаления), может быть ""
    const char *grp;          // группа (для массового удаления), может быть ""
    const char *header_left;  // напр. имя приложения/отправителя
    const char *header_right; // напр. время "HH:MM"
    const char *title;        // необязательно, если "" - строка не показывается
    const char *body;         // основной текст карточки
} card_feed_item_t;

void card_feed_add(card_feed_t feed, const card_feed_item_t *item);

// Массовое наполнение при create() экрана: без анимации прокрутки на каждую карточку.
// После цикла вызвать card_feed_scroll_to_end().
void card_feed_add_quiet(card_feed_t feed, const card_feed_item_t *item);
void card_feed_scroll_to_end(card_feed_t feed);

// Хук: пользователь смахнул карточку. Нужен, чтобы убрать её и из svc_store.
typedef void (*card_feed_remove_cb_t)(const char *id, void *ctx);
void card_feed_set_on_remove(card_feed_t feed, card_feed_remove_cb_t cb, void *ctx);
void card_feed_remove_by_id(card_feed_t feed, const char *id);
void card_feed_remove_by_group(card_feed_t feed, const char *grp);
void card_feed_clear(card_feed_t feed);

// Доступ к контейнеру-списку, если вызывающему коду нужно вручную
// задать ему размер/позицию (напр. лента занимает не весь экран, а
// только часть под заголовком).
lv_obj_t *card_feed_get_container(card_feed_t feed);

// Полное удаление ленты: карточки, их таймеры и сам контейнер. Вызывать в destroy()
// экрана ДО удаления экрана.
void card_feed_destroy(card_feed_t feed);

#ifdef __cplusplus
} /*extern "C"*/
#endif
