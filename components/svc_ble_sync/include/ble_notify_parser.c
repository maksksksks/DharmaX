#include "ble_notify_parser.h"

#include <math.h>
#include <string.h>

#include "app_events.h"
#include "svc_store.h"
#include "cJSON.h"
#include "esp_event.h"
#include "esp_log.h"
#include "svc_vibro.h"

static const char *TAG = "BLE_PARSE";

#define POST_TIMEOUT pdMS_TO_TICKS(100)

// ==========================================
// Хелперы
// ==========================================

static void copy_str(cJSON *obj, const char *key, char *dst, size_t dst_size) {
    cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(it) && it->valuestring != NULL) {
        // Копируем не больше dst_size-1 байт, но не обрываем многобайтовый символ UTF-8: иначе последняя
        // кириллическая буква превращалась в мусор.
        size_t n = strlen(it->valuestring);
        if (n > dst_size - 1) {
            n = dst_size - 1;
            while (n > 0 && ((unsigned char)it->valuestring[n] & 0xC0) == 0x80) n--;   // n - начало символа, который не влез
        }
        memcpy(dst, it->valuestring, n);
        dst[n] = '\0';
    }
}

#define COPY_STR(obj, key, field) copy_str(obj, key, field, sizeof(field))

static bool get_int(cJSON *obj, const char *key, int *out) {
    cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsNumber(it)) {
        *out = it->valueint;
        return true;
    }
    return false;
}

static void fill_notify_data(cJSON *data, notify_data *out) {
    memset(out, 0, sizeof(*out));
    COPY_STR(data, "id", out->id);
    COPY_STR(data, "app", out->app);
    COPY_STR(data, "title", out->title);
    COPY_STR(data, "txt", out->txt);
    COPY_STR(data, "grp", out->grp);
    int ts;
    if (get_int(data, "ts", &ts)) out->ts = ts;
}

// "sil":1 (или true) - пакет без вибрации
static bool is_silent(cJSON *data) {
    cJSON *it = cJSON_GetObjectItemCaseSensitive(data, "sil");
    if (cJSON_IsNumber(it)) return it->valueint != 0;
    if (cJSON_IsBool(it)) return cJSON_IsTrue(it);
    return false;
}

// Возвращает true, если id присутствует (без него удалять нечего)
static bool fill_del_data(cJSON *data, notify_del_data *out) {
    memset(out, 0, sizeof(*out));
    cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "id");
    if (!cJSON_IsString(id) || id->valuestring == NULL) return false;
    COPY_STR(data, "id", out->id);
    COPY_STR(data, "grp", out->grp);
    return true;
}

// ==========================================
// Обработчики пакетов
// ==========================================

static void handle_n_new(cJSON *data) {
    svc_vibro_send_event(VIBRATION_EVENT_DOUBLE_LONG, LEVEL_HIGH, DURATION_LONG);
    notify_data n;
    fill_notify_data(data, &n);
    ESP_LOGI(TAG, "Новое уведомление: [%s] %s - %s", n.app, n.title, n.txt);
    store_put_notification(&n);   // хранилище публикует EVT_STORE_NOTIFICATION_ADDED
}

static void handle_n_del(cJSON *data) {
    svc_vibro_send_event(VIBRATION_EVENT_DOUBLE_LONG, LEVEL_MEDIUM, DURATION_LONG);
    notify_del_data d;
    if (!fill_del_data(data, &d)) return;
    ESP_LOGI(TAG, "Удаление уведомления: %s", d.id);
    store_del_notification(d.id, d.grp);
}

static void handle_e_new(cJSON *data) {
    if (!is_silent(data)) {
        svc_vibro_send_event(VIBRATION_EVENT_SINGLE_SHORT, LEVEL_MEDIUM, DURATION_DEFAULT);
    }
    notify_data e;
    fill_notify_data(data, &e);
    ESP_LOGI(TAG, "Новое событие: [%s] %s - %s", e.app, e.title, e.txt);
    store_put_event(&e);
}

static void handle_e_del(cJSON *data) {
    notify_del_data d;
    if (!fill_del_data(data, &d)) return;
    store_del_event(d.id, d.grp);
}

static void handle_news_new(cJSON *data) {
    // Новости НЕ вибрируют никогда (ТЗ п. 1.2): не добавлять сюда svc_vibro_send_event.
    notify_data n;
    fill_notify_data(data, &n);
    ESP_LOGI(TAG, "Новость: [%s] %s", n.app, n.title);
    store_put_news(&n);
}

