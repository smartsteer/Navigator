// Tryb „Hydraulika” (etap 23b). Opis: hydraulics.h. GPLv3.
#include "hydraulics.h"

#include <string.h>

namespace ss {

Hydraulics::Hydraulics() {
  for (int f = 0; f < HYD_FUNCTIONS; f++) map_[f] = (int8_t)bridgeOfSection(f);
}

void Hydraulics::setMap(int f, int bridge) {
  if (f < 0 || f >= HYD_FUNCTIONS) return;
  map_[f] = (int8_t)((bridge >= 0 && bridge < BRIDGES) ? bridge : -1);
}

void Hydraulics::report(const uint8_t r[8], uint32_t nowMs) {
  uint16_t up = (uint16_t)(r[0] | (r[1] << 8)) & 0x1FFF;
  uint16_t down = (uint16_t)(r[2] | (r[3] << 8)) & 0x1FFF;
  bool button = r[4] & 1;
  if (r[4] & 0x10) active_ = false;  // STOP panelu hydrauliki
  bool levers = (up | down) != 0;
  if (button && !button_) {
    // HYDR. AKTYWNA: włącza tylko, gdy żadna dźwignia nie jest trzymana; ponowne naciśnięcie = STOP
    if (active_) active_ = false;
    else if (!levers) { active_ = true; lastMoveMs_ = nowMs; }
  }
  button_ = button;
  if ((up != up_ || down != down_) && levers) lastMoveMs_ = nowMs;
  up_ = up;
  down_ = down;
  lastRxMs_ = nowMs;
  seen_ = true;
}

void Hydraulics::tick(uint32_t nowMs, Drive drives[BRIDGES]) {
  for (int b = 0; b < BRIDGES; b++) drives[b] = Drive::OFF;
  moving_ = 0;
  // różnica ze znakiem: raport z BLE może mieć czas o kilka ms późniejszy niż „teraz” pętli
  if (!seen_ || (int32_t)(nowMs - lastRxMs_) > (int32_t)HYD_LINK_MS) {  // utrata łączności z panelem
    active_ = false;
    up_ = down_ = 0;
    return;
  }
  if (active_ && (up_ | down_) == 0 && (int32_t)(nowMs - lastMoveMs_) > (int32_t)HYD_IDLE_MS) active_ = false;
  if (!active_) return;
  for (int f = 0; f < HYD_FUNCTIONS; f++) {
    bool u = up_ & (1u << f), d = down_ & (1u << f);
    if (u == d || map_[f] < 0) continue;  // oba kierunki naraz = nic (blokada)
    drives[map_[f]] = u ? Drive::A_HIGH : Drive::B_HIGH;
    moving_ |= (uint16_t)(1u << f);
  }
}

void Hydraulics::display(uint8_t out[12]) const {
  memset(out, 0, 12);
  uint32_t bits = 0;
  for (int f = 0; f < HYD_FUNCTIONS; f++)
    if (moving_ & (1u << f)) bits |= 1u << (2 * f);  // zielona = pracuje
  for (int k = 0; k < 4; k++) out[k] = (uint8_t)(bits >> (8 * k));
  out[4] = active_ ? 1 : 0;
  out[5] = 100;
  out[10] = out[11] = 0xFF;
}

}  // namespace ss
