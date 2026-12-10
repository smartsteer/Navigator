// Logika płytki Maszyna bez Arduino: polecenia, zabezpieczenie 0,5 s, zawory 2/3‑pin / silniczek, zawór regulacyjny.
// Wynik: stan każdego mostka (Drive) → bity dla płytki pełnej (tick: 16 × DRV8962, 48 bitów, 6 × 74HC595)
// albo Lite (tickLite: 15 × DRV8870, 2 bity na mostek, 4 × 74HC595). Testy: firmware/maszyna/test.
//
// Bity rejestrów (hardware/maszyna/kicad/maszyna.py): mostek b → bit 3b = IN_A, 3b+1 = IN_B, 3b+2 = EN.
// Mostki: 0–12 sekcje (kolejność w BRIDGE_SECTION), 13 zawór główny, 14 zawór regulacyjny, 15 rezerwa.
// DRV8962: EN=1 + IN=1 → wyjście +12 V, EN=1 + IN=0 → masa, EN=0 → wyłączone (wysoka impedancja).
#pragma once
#include <stdint.h>

#include "protocol.h"

namespace ss {

const int BRIDGES = 16;
// Mostek 0–12 → sekcja 1–13 (płytka: hardware/maszyna/kicad/maszyna.py BRIDGE_SECTION — dobrane pod ścieżki).
const uint8_t BRIDGE_SECTION[13] = {6, 11, 5, 10, 4, 9, 12, 3, 8, 2, 13, 7, 1};
// Sekcja 1–13 (indeks 0–12) → mostek.
int bridgeOfSection(int sectionIndex);
const int BRIDGE_MAIN = 13;
const int BRIDGE_REG = 14;
const uint32_t SWITCH_GAP_MS = 50;     // sekcje przestawiane kolejno (szczyt prądu)
const uint32_t REG_BRAKE_MS = 100;     // po impulsie silnik zaworu regulacyjnego hamowany
const int32_t REG_MAX_PENDING_MS = 5000;

// Stan mostka niezależny od płytki.
//  A_HIGH: A = +12, B = masa (otwórz 2‑pin / silniczek, sygnał 3‑pin = otwarty)
//  B_HIGH: A = masa, B = +12 (zamknij 2‑pin / silniczek)
//  SIG_LOW: sygnał 3‑pin = zamknięty (pełna: A do masy; Lite: IN1=0 IN2=1 — B w 3‑pin niepodłączone)
//  BRAKE: oba do masy (silnik zaworu hamowany)
enum class Drive : uint8_t { OFF, A_HIGH, B_HIGH, SIG_LOW, BRAKE };

// Płytka Lite (hardware/maszyna-lite/kicad/lite.py): wyjście k = 0–12 sekcja k+1, 13 główny, 14 regulacyjny;
// bity 74HC595: 2k = IN1, 2k+1 = IN2. Mostek (numeracja logiki, jak w pełnej) → wyjście Lite i odwrotnie.
const int LITE_OUTPUTS = 15;
int liteOutputOfBridge(int bridge);
int bridgeOfLiteOutput(int output);
// Kanał multipleksera 74HC4067 z prądem wyjścia Lite k (kanał 10 wolny — zmiana pod ścieżki 2026-11-24).
const uint8_t LITE_MUX_CH[LITE_OUTPUTS] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 15, 11, 12, 13, 14};
uint32_t liteBits(const Drive* drives);  // 16 stanów → 32 bity łańcucha Lite
uint64_t fullBits(const Drive* drives);  // 16 stanów → 48 bitów łańcucha płytki pełnej

