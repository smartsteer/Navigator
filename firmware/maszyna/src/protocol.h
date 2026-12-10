// Protokół opryskiwacza SmartSteer — strona płytki Maszyna (opis: docs/MASZYNA.md).
// Ten sam układ bajtów co composeApp/.../core/sprayer/SprayerProtocol.kt (Navigator).
// Czysty C++ bez Arduino — testowany na komputerze (firmware/maszyna/test).
// Ramka AgOpenGPS: 0x80 0x81 źródło PGN długość dane CRC; CRC = młodszy bajt sumy od źródła do końca danych.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ss {

const uint8_t PGN_COMMAND = 0xA0;  // 160: Navigator -> Maszyna
const uint8_t PGN_STATUS = 0xA1;   // 161: Maszyna -> Navigator
const uint8_t SOURCE_MACHINE = 0x7E;
const uint8_t PGN_PANEL_REPORT = 0xA2;   // 162: panel (BLE) → Navigator
const uint8_t PGN_PANEL_DISPLAY = 0xA3;  // 163: Navigator → panel (BLE)
const uint32_t CAN_PANEL_REPORT = 0x385;   // Maszyna → Ster: dane PGN 162 (8 bajtów)
const uint32_t CAN_PANEL_DISP_A = 0x386;   // Ster → Maszyna: bajty 0–7 PGN 163
const uint32_t CAN_PANEL_DISP_B = 0x387;   // Ster → Maszyna: bajty 8–11 PGN 163
const size_t PANEL_REPORT_LEN = 8, PANEL_DISPLAY_LEN = 12;
const uint32_t PANEL_LINK_MS = 1000;
const int MAX_SECTIONS = 13;
const uint32_t FAILSAFE_MS = 500;

const uint32_t CAN_CMD = 0x300;
const uint32_t CAN_VALVE = 0x301;
const uint32_t CAN_MOTOR = 0x302;   // Ster → Maszyna: licznik, moc silnika 15 A (int8 %)
const uint32_t CAN_FLOW = 0x380;
const uint32_t CAN_STATE = 0x381;
const uint32_t CAN_GPS = 0x383;
const uint32_t CAN_EXTRA = 0x384;   // Maszyna → Ster: bajty 20–23 PGN 161 (prąd silnika, prąd lamp, tryb)
const size_t STATUS_LEN = 24;       // dane PGN 161 (starsze: 16 / 20)
const size_t STATUS_FRAME = STATUS_LEN + 6;

const uint8_t FAULT_MAIN = 1, FAULT_REG = 2, FAULT_LIGHTS = 4, FAULT_SUPPLY = 8;

struct Command {
  uint8_t counter = 0;
  bool mainOpen = false;
  bool lights = false;
  bool threePin = true;
  bool motor = false;         // bit3: zawór z silniczkiem (krańcówka albo stop po prądzie) — tylko płytka Lite
  uint16_t sections = 0;      // bit0 = sekcja 1
  uint8_t sectionCount = 1;   // 1–13
  uint16_t twoPinDriveMs = 3000;
  int16_t regPulseMs = 0;     // + więcej cieczy, − mniej; raz na licznik
  int8_t motorPct = 0;        // bajt 8 (opcjonalny): silnik 15 A −100…100 %, brak bajtu = 0 (stop)
};

struct Status {
  uint8_t counter = 0;
  bool linkOk = true;
  bool mainOpen = false;
  bool lights = false;
  bool failsafe = false;
  uint32_t pulseCount = 0;
  uint32_t pulsePeriodUs = 0;    // 0 = brak impulsów od 2 s
  int32_t pressureCentiBar = -1; // −1 = brak czujnika
  uint16_t sectionFaults = 0;
  uint8_t faults = 0;
  uint8_t supplyDeciVolts = 0;
  int32_t speedCentiKmh = -1;    // −1 = brak fixu GPS płytki
  uint8_t sats = 0;
  uint8_t fix = 0;
  int32_t motorDeciAmps = -1;    // prąd silnika 15 A ×0,1 A, −1 = brak pomiaru (Lite)
  int32_t lampDeciAmps = -1;     // prąd lamp ×0,1 A, −1 = brak pomiaru
  bool aogMode = false;          // sekcje sterowane z AgOpenGPS (PGN 239 przez Wi‑Fi)
};

