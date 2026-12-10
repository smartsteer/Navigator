// Mostek Navigator <-> Maszyna (etap 17). GPLv3. Opis: ss_most.h, docs/MASZYNA.md.
#include "ss_most.h"

#include <string.h>

namespace ss {

Most::Most() {
  memset(st_, 0, sizeof(st_));
  st_[10] = st_[11] = 0xFF;  // brak czujnika ciśnienia, dopóki Maszyna nie powie inaczej
  st_[16] = st_[17] = 0xFF;  // brak fixu GPS płytki
}

int Most::fromNavigator(const uint8_t* d, size_t n, uint32_t nowMs, CanFrame out[2]) {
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
  return 2;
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
  } else {
    return false;
  }
  canSeen_ = true;
  lastCanMs_ = nowMs;
  return true;
}

bool Most::linkOk(uint32_t nowMs) const { return canSeen_ && nowMs - lastCanMs_ <= MOST_LINK_MS; }

size_t Most::statusFrame(uint32_t nowMs, uint8_t out[26]) {
  if (!navSeen_ || nowMs - lastNavMs_ > MOST_NAV_MS) return 0;
  out[0] = 0x80;
  out[1] = 0x81;
  out[2] = MOST_SOURCE;
  out[3] = MOST_PGN_STATUS;
  out[4] = 20;
  memcpy(out + 5, st_, 20);
  if (linkOk(nowMs)) out[6] |= 1;
  else out[6] &= (uint8_t)~1u;
  uint32_t sum = 0;
  for (int i = 2; i < 25; i++) sum += out[i];
  out[25] = (uint8_t)sum;
  return 26;
}

float pradJakAcs(int adc) {
  // ACS712-30A w AIO: |775 - adc| * 0,5 ≈ 10,2 na 1 A. SO: 60 mV/A / 3,226 mV na krok = 18,6 kroku na 1 A.
  if (adc < 0) adc = 0;
  float v = adc * 0.55f;
  return v > 255.0f ? 255.0f : v;
}

}  // namespace ss
