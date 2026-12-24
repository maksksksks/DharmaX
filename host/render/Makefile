# Хостовый рендер экранов на настоящем LVGL v9.5 (версия из dependencies.lock).
#   make -C host/render LVGL_DIR=/путь/к/lvgl scenes     -> out/*.png
LVGL_DIR ?= $(HOME)/lvgl
CJSON_DIR ?= $(HOME)/cjson
CJSON_C := $(CJSON_DIR)/cJSON.c
C := ../../components
OUT := out
BUILD := build

LVGL_SRC := $(shell find $(LVGL_DIR)/src -name '*.c')
LVGL_OBJ := $(patsubst $(LVGL_DIR)/%.c,$(BUILD)/lvgl/%.o,$(LVGL_SRC))

CFLAGS := -std=gnu11 -O1 -g -w -DLV_CONF_INCLUDE_SIMPLE -I. -I$(LVGL_DIR) -I$(LVGL_DIR)/src \
  -I$(C)/ui -I$(C)/ui_widgets -I$(C)/app_nav -I$(C)/screen_home -I$(C)/screen_notify -I$(C)/screen_phone \
  -I$(C)/screen_timeutils -I$(C)/screen_calc -I$(C)/screen_weather -I$(C)/screen_sd -I$(C)/screen_calendar \
  -I$(C)/screen_settings -I$(C)/screen_system -I$(C)/screen_weather -I$(C)/screen_weatherdetails -I$(C)/screen_news \
  -I$(C)/screen_events -I$(C)/screen_sys -I$(C)/screen_ir -I$(C)/screen_aod -I$(C)/ui_resources -I../stubs -I$(C)/app_core -I$(C)/svc_store -I$(C)/svc_ble_sync

FONTS := $(wildcard $(C)/ui_resources/fonts/*.c)

.PHONY: scenes clean
scenes: $(BUILD)/scene_home $(BUILD)/scene_phone $(BUILD)/scene_calc $(BUILD)/scene_ir $(BUILD)/scene_timeutils $(BUILD)/scene_system $(BUILD)/scene_swipe $(BUILD)/scene_weather $(BUILD)/scene_usb
	@mkdir -p $(OUT)
	$(BUILD)/scene_home
	$(BUILD)/scene_phone
	$(BUILD)/scene_calc
	$(BUILD)/scene_ir
	$(BUILD)/scene_timeutils
	$(BUILD)/scene_system
	$(BUILD)/scene_swipe
	$(BUILD)/scene_weather
	$(BUILD)/scene_usb
	@for f in $(OUT)/*.ppm; do python3 ppm2png.py $$f $${f%.ppm}.png 2; rm $$f; done

$(BUILD)/lvgl/%.o: $(LVGL_DIR)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/scene_home: scene_home.c harness.c $(C)/screen_home/ui_ScreenHome.c $(C)/ui_widgets/signal_bars.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -o $@ $^ -lm

$(BUILD)/scene_phone: scene_phone.c harness.c $(C)/screen_phone/screen_phone_logic.c $(C)/screen_phone/ui_ScreenPhone.c \
    $(C)/screen_phone/player_clock.c $(C)/svc_store/svc_store.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -o $@ $^ -lm

$(BUILD)/scene_calc: scene_calc.c harness.c $(C)/screen_calc/ui_ScreenCalc.c $(C)/screen_calc/screen_calc_logic.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/screen_calc -o $@ $^ -lm

$(BUILD)/scene_ir: scene_ir.c harness.c $(C)/screen_ir/ui_ScreenIR.c $(C)/screen_ir/screen_ir_logic.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/screen_ir -I$(C)/svc_ir_transmit/include -o $@ $^ -lm

$(BUILD)/scene_timeutils: scene_timeutils.c harness.c $(C)/screen_timeutils/ui_ScreenTimeUtils.c $(C)/screen_timeutils/screen_timeutils_logic.c \
    $(C)/svc_store/svc_store.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/screen_timeutils -I$(C)/svc_timeutils -o $@ $^ -lm

$(BUILD)/scene_system: scene_system.c harness.c $(C)/screen_system/ui_ScreenSystem.c $(C)/screen_system/screen_system_logic.c \
    $(C)/screen_system/system_format.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/screen_system -I$(C)/screen_weather -o $@ $^ -lm

$(BUILD)/scene_weather: scene_weather.c harness.c $(C)/screen_weather/ui_ScreenWeather.c $(C)/screen_weather/screen_weather_logic.c \
    $(C)/screen_weatherdetails/ui_ScreenWeatherDetails.c $(C)/screen_weatherdetails/screen_weatherdetails_logic.c \
    $(C)/ui_widgets/weather_text.c $(C)/ui_widgets/weather_table.c $(C)/svc_ble_sync/include/ble_notify_parser.c \
    $(C)/svc_store/svc_store.c ../stubs/host_runtime.c $(CJSON_C) $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/screen_weatherdetails -I$(C)/svc_ble_sync/include -I$(CJSON_DIR) -o $@ $^ -lm

$(BUILD)/scene_swipe: scene_swipe.c harness.c $(C)/screen_system/ui_ScreenSystem.c $(C)/screen_system/screen_system_logic.c \
    $(C)/screen_system/system_format.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/screen_system -o $@ $^ -lm

$(BUILD)/scene_usb: scene_usb.c harness.c $(C)/ui_usb_menu/ui_usb_menu.c ../stubs/host_runtime.c $(FONTS) $(LVGL_OBJ)
	@mkdir -p $(BUILD)
	@$(CC) $(CFLAGS) -I$(C)/ui_usb_menu -I$(C)/svc_usb -I$(C)/svc_screen_sleep -I$(C)/sd_card_bsp -o $@ $^ -lm

clean:
	rm -rf $(BUILD) $(OUT)