uint8_t crc(const uint8_t* frame, size_t total);
// Bajty 0–7 PGN 160 → Command. false, gdy za krótkie albo liczba sekcji poza 1–13.
bool decodeCommand(const uint8_t* d, size_t n, Command& c);
// STATUS_LEN (24) bajtów danych PGN 161.
void encodeStatusData(const Status& s, uint8_t out[STATUS_LEN]);
// Pełna ramka PGN 161 (STATUS_FRAME = 30 bajtów). Zwraca długość.
size_t buildStatusFrame(const Status& s, uint8_t out[STATUS_FRAME]);

// CAN (Ster ↔ Maszyna): 0x300 = bajty 0–5 PGN 160, 0x301 = licznik + impuls zaworu regulacyjnego.
bool decodeCanCmd(const uint8_t* d, uint8_t len, Command& c);  // ustawia wszystko poza regPulseMs
bool decodeCanValve(const uint8_t* d, uint8_t len, uint8_t& counter, int16_t& pulseMs);
void encodeCanFlow(const Status& s, uint8_t out[8]);   // 0x380: bajty 2–9 PGN 161
void encodeCanState(const Status& s, uint8_t out[8]);  // 0x381
void encodeCanGps(const Status& s, uint8_t out[4]);    // 0x383: bajty 16–19 PGN 161
void encodeCanExtra(const Status& s, uint8_t out[4]);  // 0x384: bajty 20–23 PGN 161
bool decodeCanMotor(const uint8_t* d, uint8_t len, uint8_t& counter, int8_t& pct);

// Panel przełączników (etap 22d): ostatni raport z BLE → PGN 162 z bitem „połączony” (bajt 1 bit7).
class PanelRelay {
 public:
  void report(const uint8_t* d, size_t n, uint32_t nowMs);  // zapis z BLE (8 bajtów)
  void disconnected() { connected_ = false; }
  bool everSeen() const { return seen_; }
  // Dane PGN 162 do Navigatora; bit „połączony” = raport w ostatniej 1 s i połączenie BLE trwa.
  void data(uint32_t nowMs, uint8_t out[PANEL_REPORT_LEN]) const;
  size_t frame(uint32_t nowMs, uint8_t out[PANEL_REPORT_LEN + 6]) const;
  // PGN 163 z Navigatora (albo z CAN w dwóch częściach) → do wysłania panelowi.
  void display(const uint8_t* d, size_t n);
  bool canDisplayPart(uint32_t id, const uint8_t* d, uint8_t len);  // true = komplet (A potem B)
  const uint8_t* displayData() const { return disp_; }
  bool displayFresh() { bool f = dispNew_; dispNew_ = false; return f; }
  const uint8_t* raw() const { return rep_; }   // ostatni raport z BLE (bez bitu „połączony”)
  uint32_t lastMs() const { return lastMs_; }

 private:
  uint8_t rep_[PANEL_REPORT_LEN] = {0};
  uint8_t disp_[PANEL_DISPLAY_LEN] = {0};
  uint8_t partA_[8] = {0};
  bool haveA_ = false, dispNew_ = false, seen_ = false, connected_ = false;
  uint32_t lastMs_ = 0;
};

// Składanie ramek ze strumienia (USB / Bluetooth): bajt po bajcie.
class FrameParser {
 public:
  // true = kompletna ramka z poprawnym CRC jest w pgn()/data()/length().
  bool feed(uint8_t b);
  uint8_t pgn() const { return buf_[3]; }
  uint8_t source() const { return buf_[2]; }
  const uint8_t* data() const { return buf_ + 5; }
  uint8_t length() const { return buf_[4]; }
  uint32_t crcErrors() const { return crcErrors_; }

 private:
  uint8_t buf_[261];
  size_t pos_ = 0;
  uint32_t crcErrors_ = 0;
};

}  // namespace ss
