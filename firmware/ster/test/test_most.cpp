// Testy mostka UDP <-> CAN płytki Ster (etap 17): g++ -std=c++17 -I ../src ../src/ss_most.cpp test_most.cpp
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ss_most.h"

using namespace ss;

static uint8_t crc(const uint8_t* f, size_t total) {
  uint32_t s = 0;
  for (size_t i = 2; i + 1 < total; i++) s += f[i];
  return (uint8_t)s;
}

static void testSpreader() {
  // rozsiewacz (20c): Navigator wysyła tylko PGN 164 → CAN 0x303; stan z CAN 0x382 → PGN 165
  Most m;
  uint8_t out[10];
  CanFrame f;
  const uint8_t cmd[6] = {9, 0x03, 100, 60, 0, 0};
  assert(!m.spreaderFromNavigator(cmd, 3, 0, f));
  assert(m.spreaderFromNavigator(cmd, 6, 100, f));
  assert(f.id == 0x303 && f.len == 6 && memcmp(f.data, cmd, 6) == 0);
  assert(m.spreaderFrame(150, out) == 0);  // Maszyna jeszcze nie odpowiedziała
  const uint8_t st[4] = {9, 0x01, 0xFF, 0xFF};
  assert(m.fromCan(0x382, st, 4, 200));
  assert(m.spreaderFrame(250, out) == 10);
  assert(out[3] == 0xA5 && out[4] == 4 && out[5] == 9 && out[6] == 1 && out[7] == 0xFF);
  assert(out[9] == crc(out, 10));
  assert(m.spreaderFrame(900, out) == 10 && out[6] == 0);  // Maszyna milczy > 0,5 s → bez łączności
  assert(m.spreaderFrame(2500, out) == 0);                 // Navigator milczy > 2 s
}

