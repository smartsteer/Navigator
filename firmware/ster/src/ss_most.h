// Mostek Navigator (UDP) <-> płytka Maszyna (CAN2) w firmware płytki Ster — etap 17. GPLv3.
// Układ bajtów: docs/MASZYNA.md (PGN 160/161, CAN 0x300/0x301/0x380/0x381/0x383).
// Czysty C++ bez Arduino — testowany na komputerze (firmware/ster/test).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ss {

const uint8_t MOST_PGN_COMMAND = 0xA0;  // 160
const uint8_t MOST_PGN_STATUS = 0xA1;   // 161
const uint8_t MOST_SOURCE = 0x7E;       // jak płytka Maszyna — Navigator czyta tak samo
const uint32_t MOST_CAN_CMD = 0x300, MOST_CAN_VALVE = 0x301, MOST_CAN_MOTOR = 0x302;
const uint32_t MOST_CAN_FLOW = 0x380, MOST_CAN_STATE = 0x381, MOST_CAN_GPS = 0x383, MOST_CAN_EXTRA = 0x384;
const int MOST_STATUS_LEN = 24, MOST_FRAME = MOST_STATUS_LEN + 6;
const uint8_t MOST_PGN_PANEL_REPORT = 0xA2, MOST_PGN_PANEL_DISPLAY = 0xA3;  // panel przełączników (22d)
const uint32_t MOST_CAN_PANEL_REPORT = 0x385, MOST_CAN_PANEL_A = 0x386, MOST_CAN_PANEL_B = 0x387;
const int MOST_PANEL_FRAME = 8 + 6;
const uint8_t MOST_PGN_SPREADER_CMD = 0xA4, MOST_PGN_SPREADER_STATUS = 0xA5;  // rozsiewacz (20c): PGN 164 / 165
const uint32_t MOST_CAN_SPREADER_CMD = 0x303, MOST_CAN_SPREADER_STATUS = 0x382;
const int MOST_SPREADER_FRAME = 4 + 6;
const uint32_t MOST_LINK_MS = 500;      // ramki z Maszyny w tym czasie = „łączność”
const uint32_t MOST_NAV_MS = 2000;      // stan wysyłamy, dopóki Navigator wysyła polecenia

struct CanFrame {
  uint32_t id;
  uint8_t len;
  uint8_t data[8];
};

class Most {
 public:
  Most();
  // Dane PGN 160 (bez nagłówka i CRC). Zwraca liczbę ramek CAN do wysłania (0, 2 albo 3 — z bajtem silnika 15 A) w out.
  int fromNavigator(const uint8_t* d, size_t n, uint32_t nowMs, CanFrame out[3]);
  // Ramka CAN z płytki Maszyna. true = rozpoznana.
  bool fromCan(uint32_t id, const uint8_t* d, uint8_t len, uint32_t nowMs);
  // Pełna ramka PGN 161 (MOST_FRAME = 30 bajtów) do Navigatora. 0 = nic nie wysyłać (Navigator milczy).
  size_t statusFrame(uint32_t nowMs, uint8_t out[MOST_FRAME]);
  bool linkOk(uint32_t nowMs) const;
  // PGN 163 (dane, 12 bajtów) → 2 ramki CAN 0x386 / 0x387 do płytki Maszyna (dalej BLE do panelu).
  int panelDisplay(const uint8_t* d, size_t n, CanFrame out[2]);
  // PGN 162 do Navigatora z ostatniej ramki CAN 0x385 (0 = panel jeszcze nie widziany / Maszyna milczy).
  size_t panelFrame(uint32_t nowMs, uint8_t out[MOST_PANEL_FRAME]);
  // PGN 164 (zasuwy rozsiewacza, dane 4–6 bajtów) → CAN 0x303. false = za krótkie.
  bool spreaderFromNavigator(const uint8_t* d, size_t n, uint32_t nowMs, CanFrame& out);
  // PGN 165 do Navigatora z ostatniej ramki CAN 0x382 (0 = Maszyna jeszcze nie odpowiedziała / Navigator milczy).
  size_t spreaderFrame(uint32_t nowMs, uint8_t out[MOST_SPREADER_FRAME]);

 private:
  uint8_t st_[MOST_STATUS_LEN];
  uint8_t panel_[8];
  bool panelSeen_ = false;
  uint8_t spr_[4];
  bool sprSeen_ = false;
  bool canSeen_ = false, navSeen_ = false;
  uint32_t lastCanMs_ = 0, lastNavMs_ = 0;
};

// Prąd silnika z wyjścia SO DRV8701E (60 mV/A, ADC 10 bit 3,3 V) w jednostkach jak ACS712 w AIO
// (≈ 10 na 1 A), żeby próg „Current” z AgOpenGPS/Navigatora działał tak samo. Wynik 0–255.
float pradJakAcs(int adc);

}  // namespace ss