// Pomiar prądu (tylko Lite) — progi końca ruchu (hardware/maszyna-lite/README.md, „Jak firmware kończy ruch”).
const uint16_t I_MOVE_MA = 100;     // płynie = silnik/zawór się rusza
const uint16_t I_LOW_MA = 50;       // poniżej = krańcówka rozłączyła / brak obciążenia
const uint16_t I_LIMIT_MA = 1700;   // blisko ograniczenia 2 A = zablokowany / zwarcie
const uint32_t LOW_END_MS = 100;    // tyle bez prądu po ruchu = koniec (krańcówka)
const uint32_t STALL_END_MS = 300;  // tyle na ograniczeniu = koniec (silniczek bez krańcówki)
const uint32_t SHORT_MS = 1000;     // 2‑pin / 3‑pin tyle na ograniczeniu = zwarcie
const uint32_t OPEN_MS = 500;       // ruch bez prądu przez tyle = przerwa
const uint32_t MOTOR_BRAKE_MS = 100;

class Machine {
 public:
  // Polecenie z USB / Bluetooth (pełne PGN 160) albo z CAN (0x300 + osobno 0x301).
  void command(const Command& c, uint32_t nowMs);
  // Impuls zaworu regulacyjnego — wykonywany raz dla danego licznika, zaległe impulsy się sumują.
  void regPulse(uint8_t counter, int16_t ms, uint32_t nowMs);
  // Prąd mostka (tylko płytka Lite, co ~50 ms na wyjście). Bez wywołań — koniec ruchu tylko po czasie (pełna płytka).
  void current(int bridge, uint16_t mA, uint32_t nowMs);
  // Wywoływać często (co ~10 ms). Pełna płytka: stan 48 wyjść rejestrów.
  uint64_t tick(uint32_t nowMs);
  // Płytka Lite: 32 bity łańcucha 4 × 74HC595.
  uint32_t tickLite(uint32_t nowMs);
  Drive drive(int bridge) const { return drives_[bridge]; }

  bool failsafe() const { return failsafe_; }
  bool everCommanded() const { return have_; }
  const Command& last() const { return cmd_; }
  bool mainOpenNow() const { return applied_[BRIDGE_MAIN] == 1; }
  bool lights() const { return have_ && cmd_.lights; }
  int32_t regPendingMs() const { return regPending_; }

  // nFAULT z 74HC165 (bit k = układ k, 0 = błąd) → maski błędów do PGN 161.
  void faults(uint8_t nFault, uint16_t& sectionFaults, uint8_t& machineFaults) const;
  // Płytka Lite: błędy z pomiaru prądu (przerwa / zwarcie) → maski do PGN 161.
  void currentFaults(uint16_t& sectionFaults, uint8_t& machineFaults) const;

 private:
  void step(uint32_t nowMs);
  void startBrake(uint32_t nowMs, uint32_t ms);
  void bridge(uint64_t& bits, int b, bool ina, bool inb, bool en) const;
  bool currentEnd(int b, uint32_t nowMs, bool motor, bool& brake);

  Command cmd_;
  bool have_ = false;
  bool failsafe_ = true;
  uint32_t lastCmdMs_ = 0;
  int lastPulseCounter_ = -1;

  // zawory on/off (mostki 0–13): −1 nieznany (po starcie), 0 zamknięty, 1 otwarty
  int8_t applied_[14] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
  uint32_t driveUntil_[14] = {0};
  bool driving_[14] = {false};
  uint32_t nextSwitchMs_ = 0;
  Drive drives_[BRIDGES] = {};

  // pomiar prądu (Lite)
  bool fb_[14] = {false};          // ten mostek ma pomiar prądu
  uint16_t mA_[14] = {0};
  bool seen_[14] = {false};        // w tym ruchu płynął prąd
  uint32_t driveStart_[14] = {0};
  uint32_t lowSince_[14] = {0}, limitSince_[14] = {0};
  bool low_[14] = {false}, limit_[14] = {false};
  bool knownBefore_[14] = {false}; // poprzedni stan był znany (nie pierwszy ruch po starcie)
  bool fault_[14] = {false};
  uint32_t brakeUntil_[14] = {0};
  bool motorBraking_[14] = {false};

  int32_t regPending_ = 0;   // ms, + otwiera
  int8_t regDir_ = 0;
  uint32_t regBrakeUntil_ = 0;
  bool braking_ = false;
  uint32_t lastTickMs_ = 0;
  bool ticked_ = false;
};

}  // namespace ss
