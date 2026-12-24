// Mostek Navigator <-> Maszyna (etap 17). GPLv3. Opis: ss_most.h, docs/MASZYNA.md.
#include "ss_most.h"

#include <string.h>

namespace ss {

Most::Most() {
  memset(st_, 0, sizeof(st_));
  st_[10] = st_[11] = 0xFF;  // brak czujnika ciśnienia, dopóki Maszyna nie powie inaczej
  st_[16] = st_[17] = 0xFF;  // brak fixu GPS płytki
  st_[20] = st_[21] = st_[22] = 0xFF;  // brak pomiaru prądu silnika 15 A i lamp
}

int Most::fromNavigator(const uint8_t* d, size_t n, uint32_t nowMs, CanFrame out[3]) {
  if (n < 8) return 0;
  navSeen_ = true;
  lastNavMs_ = nowMs;
  out[0].id = MOST_CAN_CMD;
  out[0].len = 8;
  memcpy(out[0].data, d, 6);
  out[0].data[6] = out[0].data[7] = 0;
  out[1].id = MOST_CAN_VALVE;
  out[1].len = 3;
  memset(out[1].data, 0, 8);
  out[1].data[0] = d[0];
  out[1].data[1] = d[6];
  out[1].data[2] = d[7];
  // silnik 15 A: ramka 0x302 zawsze (brak bajtu 8 = stop), żeby Maszyna zatrzymała silnik po starszym Navigatorze
  out[2].id = MOST_CAN_MOTOR;
  out[2].len = 2;
  memset(out[2].data, 0, 8);
  out[2].data[0] = d[0];
  out[2].data[1] = n >= 9 ? d[8] : 0;
  return 3;
}

bool Most::fromCan(uint32_t id, const uint8_t* d, uint8_t len, uint32_t nowMs) {
  if (id == MOST_CAN_FLOW && len >= 8) {
    memcpy(st_ + 2, d, 8);
  } else if (id == MOST_CAN_STATE && len >= 8) {
    st_[0] = d[0];
    st_[1] = d[1];
    memcpy(st_ + 10, d + 2, 6);
  } else if (id == MOST_CAN_GPS && len >= 4) {
    memcpy(st_ + 16, d, 4);
  } else if (id == MOST_CAN_EXTRA && len >= 4) {
    memcpy(st_ + 20, d, 4);
  } else if (id == MOST_CAN_SPREADER_STATUS && len >= 4) {
    memcpy(spr_, d, 4);
    sprSeen_ = true;
  } else if (id == MOST_CAN_PANEL_REPORT && len >= 8) {
    memcpy(panel_, d, 8);
    panelSeen_ = true;
  } else {
    return false;
  }
  canSeen_ = true;
  lastCanMs_ = nowMs;
  return true;
}

bool Most::linkOk(uint32_t nowMs) const { return canSeen_ && nowMs - lastCanMs_ <= MOST_LINK_MS; }

size_t Most::statusFrame(uint32_t nowMs, uint8_t out[MOST_FRAME]) {
  if (!navSeen_ || nowMs - lastNavMs_ > MOST_NAV_MS) return 0;
  out[0] = 0x80;
  out[1] = 0x81;
  out[2] = MOST_SOURCE;
  out[3] = MOST_PGN_STATUS;
  out[4] = MOST_STATUS_LEN;
  memcpy(out + 5, st_, MOST_STATUS_LEN);
  if (linkOk(nowMs)) out[6] |= 1;
  else out[6] &= (uint8_t)~1u;
  uint32_t sum = 0;
  for (int i = 2; i < MOST_FRAME - 1; i++) sum += out[i];
  out[MOST_FRAME - 1] = (uint8_t)sum;
  return MOST_FRAME;
}

bool Most::spreaderFromNavigator(const uint8_t* d, size_t n, uint32_t nowMs, CanFrame& out) {
  if (n < 4) return false;
  navSeen_ = true;  // w trybie rozsiewacza Navigator nie wysyła PGN 160 — stan i tak ma iść
  lastNavMs_ = nowMs;
  out.id = MOST_CAN_SPREADER_CMD;
  out.len = 6;
  memset(out.data, 0, 8);
  memcpy(out.data, d, n < 6 ? n : 6);
  return true;
}

size_t Most::spreaderFrame(uint32_t nowMs, uint8_t out[MOST_SPREADER_FRAME]) {
  if (!sprSeen_ || !navSeen_ || nowMs - lastNavMs_ > MOST_NAV_MS) return 0;
  out[0] = 0x80;
  out[1] = 0x81;
  out[2] = MOST_SOURCE;
  out[3] = MOST_PGN_SPREADER_STATUS;
  out[4] = 4;
  memcpy(out + 5, spr_, 4);
  if (!linkOk(nowMs)) out[6] &= (uint8_t)~1u;  // Maszyna milczy — bez łączności
  uint32_t sum = 0;
  for (int i = 2; i < MOST_SPREADER_FRAME - 1; i++) sum += out[i];
  out[MOST_SPREADER_FRAME - 1] = (uint8_t)sum;
  return MOST_SPREADER_FRAME;
}

int Most::panelDisplay(const uint8_t* d, size_t n, CanFrame out[2]) {
  if (n < 12) return 0;
  out[0].id = MOST_CAN_PANEL_A;
  out[0].len = 8;
  memcpy(out[0].data, d, 8);
  out[1].id = MOST_CAN_PANEL_B;
  out[1].len = 4;
  memset(out[1].data, 0, 8);
  memcpy(out[1].data, d + 8, 4);
  return 2;
}

size_t Most::panelFrame(uint32_t nowMs, uint8_t out[MOST_PANEL_FRAME]) {
  if (!panelSeen_ || !navSeen_ || nowMs - lastNavMs_ > MOST_NAV_MS) return 0;
  out[0] = 0x80;
  out[1] = 0x81;
  out[2] = MOST_SOURCE;
  out[3] = MOST_PGN_PANEL_REPORT;
  out[4] = 8;
  memcpy(out + 5, panel_, 8);
  if (!linkOk(nowMs)) out[6] &= 0x7F;  // Maszyna milczy — panel na pewno niedostępny
  uint32_t sum = 0;
  for (int i = 2; i < MOST_PANEL_FRAME - 1; i++) sum += out[i];
  out[MOST_PANEL_FRAME - 1] = (uint8_t)sum;
  return MOST_PANEL_FRAME;
}

float pradJakAcs(int adc) {
  // ACS712-30A w AIO: |775 - adc| * 0,5 ≈ 10,2 na 1 A. SO: 60 mV/A / 3,226 mV na krok = 18,6 kroku na 1 A.
  if (adc < 0) adc = 0;
  float v = adc * 0.55f;
  return v > 255.0f ? 255.0f : v;
}

}  // namespace ss
