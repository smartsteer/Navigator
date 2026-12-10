// Ustawienia trybu „Hydraulika” (etap 23b) — zapis w pamięci płytki, polecenia tekstowe przez USB. GPLv3.
//   TRYB HYDRAULIKA   — płytka steruje hydrauliką belki z panelu (restart)
//   TRYB OPRYSK       — zwykła praca z Navigatorem (domyślnie, restart)
//   HYDR f m          — dźwignia f (1–13) → mostek m (0–15; −1 = nieużywana); bez restartu
//   HYDR              — wypisuje przypisanie
#pragma once
#include <Arduino.h>
#include <Preferences.h>

#include "hydraulics.h"

namespace ss {

inline bool hydrLoad(Hydraulics& h) {
  Preferences p;
  p.begin("ss", true);
  bool mode = p.getUChar("tryb", 0) == 1;
  int8_t map[HYD_FUNCTIONS];
  if (p.getBytes("hmap", map, sizeof(map)) == sizeof(map))
    for (int f = 0; f < HYD_FUNCTIONS; f++) h.setMap(f, map[f]);
  p.end();
  return mode;
}

inline bool hydrLine(const String& l, Hydraulics& h) {
  if (l == "TRYB HYDRAULIKA" || l == "TRYB OPRYSK") {
    Preferences p;
    p.begin("ss", false);
    p.putUChar("tryb", l == "TRYB HYDRAULIKA" ? 1 : 0);
    p.end();
    Serial.println(l + ": zapisane, restart");
    delay(200);
    ESP.restart();
    return true;
  }
  if (!l.startsWith("HYDR")) return false;
  String a = l.substring(4);
  a.trim();
  if (a.length()) {
    int sp = a.indexOf(' ');
    int f = a.substring(0, sp).toInt() - 1;
    int m = sp < 0 ? -1 : a.substring(sp + 1).toInt();
    h.setMap(f, m);
    int8_t map[HYD_FUNCTIONS];
    for (int i = 0; i < HYD_FUNCTIONS; i++) map[i] = (int8_t)h.mapOf(i);
    Preferences p;
    p.begin("ss", false);
    p.putBytes("hmap", map, sizeof(map));
    p.end();
  }
  for (int i = 0; i < HYD_FUNCTIONS; i++) {
    Serial.print("HYDR ");
    Serial.print(i + 1);
    Serial.print(" -> mostek ");
    Serial.println(h.mapOf(i));
  }
  return true;
}

}  // namespace ss