int main() {
  testSpreader();
  Most m;
  uint8_t out[30];
  // bez poleceń z Navigatora nic nie wysyłamy
  assert(m.statusFrame(0, out) == 0);

  // PGN 160: licznik 7, zawór główny + 3-pin, sekcje 1 i 3, 5 sekcji, 2 s, impuls -120 ms
  const uint8_t cmd[8] = {7, 0x05, 0x05, 0x00, 5, 20, (uint8_t)(-120 & 0xFF), (uint8_t)((-120 >> 8) & 0xFF)};
  CanFrame f[3];
  assert(m.fromNavigator(cmd, 7, 0, f) == 0);  // za krótkie
  assert(m.fromNavigator(cmd, 8, 1000, f) == 3);
  assert(f[2].id == 0x302 && f[2].len == 2 && f[2].data[0] == 7 && f[2].data[1] == 0);  // bez bajtu 8 = silnik stop
  assert(f[0].id == 0x300 && f[0].len == 8 && memcmp(f[0].data, cmd, 6) == 0 && f[0].data[6] == 0);
  assert(f[1].id == 0x301 && f[1].len == 3 && f[1].data[0] == 7);
  assert((int16_t)(f[1].data[1] | (f[1].data[2] << 8)) == -120);

  // brak Maszyny: stan wysłany, bit łączności 0, ciśnienie i GPS „brak”
  assert(m.statusFrame(1050, out) == 30);
  assert(out[0] == 0x80 && out[1] == 0x81 && out[2] == 0x7E && out[3] == 0xA1 && out[4] == 24);
  assert(out[25] == 0xFF && out[26] == 0xFF && out[27] == 0xFF && out[28] == 0);
  assert((out[6] & 1) == 0);
  assert(out[15] == 0xFF && out[16] == 0xFF && out[21] == 0xFF && out[22] == 0xFF);
  assert(out[29] == crc(out, 30));

  // ramki z Maszyny składane w PGN 161
  const uint8_t flow[8] = {1, 2, 3, 4, 0x10, 0x27, 0, 0};          // impulsy 0x04030201, okres 10000 µs
  const uint8_t state[8] = {7, 0x0A, 0x2C, 0x01, 0x04, 0x00, 0x02, 128};  // licznik 7, flagi, 3,00 bar, błąd sekcji 3, błąd reg., 12,8 V
  const uint8_t gps[4] = {0xE8, 0x03, 9, 2};                       // 10,00 km/h, 9 sat., DGPS
  assert(m.fromCan(0x380, flow, 8, 1100));
  assert(m.fromCan(0x381, state, 8, 1100));
  assert(m.fromCan(0x383, gps, 4, 1100));
  const uint8_t extra[4] = {0x7B, 0x00, 0x57, 0x01};                // silnik 12,3 A, lampy 8,7 A, tryb AgOpenGPS
  assert(m.fromCan(0x384, extra, 4, 1100));
  assert(!m.fromCan(0x123, gps, 4, 1100));
  assert(m.statusFrame(1150, out) == 30);
  const uint8_t* d = out + 5;
  assert(d[0] == 7 && d[1] == (0x0A | 1));
  assert(memcmp(d + 2, flow, 8) == 0);
  assert(d[10] == 0x2C && d[11] == 0x01 && d[12] == 0x04 && d[14] == 0x02 && d[15] == 128);
  assert(d[16] == 0xE8 && d[17] == 0x03 && d[18] == 9 && d[19] == 2);
  assert(memcmp(d + 20, extra, 4) == 0);
  assert(out[29] == crc(out, 30));

  // Maszyna zamilkła > 0,5 s: łączność 0 (Navigator pokaże alarm), Navigator dalej wysyła
  uint8_t c2[8];
  memcpy(c2, cmd, 8);
  c2[0] = 8;
  uint8_t c9[9];
  memcpy(c9, cmd, 8);
  c9[8] = (uint8_t)(-40);
  assert(m.fromNavigator(c9, 9, 1650, f) == 3 && f[2].data[1] == (uint8_t)(-40));  // silnik 15 A −40 %
  assert(m.fromNavigator(c2, 8, 1700, f) == 3);
  assert(m.statusFrame(1700, out) == 30 && (out[6] & 1) == 0 && (out[6] & 0x0A) == 0x0A);
  // Navigator zamilkł > 2 s: przestajemy wysyłać (Maszyna i tak zamyka zawory po 0,5 s bez 0x300)
  assert(m.statusFrame(3800, out) == 0);

  // panel przełączników (22d): PGN 163 → CAN 0x386/0x387, CAN 0x385 → PGN 162 (wektor z SprayerPanelTest)
  Most p;
  uint8_t pf[14];
  const uint8_t disp[12] = {0x39, 0, 0, 0, 0x03, 0x50, 0x96, 0, 0x93, 0, 0x20, 0x40};
  CanFrame pc[2];
  assert(p.panelDisplay(disp, 11, pc) == 0);
  assert(p.panelDisplay(disp, 12, pc) == 2);
  assert(pc[0].id == 0x386 && pc[0].len == 8 && memcmp(pc[0].data, disp, 8) == 0);
  assert(pc[1].id == 0x387 && pc[1].len == 4 && memcmp(pc[1].data, disp + 8, 4) == 0);
  assert(p.panelFrame(100, pf) == 0);
  assert(p.fromNavigator(cmd, 8, 100, f) == 3);
  const uint8_t rep[8] = {0x05, 0x80, 0x00, 0x10, 0x03, 0xFD, 0x52, 0x09};
  assert(p.fromCan(0x385, rep, 8, 150));
  assert(p.panelFrame(200, pf) == 14);
  const uint8_t want[14] = {0x80, 0x81, 0x7E, 0xA2, 0x08, 0x05, 0x80, 0x00, 0x10, 0x03, 0xFD, 0x52, 0x09, 0x18};
  assert(memcmp(pf, want, 14) == 0);
  assert(p.panelFrame(900, pf) == 14 && (pf[6] & 0x80) == 0);  // Maszyna milczy > 0,5 s

  // prąd silnika: 0 A → 0; 10 A (186 kroków) ≈ 102 jak ACS712 w AIO; nasycenie 255
  assert(pradJakAcs(0) == 0.0f);
  float a10 = pradJakAcs(186);
  assert(a10 > 95 && a10 < 110);
  assert(pradJakAcs(1023) == 255.0f);

  printf("testy mostka Ster: OK\n");
  return 0;
}
