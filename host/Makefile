# Хостовые тесты (без ESP-IDF и железа): настоящий код svc_store / парсера + заглушки IDF.
# Нужен только gcc и исходники cJSON:  make CJSON_DIR=/путь/к/cJSON   (по умолчанию - из ESP-IDF)
CJSON_DIR ?= $(IDF_PATH)/components/json/cJSON
C := ../components
CFLAGS := -std=gnu11 -Wall -Wextra -Wno-unused-parameter -g -O0 -Istubs -I$(C)/app_core -I$(C)/svc_store \
          -I$(C)/svc_ble_sync/include -I$(C)/screen_aod -I$(C)/screen_phone -I$(C)/screen_system -I$(C)/svc_usb -I$(C)/sd_card_bsp -I$(C)/ui_widgets -I$(CJSON_DIR)
STUBS := stubs/host_runtime.c
CJSON := $(CJSON_DIR)/cJSON.c

TESTS := test_parser test_store test_aod_date test_player_clock test_system_format test_weather_text test_usb_debounce test_sd_probe

.PHONY: all run clean nav-graph
all: $(TESTS)
run: all nav-graph
	@for t in $(TESTS); do ./$$t || exit 1; done

# Парсер + настоящий svc_store: проверяем события и вибрацию end-to-end
test_parser: test_parser.c $(C)/svc_ble_sync/include/ble_notify_parser.c $(C)/svc_store/svc_store.c $(STUBS) $(CJSON)
	$(CC) $(CFLAGS) -o $@ $^ -lm

test_aod_date: test_aod_date.c $(C)/screen_aod/aod_date.c
	$(CC) $(CFLAGS) -o $@ $^

test_player_clock: test_player_clock.c $(C)/screen_phone/player_clock.c
	$(CC) $(CFLAGS) -o $@ $^

test_system_format: test_system_format.c $(C)/screen_system/system_format.c
	$(CC) $(CFLAGS) -o $@ $^

test_weather_text: test_weather_text.c $(C)/ui_widgets/weather_text.c
	$(CC) $(CFLAGS) -o $@ $^

test_usb_debounce: test_usb_debounce.c $(C)/svc_usb/usb_debounce.c
	$(CC) $(CFLAGS) -o $@ $^

test_sd_probe: test_sd_probe.c $(C)/sd_card_bsp/sd_card_bsp.c
	$(CC) $(CFLAGS) -w -o $@ $^

test_store: test_store.c $(C)/svc_store/svc_store.c $(STUBS)
	$(CC) $(CFLAGS) -o $@ $^ -lm

clean:
	rm -f $(TESTS)

nav-graph:
	python3 check_nav_graph.py
