// Logika panelu przełączników SmartSteer (etap 22d) bez Arduino — testy w firmware/panel/test. GPLv3.
// Ramki: docs/MASZYNA.md (PGN 162 raport panelu, PGN 163 wyświetlanie). Piny i ekspandery: hardware/panel/kicad/README.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace panel {

const int SECTIONS = 13;
const int LED_CHANNELS = 45;  // 14 diod RGB (13 sekcji + stan) + pierścień START, kolejno R, G, B

// Wejścia z 4 × TCA9534 (0x20…0x23), bit (8 × ekspander + nóżka): 0 = zwarte do masy.
// Sekcja k (1–13): w górę = bit 2(k−1), w dół = bit 2(k−1)+1; AUTO = 26, ŚWIATŁO = 27.
const int IN_AUTO = 26, IN_LIGHTS = 27;  // panel hydrauliki: na wejściu 26 przycisk STOP

struct Inputs {
  uint32_t raw = 0xFFFFFFFF;  // stan nóżek ekspanderów (1 = rozwarte)
  bool start = false;         // START/STOP wciśnięty
  bool rollerPress = false;
};

// Dane PGN 162 (8 bajtów). Bit „połączony” ustawia płytka Maszyna, nie panel.
void buildReport(const Inputs& in, int8_t rollerSteps, int batteryPct, uint8_t counter, bool hydraulic, uint8_t out[8]);

// Dekoder kwadraturowy rollera (dwa zatrzaski Halla): 4 zmiany = 1 krok; kierunek A przed B = +.
class Roller {
 public:
  void feed(bool a, bool b);
  int8_t steps() const { return (int8_t)(steps_ & 0xFF); }

 private:
  int state_ = -1;
  int sub_ = 0;
  int32_t steps_ = 0;
};

// 6 × AA alkaliczne: 9,0 V = 100 %, 6,0 V = 0 % (liniowo, zaokrąglenie w dół do 5 %).
int batteryPct(float volts);
// Napięcie baterii z ADC: dzielnik 1 M / 220 k.
inline float batteryVolts(float adcVolts) { return adcVolts * (1000.0f + 220.0f) / 220.0f; }

enum Led : uint8_t { OFF = 0, GREEN = 1, YELLOW = 2, RED = 3 };

struct Display {
  Led leds[SECTIONS] = {};
  bool running = false, autoRate = true, lights = false, alarm = false;
  uint8_t brightness = 100;
  uint16_t targetLha = 0, actualLha = 0;
  int16_t pressureDeci = -1;  // ×0,1 bar, −1 = brak
  int16_t tankPct = -1;
};

// Dane PGN 163 (12 bajtów) → Display. false = za krótkie.
bool decodeDisplay(const uint8_t* d, size_t n, Display& out);

enum class Link : uint8_t { CONNECTED, SEARCHING, PAIRING };

// Jasności kanałów IS31FL3236A (0–255) dla wszystkich 45 kanałów. blink = faza migania (2 Hz).
// Bez połączenia diody sekcji zgaszone (stan nieznany), dioda stanu: niebieska miga (szuka) / biała miga (parowanie),
// zielona (połączony), żółta przy słabej baterii (< 15 %). Pierścień START: zielony = oprysk, czerwony = stop.
// Panel hydrauliki (hydraulic): pierścień przycisku HYDR. AKTYWNA żółty, gdy hydraulika aktywna, zgaszony — nieaktywna.
void ledPwm(const Display& d, Link link, int batteryPct, bool blink, uint8_t out[LED_CHANNELS], bool hydraulic = false);

}  // namespace panel
