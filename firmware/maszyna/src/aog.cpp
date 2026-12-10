// Tryb zgodny z AgOpenGPS (etap 18b). Opis: aog.h. GPLv3.
// Na podstawie AgOpenGPS (© Brian Tischler i współtwórcy, GPLv3), plik ArduinoModules/UDP/Machine_UDP_v5/Machine_UDP_v5.ino.
#include "aog.h"

namespace ss {

static size_t finish(uint8_t* f, size_t total) {
  f[total - 1] = crc(f, total);
  return total;
}

size_t AogMachine::udp(const uint8_t* p, size_t n, uint32_t nowMs, const uint8_t myIp[4], const uint8_t srcIp[4],
                       uint8_t reply[16]) {
  if (n < 5 || p[0] != 0x80 || p[1] != 0x81 || p[2] != AOG_SOURCE_APP) return 0;
  uint8_t pgn = p[3];
  if (pgn == 239 && n >= 13) {  // dane maszyny: [5] zawrót, [6] prędkość ×10 km/h, [7] podnośnik, [8] ścieżki, [11] / [12] sekcje
    speedKmh_ = p[6] / 10.0f;
    relays_ = (uint16_t)(p[11] | (p[12] << 8));
    seen_ = true;
    last239Ms_ = nowMs;
    counter_++;
    return 0;
  }
  if (pgn == 200) {  // hello z AgIO → hello modułu maszyny ze stanem sekcji
    const uint8_t h[11] = {0x80, 0x81, AOG_SOURCE_MACHINE, AOG_SOURCE_MACHINE, 5,
                           (uint8_t)relays_, (uint8_t)(relays_ >> 8), 0, 0, 0, 0};
    for (int i = 0; i < 11; i++) reply[i] = h[i];
    return finish(reply, 11);
  }
  if (pgn == 202 && n >= 7 && p[4] == 3 && p[5] == 202 && p[6] == 202) {  // skan podsieci
    const uint8_t r[13] = {0x80, 0x81, AOG_SOURCE_MACHINE, 203, 7, myIp[0], myIp[1], myIp[2], myIp[3],
                           srcIp[0], srcIp[1], srcIp[2], 0};
    for (int i = 0; i < 13; i++) reply[i] = r[i];
    return finish(reply, 13);
  }
  return 0;
}

Command AogMachine::command(const Command& base) const {
  Command c = base;
  c.counter = counter_;
  uint8_t n = base.sectionCount < 1 ? 1 : (base.sectionCount > MAX_SECTIONS ? MAX_SECTIONS : base.sectionCount);
  c.sectionCount = n;
  c.sections = relays_ & (uint16_t)((1u << n) - 1);
  c.mainOpen = c.sections != 0;
  c.regPulseMs = 0;
  c.motorPct = 0;
  return c;
}

}  // namespace ss
