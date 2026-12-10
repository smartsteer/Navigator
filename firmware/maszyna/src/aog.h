// Tryb zgodny z AgOpenGPS (etap 18b): płytka Maszyna jako „moduł maszyny” AgIO przez Wi‑Fi (UDP 8888 → 9999).
// Sekcje z PGN 239 (relayLo / relayHi), odpowiedź na „hello” (PGN 200) i skan podsieci (PGN 202).
// Na podstawie AgOpenGPS (© Brian Tischler i współtwórcy, GPLv3), plik ArduinoModules/UDP/Machine_UDP_v5/Machine_UDP_v5.ino
// z github.com/AgOpenGPS-Official/Boards (układ bajtów ramek i odpowiedzi). Czysty C++ — testy w test/.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "protocol.h"

namespace ss {

const uint8_t AOG_SOURCE_APP = 0x7F;    // AgIO / AgOpenGPS
const uint8_t AOG_SOURCE_MACHINE = 123; // moduł maszyny
const uint32_t AOG_ACTIVE_MS = 1000;    // PGN 239 w tym czasie = AgOpenGPS steruje
const uint32_t AOG_NAVIGATOR_MS = 1000; // Navigator ma pierwszeństwo, jeśli mówił w tym czasie

class AogMachine {
 public:
  // Pełny pakiet UDP. Zwraca długość odpowiedzi w reply (0 = brak). myIp = adres płytki (x.x.x.123).
  size_t udp(const uint8_t* p, size_t n, uint32_t nowMs, const uint8_t myIp[4], const uint8_t srcIp[4], uint8_t reply[16]);
  bool active(uint32_t nowMs) const { return seen_ && nowMs - last239Ms_ <= AOG_ACTIVE_MS; }
  // Polecenie dla Machine: ustawienia zaworów z ostatniego polecenia Navigatora (base), sekcje z AgOpenGPS.
  // Zawór główny otwarty, gdy jakakolwiek sekcja włączona. Impulsy zaworu regulacyjnego: brak (Rate Control — etap 21).
  Command command(const Command& base) const;
  uint16_t relays() const { return relays_; }
  uint8_t counter() const { return counter_; }
  float speedKmh() const { return speedKmh_; }

 private:
  bool seen_ = false;
  uint32_t last239Ms_ = 0;
  uint16_t relays_ = 0;
  uint8_t counter_ = 0;
  float speedKmh_ = 0;
};

}  // namespace ss
