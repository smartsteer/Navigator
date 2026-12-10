// Testy logiki panelu (etap 22d): g++ -std=c++17 -I ../src ../src/panel_core.cpp test_panel.cpp
// Wektory wspólne z Navigatorem (SprayerPanelTest.kt) i płytką Maszyna (test_main.cpp).
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "panel_core.h"

using namespace panel;

int main() {
  // raport: dźwignie 1 i 3 w górę, 13 w dół, START, AUTO, roller −3, bateria 82 %, licznik 9
  Inputs in;
  in.raw &= ~(1u << 0) & ~(1u << 4) & ~(1u << 25) & ~(1u << IN_AUTO);
  in.start = true;
  uint8_t r[8];
  buildReport(in, -3, 82, 9, false, r);
  const uint8_t want[8] = {0x05, 0x00, 0x00, 0x10, 0x03, 0xFD, 0x52, 0x09};
  assert(memcmp(r, want, 8) == 0);
  buildReport(Inputs(), 0, -1, 0, true, r);
  assert(r[0] == 0 && r[1] == 0x20 && r[4] == 0 && r[6] == 0xFF);
  Inputs hs;
  hs.raw &= ~(1u << IN_AUTO) & ~(1u << IN_LIGHTS);
  hs.start = true;
  buildReport(hs, 5, 50, 0, true, r);
  assert(r[4] == 0x11);  // hydraulika: HYDR. AKTYWNA + STOP, bez AUTO / ŚWIATŁA

  // roller: pełny cykl A przed B = +1, odwrotnie = −1, przekręcenie int8
  Roller ro;
  const bool A[] = {0, 1, 1, 0, 0}, B[] = {0, 0, 1, 1, 0};
  for (int i = 0; i < 5; i++) ro.feed(A[i], B[i]);
  assert(ro.steps() == 1);
  for (int i = 4; i >= 0; i--) ro.feed(A[i], B[i]);
  assert(ro.steps() == 0);
  for (int k = 0; k < 130; k++)
    for (int i = 1; i < 5; i++) ro.feed(A[i], B[i]);
  assert(ro.steps() == (int8_t)130);

  assert(batteryPct(9.4f) == 100 && batteryPct(7.5f) == 50 && batteryPct(5.0f) == 0);
  assert(batteryPct(batteryVolts(8.4f * 220 / 1220)) == 80);

  // wyświetlanie: wektor PGN 163 z Navigatora
  const uint8_t disp[12] = {0x39, 0, 0, 0, 0x03, 0x50, 0x96, 0, 0x93, 0, 0x20, 0x40};
  Display d;
  assert(!decodeDisplay(disp, 11, d));
  assert(decodeDisplay(disp, 12, d));
  assert(d.leds[0] == GREEN && d.leds[1] == YELLOW && d.leds[2] == RED && d.leds[3] == OFF);
  assert(d.running && d.autoRate && !d.lights && d.brightness == 80);
  assert(d.targetLha == 150 && d.actualLha == 147 && d.pressureDeci == 32 && d.tankPct == 64);

  uint8_t pwm[LED_CHANNELS];
  ledPwm(d, Link::CONNECTED, 82, false, pwm);
  assert(pwm[0] == 0 && pwm[1] == 204 && pwm[2] == 0);       // sekcja 1 zielona, 80 %
  assert(pwm[3] == 204 && pwm[4] == 128);                   // sekcja 2 żółta
  assert(pwm[6] == 204 && pwm[7] == 0);                     // sekcja 3 czerwona
  assert(pwm[9] == 0 && pwm[10] == 0 && pwm[11] == 0);      // sekcja 4 zgaszona
  assert(pwm[40] == 204 && pwm[43] == 204);                 // stan zielony, START zielony
  ledPwm(d, Link::CONNECTED, 10, false, pwm);
  assert(pwm[39] == 204 && pwm[40] == 128);                 // słaba bateria: stan żółty
  ledPwm(d, Link::SEARCHING, 82, true, pwm);
  assert(pwm[1] == 0 && pwm[41] == 255 && pwm[43] == 0);    // szuka: tylko niebieska dioda stanu
  ledPwm(d, Link::SEARCHING, 82, false, pwm);
  assert(pwm[41] == 0);
  // panel hydrauliki: pierścień HYDR. AKTYWNA żółty przy aktywnej, zgaszony przy nieaktywnej
  ledPwm(d, Link::CONNECTED, 82, false, pwm, true);
  assert(pwm[42] == 204 && pwm[43] == 128 && pwm[44] == 0);
  d.running = false;
  ledPwm(d, Link::CONNECTED, 82, false, pwm, true);
  assert(pwm[42] == 0 && pwm[43] == 0);
  printf("testy panelu: OK\n");
  return 0;
}