static void handle_media(cJSON *data) {
    media_data_t m;
    memset(&m, 0, sizeof(m));
    COPY_STR(data, "title", m.title);
    COPY_STR(data, "artist", m.artist);

    int v;
    if (get_int(data, "pos", &v)) m.position_sec = (uint32_t)v;
    if (get_int(data, "dur", &v)) m.duration_sec = (uint32_t)v;

    cJSON *playing = cJSON_GetObjectItemCaseSensitive(data, "playing");
    if (cJSON_IsBool(playing)) m.is_playing = cJSON_IsTrue(playing);

    store_set_media(&m);
}

static void handle_phone_status(cJSON *data) {
    phone_status_data_t p;
    memset(&p, 0, sizeof(p));
    p.signal_percent = -1;
    p.battery_percent = -1;

    int v;
    if (get_int(data, "signal", &v)) p.signal_percent = (int8_t)v;
    if (get_int(data, "battery", &v)) p.battery_percent = (int8_t)v;

    cJSON *charging = cJSON_GetObjectItemCaseSensitive(data, "charging");
    if (cJSON_IsBool(charging)) p.charging = cJSON_IsTrue(charging);

    COPY_STR(data, "carrier", p.carrier);

    store_set_phone_status(&p);
}

// ==========================================
// Погода (ТЗ п. 1.2 / 2.2)
// ==========================================

static bool get_double(cJSON *obj, const char *key, double *out) {
    cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsNumber(it)) {
        *out = it->valuedouble;
        return true;
    }
    return false;
}

// Число с округлением и зажатием в [lo, hi]. false - поля нет (или оно не число).
static bool get_clamped_int(cJSON *obj, const char *key, int lo, int hi, int *out) {
    double d;
    if (!get_double(obj, key, &d)) return false;
    if (d < lo) d = lo;
    if (d > hi) d = hi;
    *out = (int)lround(d);
    return true;
}

// Число с одним знаком после запятой: возвращает значение * 10, зажатое в [lo*10, hi*10].
static bool get_clamped_x10(cJSON *obj, const char *key, int lo, int hi, int *out_x10) {
    double d;
    if (!get_double(obj, key, &d)) return false;
    if (d < lo) d = lo;
    if (d > hi) d = hi;
    *out_x10 = (int)lround(d * 10.0);
    return true;
}

// Усечение UTF-8 строки до границы символа: если последняя кириллическая буква
// оказалась разрезана, обрезаем её целиком, чтобы шрифт не получил обрывок.
static void utf8_trim_tail(char *s) {
    size_t n = strlen(s);
    size_t i = n;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;       // назад по продолжающим байтам
    if (i == 0) return;
    unsigned char lead = (unsigned char)s[i - 1];
    size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    if (need > 1 && (n - (i - 1)) < need) s[i - 1] = '\0';
}

// Код условий: 0..11; любое другое значение (в т.ч. отрицательное) - «неизвестно» (3).
// Поля нет вовсе - 0 и бит NA.
static void get_cond(cJSON *obj, uint8_t *cond, uint8_t *na) {
    int v;
    if (!get_int(obj, "cd", &v)) { *cond = 0; *na |= WEATHER_NA_COND; return; }
    *cond = (v >= 0 && v <= WEATHER_COND_MAX) ? (uint8_t)v : WEATHER_COND_UNKNOWN;
}

static void fill_weather_now(cJSON *c, weather_now_t *w) {
    int v;
    uint8_t na = 0;
    if (get_clamped_int(c, "t", -90, 60, &v)) w->temp = (int16_t)v; else na |= WEATHER_NA_TEMP;
    if (get_clamped_int(c, "f", -90, 60, &v)) w->feels = (int16_t)v; else na |= WEATHER_NA_FEELS;
    if (get_clamped_x10(c, "w", 0, 60, &v)) w->wind_x10 = (uint16_t)v; else na |= WEATHER_NA_WIND;
    if (get_clamped_int(c, "p", 500, 850, &v)) w->pressure_mm = (uint16_t)v; else na |= WEATHER_NA_PRESSURE;
    if (get_clamped_int(c, "cl", 0, 100, &v)) w->cloud_pct = (uint8_t)v; else na |= WEATHER_NA_CLOUD;
    get_cond(c, &w->cond, &na);
    if (get_clamped_int(c, "pt", 0, 4, &v)) w->prec_type = (uint8_t)v; else na |= WEATHER_NA_PREC;
    if (get_clamped_int(c, "ps", 0, 100, &v)) w->prec_strength_pct = (uint8_t)v; else na |= WEATHER_NA_PROB;
    w->na = na;
    w->valid = true;
}

