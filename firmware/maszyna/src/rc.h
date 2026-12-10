// Zgodność z AgOpenGPS Rate Control (etap 21): płytka Maszyna jako moduł „ESP Rate” programu Rate Controller
// (github.com/SK21/AOG_RC) — dawka, przepływ i zawór regulacyjny sterowane z RC, sekcje z RC (PGN 32501).
// Na podstawie AOG_RC (© SK21 i współtwórcy, GPLv3), pliki Modules/ESP32 Rate/RC_ESP32/Receive.ino, Send.ino,
// PID.ino (PIDvalve — regulator znormalizowany) i Rate.ino (UPM z częstotliwości impulsów).
// Ramki RC: 2 bajty PGN (młodszy pierwszy), dane, CRC = suma wszystkich bajtów przed CRC. UDP: moduł słucha 28888,
// wysyła na 29999. Obsługiwany jeden produkt (czujnik 0) i zawór regulacyjny typu „Standard Valve”.
// Czysty C++ — testy w test/. GPLv3.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "protocol.h"

namespace ss {

const uint16_t RC_PORT_IN = 28888, RC_PORT_OUT = 29999;
const uint32_t RC_ACTIVE_MS = 4000;    // 32500 w tym czasie = RC steruje
const uint32_t RC_FLOW_TIMEOUT_MS = 4000;
const uint8_t RC_INO_TYPE = 4;         // „ESP Rate”
const uint16_t RC_INO_ID = 10126;      // wersja SmartSteer (ddmmy jak w RC): 10.12.26

class RateControl {
 public:
  explicit RateControl(uint8_t moduleId = 0) : id_(moduleId) {}
  void setModuleId(uint8_t id) { id_ = id & 0x0F; }
  uint8_t moduleId() const { return id_; }

  // Pakiet UDP z RC. true = rozpoznany i zaakceptowany.
  bool udp(const uint8_t* p, size_t n, uint32_t nowMs);
  bool active(uint32_t nowMs) const { return seen_ && (int32_t)(nowMs - lastMs_) <= (int32_t)RC_ACTIVE_MS; }

  // Przepływomierz: ostatni czas między impulsami (µs, 0 = brak) i licznik impulsów (uint32, przekręca się).
  void flow(uint32_t periodUs, uint32_t pulseCount, uint32_t nowMs);
  // Co ~10 ms: PID wg czasu PIDtime z RC. Zwraca PWM −255…255 (+ = więcej cieczy).
  float step(uint32_t nowMs);
  // Polecenie dla Machine (co 100 ms): sekcje z RC, zawór główny = MasterOn i jakakolwiek sekcja,
  // impuls zaworu regulacyjnego = |PWM|/255 × 100 ms ze znakiem. base: typ zaworów i liczba sekcji z Navigatora.
  Command command(const Command& base);

  // Raporty do RC (pełne pakiety z CRC). Zwracają długość.
  size_t report32400(uint8_t out[15]) const;
  size_t report32401(int32_t pressureCentiBar, uint8_t out[12]) const;
  size_t report32403(const uint8_t mac[6], uint8_t out[29]) const;

  float targetUpm() const { return targetUpm_; }
  float upm() const { return upm_; }
  float pwm() const { return pwm_; }
  bool masterOn() const { return masterOn_; }
  bool autoOn() const { return autoOn_; }
  uint16_t relays() const { return relays_; }

 private:
  uint8_t id_;
  bool seen_ = false;
  uint32_t lastMs_ = 0;
  // 32500
  float targetUpm_ = 0, meterCal_ = 0;
  uint8_t controlType_ = 0;
  bool masterOn_ = false, autoOn_ = false, flowExpected_ = true;
  int16_t manual_ = 0;
  // 32501
  uint16_t relays_ = 0;
  // 32502 (wartości domyślne jak w RC)
  float maxPwm_ = 255, minPwm_ = 0, kp_ = 0.5f, ki_ = 0.0f, deadband_ = 0.015f, brakePoint_ = 20, slowAdjust_ = 30;
  float maxIntegral_ = 0.1f;
  uint32_t pidTimeMs_ = 50;
  // stan
  float hz_ = 0, upm_ = 0, pwm_ = 0, integral_ = 0, refUpm_ = 0;
  bool errPositive_ = true;
  uint32_t lastPid_ = 0, lastPulseMs_ = 0, pulses0_ = 0, pulsesLast_ = 0;
  bool havePulses_ = false;
  uint32_t totalPulses_ = 0;
  uint8_t counter_ = 0;
};

}  // namespace ss
