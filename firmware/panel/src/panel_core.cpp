// Logika panelu przełączników (etap 22d). Opis: panel_core.h. GPLv3.
#include "panel_core.h"

#include <string.h>

namespace panel {

static bool closed(uint32_t raw, int bit) { return ((raw >> bit) & 1u) == 0; }

void buildReport(const Inputs& in, int8_t rollerSteps, int batteryPct, uint8_t counter, bool hydraulic, uint8_t out[8]) {
  uint16_t up = 0, down = 0;
  for (int k = 0; k < SECTIONS; k++) {
    if (closed(in.raw, 2 * k)) up |= (uint16_t)(1u << k);
    if (closed(in.raw, 2 * k + 1)) down |= (uint16_t)(1u << k);
  }
  if (hydraulic) up |= 1u << 13;
  out[0] = (uint8_t)up;
  out[1] = (uint8_t)(up >> 8);
  out[2] = (uint8_t)down;
  out[3] = (uint8_t)(down >> 8);
  if (hydraulic)  // panel hydrauliki: przycisk STOP na wejściu AUTO (bit 26) → bit4; nie ma AUTO / ŚWIATŁA / rollera
    out[4] = (in.start ? 1 : 0) | (closed(in.raw, IN_AUTO) ? 0x10 : 0);
  else
    out[4] = (in.start ? 1 : 0) | (closed(in.raw, IN_AUTO) ? 2 : 0) | (closed(in.raw, IN_LIGHTS) ? 4 : 0) |
             (in.rollerPress ? 8 : 0);
  out[5] = (uint8_t)rollerSteps;
  out[6] = batteryPct < 0 ? 0xFF : (uint8_t)(batteryPct > 100 ? 100 : batteryPct);
  out[7] = counter;
}

void Roller::feed(bool a, bool b) {
  // kolejność stanów Graya: 00 → 10 → 11 → 01 → 00 (A przed B = obrót „+”)
  static const int pos[4] = {0, 1, 3, 2};  // indeks = a | b << 1 → pozycja w cyklu
  int s = pos[(a ? 1 : 0) | (b ? 2 : 0)];
  if (state_ < 0) {
    state_ = s;
    return;
  }
  int d = (s - state_ + 4) % 4;
  state_ = s;
  if (d == 1) sub_++;
  else if (d == 3) sub_--;
  else return;  // 0 = bez zmiany, 2 = zgubiony stan (za szybko) — pomijamy
  if (sub_ >= 4) { steps_++; sub_ = 0; }
  else if (sub_ <= -4) { steps_--; sub_ = 0; }
}

int batteryPct(float v) {
  float p = (v - 6.0f) / 3.0f * 100.0f;
  if (p < 0) p = 0;
  if (p > 100) p = 100;
  return ((int)(p + 0.01f) / 5) * 5;  // +0,01: bez gubienia progu przez zaokrąglenia float
}

bool decodeDisplay(const uint8_t* d, size_t n, Display& o) {
  if (n < 12) return false;
  uint32_t bits = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
  for (int i = 0; i < SECTIONS; i++) o.leds[i] = (Led)((bits >> (2 * i)) & 3);
  o.running = d[4] & 1;
  o.autoRate = d[4] & 2;
  o.lights = d[4] & 4;
  o.alarm = d[4] & 8;
  o.brightness = d[5] > 100 ? 100 : d[5];
  o.targetLha = (uint16_t)(d[6] | (d[7] << 8));
  o.actualLha = (uint16_t)(d[8] | (d[9] << 8));
  o.pressureDeci = d[10] == 0xFF ? -1 : d[10];
  o.tankPct = d[11] == 0xFF ? -1 : d[11];
  return true;
}

static void rgb(uint8_t* out, int led, uint8_t r, uint8_t g, uint8_t b, uint8_t bright) {
  out[3 * led] = (uint8_t)(r * bright / 100);
  out[3 * led + 1] = (uint8_t)(g * bright / 100);
  out[3 * led + 2] = (uint8_t)(b * bright / 100);
}

void ledPwm(const Display& d, Link link, int bat, bool blink, uint8_t out[LED_CHANNELS], bool hydraulic) {
  memset(out, 0, LED_CHANNELS);
  uint8_t br = d.brightness;
  if (link == Link::CONNECTED) {
    for (int i = 0; i < SECTIONS; i++) {
      switch (d.leds[i]) {
        case GREEN: rgb(out, i, 0, 255, 0, br); break;
        case YELLOW: rgb(out, i, 255, 160, 0, br); break;
        case RED: rgb(out, i, 255, 0, 0, br); break;
        default: break;
      }
    }
    if (bat >= 0 && bat < 15) rgb(out, 13, 255, 160, 0, br);
    else if (d.alarm) { if (blink) rgb(out, 13, 255, 0, 0, br); }
    else rgb(out, 13, 0, 255, 0, br);
    if (hydraulic) { if (d.running) rgb(out, 14, 255, 160, 0, br); }
    else if (d.running) rgb(out, 14, 0, 255, 0, br);
    else rgb(out, 14, 255, 0, 0, br);
  } else if (blink) {
    if (link == Link::PAIRING) rgb(out, 13, 255, 255, 255, 100);
    else rgb(out, 13, 0, 0, 255, 100);
  }
}

}  // namespace panel