static void fill_weather_part(cJSON *f, weather_part_t *w) {
    int v;
    uint8_t na = 0;
    if (get_clamped_int(f, "n", 0, 3, &v)) w->part = (uint8_t)v;
    if (get_clamped_int(f, "t", -90, 60, &v)) w->temp = (int16_t)v; else na |= WEATHER_NA_TEMP;
    if (get_clamped_int(f, "f", -90, 60, &v)) w->feels = (int16_t)v; else na |= WEATHER_NA_FEELS;
    if (get_clamped_x10(f, "w", 0, 60, &v)) w->wind_x10 = (uint16_t)v; else na |= WEATHER_NA_WIND;
    if (get_clamped_int(f, "p", 500, 850, &v)) w->pressure_mm = (uint16_t)v; else na |= WEATHER_NA_PRESSURE;
    if (get_clamped_int(f, "cl", 0, 100, &v)) w->cloud_pct = (uint8_t)v; else na |= WEATHER_NA_CLOUD;
    get_cond(f, &w->cond, &na);
    if (get_clamped_x10(f, "m", 0, 500, &v)) w->prec_x10 = (uint16_t)v; else na |= WEATHER_NA_PREC;
    if (get_clamped_int(f, "r", 0, 100, &v)) w->prec_prob_pct = (uint8_t)v; else na |= WEATHER_NA_PROB;
    w->na = na;
}

static void handle_weather(cJSON *data) {
    cJSON *c = cJSON_GetObjectItemCaseSensitive(data, "c");
    cJSON *f = cJSON_GetObjectItemCaseSensitive(data, "f");
    if (!cJSON_IsObject(c) && !cJSON_IsArray(f)) {
        ESP_LOGW(TAG, "weather: нет ни текущей погоды, ни прогноза - пакет пропущен");
        return;
    }

    weather_report_t r;
    memset(&r, 0, sizeof(r));                    // нули, в т.ч. байты выравнивания (для memcmp в store)

    // loc: до 40 байт UTF-8 (буфер 44 с запасом), без обрыва символа посередине
    char loc[41] = {0};
    copy_str(data, "loc", loc, sizeof(loc));
    utf8_trim_tail(loc);
    memcpy(r.loc, loc, sizeof(loc));

    double ts;
    if (get_double(data, "ts", &ts) && ts > 0 && ts < 4294967295.0) r.ts = (uint32_t)ts;

    if (cJSON_IsObject(c)) fill_weather_now(c, &r.now);

    if (cJSON_IsArray(f)) {
        cJSON *it;
        cJSON_ArrayForEach(it, f) {
            if (r.parts_count >= STORE_WEATHER_PARTS) break;     // приложение шлёт до 4, лишнее отбрасываем
            if (!cJSON_IsObject(it)) continue;
            fill_weather_part(it, &r.parts[r.parts_count]);
            r.parts_count++;
        }
    }

    ESP_LOGI(TAG, "Погода: %s, сейчас %d°, прогноз: %d частей", r.loc, r.now.temp, r.parts_count);
    store_set_weather_report(&r);               // событие EVT_STORE_WEATHER_UPDATED - только при изменении
}

// ==========================================
// Таблица диспетчеризации
// ==========================================

typedef struct {
    const char *type;
    void (*handler)(cJSON *data);
} packet_handler_t;

static const packet_handler_t handlers[] = {
    {"n_new", handle_n_new},
    {"n_del", handle_n_del},
    {"e_new", handle_e_new},
    {"e_del", handle_e_del},
    {"news_new", handle_news_new},
    {"media", handle_media},
    {"phone_status", handle_phone_status},
    {"weather", handle_weather},
};

void ble_notify_parse_json(const char *json) {
    cJSON *root = cJSON_Parse(json);
    if (root == NULL) {
        ESP_LOGE(TAG, "Ошибка парсинга JSON");
        return;
    }

    cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "t");
    cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "d");

    if (cJSON_IsString(type) && type->valuestring != NULL && cJSON_IsObject(data)) {
        bool found = false;
        for (size_t i = 0; i < sizeof(handlers) / sizeof(handlers[0]); i++) {
            if (strcmp(type->valuestring, handlers[i].type) == 0) {
                handlers[i].handler(data);
                found = true;
                break;
            }
        }
        if (!found) {
            ESP_LOGW(TAG, "Неизвестный тип пакета: %s", type->valuestring);
        }
    }

    cJSON_Delete(root);
}