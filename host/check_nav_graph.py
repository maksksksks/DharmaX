#!/usr/bin/env python3
"""Статическая проверка графа жестов (ТЗ п. 3.3) по исходникам ui_Screen*.c.
Запуск: python3 check_nav_graph.py  (из каталога host/)"""
import re, sys, pathlib

root = pathlib.Path(__file__).resolve().parent.parent / "components"
files = {
    "weather": "screen_weather/ui_ScreenWeather.c",
    "sd": "screen_sd/ui_ScreenSD.c",
    "settings": "screen_settings/ui_ScreenSettings.c",
    "system": "screen_system/ui_ScreenSystem.c",
}
rx = re.compile(r"get_gesture_dir\(lv_indev_active\(\)\) == LV_DIR_(\w+)\) \{\s*lv_indev_wait_release\(lv_indev_active\(\)\);\s*"
                r"nav_replace_ex\(\"(\w+)\", (LV_SCR_LOAD_ANIM_MOVE_\w+),", re.S)

def graph(name):
    return {m.group(1): (m.group(2), m.group(3)) for m in rx.finditer((root / files[name]).read_text())}

g = {n: graph(n) for n in files}
expect = {  # ТЗ п. 3.3: (экран, жест) -> цель; None = жеста нет
    ("weather", "TOP"): "system",
    ("sd", "LEFT"): "system", ("sd", "RIGHT"): "settings",
    ("settings", "LEFT"): "sd", ("settings", "RIGHT"): "system", ("settings", "TOP"): None, ("settings", "BOTTOM"): None,
    ("system", "LEFT"): "settings", ("system", "RIGHT"): "sd", ("system", "TOP"): "notify", ("system", "BOTTOM"): "weather",
}
# направление анимации сохраняется по направлению жеста
anim = {"LEFT": "MOVE_LEFT", "RIGHT": "MOVE_RIGHT", "TOP": "MOVE_TOP", "BOTTOM": "MOVE_BOTTOM"}
bad = 0
for (scr, d), tgt in expect.items():
    got = g[scr].get(d)
    if tgt is None:
        ok = got is None
    else:
        ok = got is not None and got[0] == tgt and got[1].endswith(anim[d])
    if not ok:
        bad += 1
        print(f"FAIL {scr}.{d}: ожидалось {tgt}, найдено {got}")
# горизонтальное кольцо согласовано: A.right = B  <=>  B.left = A
for a in ("system", "sd", "settings"):
    b = g[a]["RIGHT"][0]
    if g[b]["LEFT"][0] != a:
        bad += 1
        print(f"FAIL кольцо: {a}.RIGHT={b}, но {b}.LEFT={g[b]['LEFT'][0]}")
print("nav graph:", "OK" if not bad else f"{bad} ошибок")
sys.exit(1 if bad else 0)
