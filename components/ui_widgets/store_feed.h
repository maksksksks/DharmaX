#pragma once

#include "card_feed.h"
#include "svc_store.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Лента карточек, привязанная к одному из колец svc_store (уведомления, события
 * календаря, новости). Заменяет три одинаковых куска логики экранов.
 *
 * create:  строит card_feed в parent, подписывается на EVT_STORE_*, затем порциями
 *          наполняет ленту из хранилища (подписка раньше наполнения: событие,
 *          пришедшее во время create(), ждёт LVGL-мьютекс и применяется после;
 *          дубль карточки с тем же id заменяется).
 * destroy: снимает подписки (ждёт уже идущий обработчик) и удаляет ленту.
 *          Вызывать в destroy() экрана ДО удаления экрана.
 */
typedef struct store_feed_s *store_feed_t;

store_feed_t store_feed_create(lv_obj_t *parent, store_ring_t ring);
void store_feed_destroy(store_feed_t feed);

#ifdef __cplusplus
}
#endif
