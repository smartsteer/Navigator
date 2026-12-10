// Tryb „Hydraulika” płytki Maszyna (etap 23b): sterowanie zaworami hydrauliki belki panelem przez BLE, bez Navigatora.
// Opis: hardware/hydraulika/README.md. Czysty C++ — testy w test/. GPLv3.
//
// Panel hydrauliki wysyła ten sam raport co panel oprysku (PGN 162, 8 bajtów, bit13 = panel hydrauliki):
// dźwignia funkcji f w górę = cewka A, w dół = cewka B; bajt 4 bit0 = przycisk HYDR. AKTYWNA, bit4 = STOP.
// Płytka odsyła dane PGN 163: dioda funkcji zielona, gdy pracuje; „START” (bit0) = hydraulika aktywna.
#pragma once
#include <stdint.h>

#include "machine.h"

namespace ss {

const int HYD_FUNCTIONS = 13;              // dźwigni w raporcie (panel ma 12, 13. = zapas)
const uint32_t HYD_LINK_MS = 300;          // bez raportu tyle → wszystkie zawory zamknięte, hydraulika nieaktywna
const uint32_t HYD_IDLE_MS = 60000;        // aktywna bez ruchu tyle → sama się wyłącza

class Hydraulics {
 public:
  Hydraulics();
  // Funkcja f (0–12) → mostek płytki (0–15, −1 = nieużywana). Domyślnie funkcja k = wyjścia sekcji k+1 (kostka A).
  void setMap(int f, int bridge);
  int mapOf(int f) const { return map_[f]; }
  // Raport panelu (8 bajtów) — wywoływać przy każdym nowym raporcie z BLE.
  void report(const uint8_t r[8], uint32_t nowMs);
  // Stan mostków (16) na teraz. Co ~10 ms.
  void tick(uint32_t nowMs, Drive drives[BRIDGES]);
  bool active() const { return active_; }
  uint16_t moving() const { return moving_; }
  // Dane PGN 163 (12 bajtów) dla panelu.
  void display(uint8_t out[12]) const;

 private:
  int8_t map_[HYD_FUNCTIONS];
  uint16_t up_ = 0, down_ = 0, moving_ = 0;
  bool active_ = false, button_ = false, seen_ = false;
  uint32_t lastRxMs_ = 0, lastMoveMs_ = 0;
};

}  // namespace ss
