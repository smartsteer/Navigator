// Ustawienia zasuw rozsiewacza (etap 20c) — zapis w pamięci płytki, polecenia tekstowe przez USB. GPLv3.
//   ZASUWY                  — wypisuje ustawienia i stan
//   ZASUWY MOSTKI l p       — mostki lewej / prawej zasuwy (0–15, −1 = brak); domyślnie mostki sekcji 1 i 2
//   ZASUWY SKOK ms          — czas pełnego skoku siłownika 0 → 100 % (obie; potrzebny bez czujnika), domyślnie 8000
//   ZASUWY CZUJNIK 0|1      — potencjometr lewej zasuwy na wejściu czujnika ciśnienia (prawa: brak wolnego wejścia)
//   ZASUWY KAL 0 / KAL 100  — bieżące napięcie czujnika = zasuwa zamknięta / całkiem otwarta
//   ZASUWY PRZEKAZNIK 1|0   — siłowniki przez przekaźniki w wiązce (domyślnie 1) / wprost na mostku (do 2 A)
#pragma once
#include <Arduino.h>
#include <Preferences.h>

#include "gates.h"

namespace ss {

inline void gatesLoad(Gates& g) {
  Preferences p;
  p.begin("ss", true);
  int8_t m[2];
  if (p.getBytes("zmost", m, 2) == 2) {
    g.cfg[0].bridge = m[0];
    g.cfg[1].bridge = m[1];
  }
  uint32_t skok = p.getUInt("zskok", 8000);
  g.cfg[0].strokeMs = g.cfg[1].strokeMs = skok;
  g.cfg[0].sensor = p.getUChar("zczuj", 0) == 1;
  g.cfg[0].v0 = p.getFloat("zv0", 0.5f);
  g.cfg[0].v100 = p.getFloat("zv100", 4.5f);
  g.cfg[0].relay = g.cfg[1].relay = p.getUChar("zprzek", 1) == 1;
  p.end();
}

inline bool gatesLine(const String& l, Gates& g, float sensorVolts) {
  if (!l.startsWith("ZASUWY")) return false;
  String a = l.substring(6);
  a.trim();
  Preferences p;
  p.begin("ss", false);
  if (a.startsWith("MOSTKI")) {
    String v = a.substring(6);
    v.trim();
    int sp = v.indexOf(' ');
    int lb = v.substring(0, sp).toInt(), rb = sp < 0 ? -1 : v.substring(sp + 1).toInt();
    g.cfg[0].bridge = (int8_t)(lb < -1 || lb > 15 ? -1 : lb);
    g.cfg[1].bridge = (int8_t)(rb < -1 || rb > 15 ? -1 : rb);
    int8_t m[2] = {g.cfg[0].bridge, g.cfg[1].bridge};
    p.putBytes("zmost", m, 2);
  } else if (a.startsWith("SKOK")) {
    long ms = a.substring(4).toInt();
    if (ms >= 500 && ms <= 60000) {
      g.cfg[0].strokeMs = g.cfg[1].strokeMs = (uint32_t)ms;
      p.putUInt("zskok", (uint32_t)ms);
    }
  } else if (a.startsWith("CZUJNIK")) {
    g.cfg[0].sensor = a.substring(7).toInt() == 1;
    p.putUChar("zczuj", g.cfg[0].sensor ? 1 : 0);
  } else if (a.startsWith("PRZEKAZNIK")) {
    bool r = a.substring(10).toInt() == 1;
    g.cfg[0].relay = g.cfg[1].relay = r;
    p.putUChar("zprzek", r ? 1 : 0);
  } else if (a == "KAL 0") {
    g.cfg[0].v0 = sensorVolts;
    p.putFloat("zv0", sensorVolts);
  } else if (a == "KAL 100") {
    g.cfg[0].v100 = sensorVolts;
    p.putFloat("zv100", sensorVolts);
  }
  p.end();
  for (int k = 0; k < 2; k++) {
    Serial.print(k ? "ZASUWA P: mostek " : "ZASUWA L: mostek ");
    Serial.print(g.cfg[k].bridge);
    Serial.print(", skok ");
    Serial.print(g.cfg[k].strokeMs);
    Serial.print(g.cfg[k].relay ? " ms, przez przekaźniki, czujnik " : " ms, wprost na mostku, czujnik ");
    Serial.print(g.cfg[k].sensor ? "tak" : "nie");
    if (g.cfg[k].sensor) {
      Serial.print(" (0 % = ");
      Serial.print(g.cfg[k].v0, 3);
      Serial.print(" V, 100 % = ");
      Serial.print(g.cfg[k].v100, 3);
      Serial.print(" V, teraz ");
      Serial.print(sensorVolts, 3);
      Serial.print(" V)");
    }
    Serial.print(", położenie ");
    Serial.print(g.position(k), 1);
    Serial.print(" %, cel ");
    Serial.print(g.targetOf(k), 1);
    Serial.println(g.error(k) ? " %, BŁĄD" : " %");
  }
  return true;
}

}  // namespace ss
