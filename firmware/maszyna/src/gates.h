// Zasuwy rozsiewacza na płytce Maszyna (etap 20c): PGN 164 → siłowniki zasuw L/P na mostkach, położenie, PGN 165.
// Protokół: docs/MASZYNA.md („Rozsiewacz — zasuwy”), strona Navigatora: core/spreader/Spreader.kt.
// Czysty C++ bez Arduino — testy w test/. GPLv3.
//
// Siłownik zasuwy = silnik DC (np. siłownik liniowy 12 V z krańcówkami), mostek A = otwieraj, B = zamykaj, stop = hamowanie.
// Położenie:
//  - z czujnika (potencjometr siłownika, napięcie kalibrowane 0 % / 100 %), albo
//  - bez czujnika: z czasu pracy (pełny skok w ms) — po starcie najpierw zamknięcie do oporu („bazowanie”),
//    na końcach dojazd z zapasem (krańcówka), płytka Lite kończy ruch po prądzie (krańcówka rozłączyła / blokada).
// Brak PGN 164 przez 0,5 s → obie zasuwy zamykane. Mostki zasuw są zajęte, dopóki płytka dostaje PGN 164;
// po PGN 160 (powrót do opryskiwacza) zasuwy są zamykane i dopiero potem mostki wracają do sekcji.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "machine.h"

namespace ss {

const uint8_t PGN_SPREADER_CMD = 0xA4;     // 164: Navigator → Maszyna
const uint8_t PGN_SPREADER_STATUS = 0xA5;  // 165: Maszyna → Navigator
const uint32_t CAN_SPREADER_CMD = 0x303;   // Ster → Maszyna: bajty 0–5 PGN 164
const uint32_t CAN_SPREADER_STATUS = 0x382;  // Maszyna → Ster: bajty 0–3 PGN 165
const size_t SPREADER_STATUS_LEN = 4, SPREADER_STATUS_FRAME = SPREADER_STATUS_LEN + 6;

const uint32_t GATE_FAILSAFE_MS = 500;
const uint32_t GATE_BRAKE_MS = 150;        // hamowanie po każdym zatrzymaniu (i przed zmianą kierunku)
const float GATE_DEADBAND = 1.0f;          // % — mniejsza odchyłka nie rusza siłownika
const uint32_t GATE_OVERRUN_MIN_MS = 1000; // bez czujnika: dojazd za koniec skoku (krańcówka), min. tyle, albo 20 % skoku
const uint32_t GATE_STALL_MS = 1500;       // czujnik: ruch bez zmiany położenia tyle = blokada
const uint32_t GATE_SENSOR_AGE_MS = 500;   // odczyt czujnika starszy = brak

struct GateConfig {
  int8_t bridge = -1;        // mostek (numeracja logiki 0–15, jak Machine), −1 = brak
  uint32_t strokeMs = 8000;  // pełny skok 0 → 100 % (siłownik bez czujnika)
  bool sensor = false;       // czujnik położenia podłączony
  float v0 = 0.5f, v100 = 4.5f;  // napięcie czujnika przy zamkniętej / całkiem otwartej
  // Siłownik przez 2 przekaźniki w wiązce (domyślnie): mostek zasila tylko cewki, więc prąd mostka nie mówi nic
  // o siłowniku — koniec ruchu wyłącznie z czasu / czujnika. false = siłownik wprost na mostku (do 2 A).
  bool relay = true;
};

// PGN 164 (dane 0–3 albo 0–5, ten sam układ w CAN 0x303). false = za krótkie.
bool decodeSpreaderCommand(const uint8_t* d, size_t n, uint8_t& counter, float& leftPct, float& rightPct);

class Gates {
 public:
  Gates();  // domyślnie lewa = mostek sekcji 1, prawa = mostek sekcji 2 (kostka A, piny 1–4)
  GateConfig cfg[2];

  bool command(const uint8_t* d, size_t n, uint32_t nowMs);  // PGN 164 / CAN 0x303
  void release(uint32_t nowMs);                              // przyszło PGN 160 — opryskiwacz
  void sensorVolts(int g, float volts, uint32_t nowMs);
  void current(int bridge, uint16_t mA, uint32_t nowMs);     // tylko płytka Lite
  void driverFault(int g, bool fault);                       // nFAULT mostka (pełna płytka)
  // Co ~10 ms. Gdy owns(), nadpisuje stan mostków zasuw.
  void tick(uint32_t nowMs, Drive drives[BRIDGES]);

  bool owns() const;               // mostki zasuw sterowane przez zasuwy, nie przez sekcje
  bool isGateBridge(int b) const { return b >= 0 && (b == cfg[0].bridge || b == cfg[1].bridge); }
  bool active() const { return active_; }
  bool failsafe() const { return failsafe_; }
  bool linkOk() const { return active_ && !failsafe_; }
  float position(int g) const { return g_[g].pos; }  // % (szacowane bez czujnika), −1 = nieznane
  float targetOf(int g) const { return g_[g].target; }
  int8_t direction(int g) const { return g_[g].dir; }
  bool error(int g) const;
  bool homed(int g) const { return g_[g].homed; }
  uint8_t counter() const { return counter_; }

  void statusData(uint8_t out[SPREADER_STATUS_LEN]) const;
  size_t statusFrame(uint8_t out[SPREADER_STATUS_FRAME]) const;

 private:
  struct G {
    float pos = -1, target = 0, startPos = 0, stallRef = 0;
    int8_t dir = 0;
    bool homed = false, overrun = false, err = false, drvFault = false;
    bool sensorOk = false;
    float sensorPos = -1;
    uint32_t sensorMs = 0, moveStart = 0, brakeUntil = 0, overrunUntil = 0, stallMs = 0;
    bool braking = false;
    // prąd (Lite)
    bool hasI = false, seenI = false, low = false, lim = false;
    uint32_t lowSince = 0, limSince = 0;
  };
  bool sensorUsable(int g, uint32_t nowMs) const;
  void stepGate(int g, uint32_t nowMs, uint32_t dtMs);
  void start(G& s, int8_t dir, uint32_t nowMs);
  void stop(G& s, uint32_t nowMs);

  G g_[2];
  uint8_t counter_ = 0;
  bool active_ = false, failsafe_ = true, released_ = false;
  uint32_t lastCmdMs_ = 0, releaseMs_ = 0, lastTickMs_ = 0;
  bool ticked_ = false;
};

}  // namespace ss
