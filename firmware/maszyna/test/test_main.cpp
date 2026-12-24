// Testy logiki firmware płytki Maszyna na komputerze (bez ESP32):
//   g++ -std=c++17 -Wall -Wextra -I ../src ../src/*.cpp test_main.cpp -o t && ./t
// Wektory ramek wspólne z Navigatorem: composeApp/src/commonTest/.../sprayer/SprayerFirmwareVectorTest.kt
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aog.h"
#include "gates.h"
#include "hydraulics.h"
#include "rc.h"
#include "machine.h"
#include "protocol.h"
#include "sensors.h"

using namespace ss;

static int fails = 0, checks = 0;
#define CHECK(c)                                                    \
  do {                                                              \
    checks++;                                                       \
    if (!(c)) {                                                     \
      fails++;                                                      \
      printf("BŁĄD %s:%d: %s\n", __FILE__, __LINE__, #c);           \
    }                                                               \
  } while (0)

static bool bit(uint64_t bits, int b, int k) { return (bits >> (3 * b + k)) & 1; }
static bool en(uint64_t bits, int b) { return bit(bits, b, 2); }
static bool ina(uint64_t bits, int b) { return bit(bits, b, 0); }
static int S(int section) { return bridgeOfSection(section - 1); }  // sekcja 1–13 → mostek
static bool inb(uint64_t bits, int b) { return bit(bits, b, 1); }

// Ramka z Navigatora: SprayerCommand(5, mainOpen, sekcje 1 i 3 z 3, 3‑pin, lampy, 2,5 s, impuls −120 ms)
static const uint8_t CMD_FRAME[] = {0x80, 0x81, 0x7F, 0xA0, 0x08, 0x05, 0x07, 0x05, 0x00, 0x03, 0x19, 0x88, 0xFF, 0xDB};

static void testProtocol() {
  FrameParser p;
  int got = 0;
  // śmieci przed ramką i ramka z błędnym CRC
  const uint8_t junk[] = {0x00, 0x80, 0x80, 0x81, 0x7F, 0xA0, 0x08, 1, 2, 3, 4, 3, 6, 7, 8, 0x00};
  for (uint8_t b : junk) got += p.feed(b);
  CHECK(got == 0);
  CHECK(p.crcErrors() == 1);
  for (uint8_t b : CMD_FRAME) got += p.feed(b);
  CHECK(got == 1);
  CHECK(p.pgn() == PGN_COMMAND);
  Command c;
  CHECK(decodeCommand(p.data(), p.length(), c));
  CHECK(c.counter == 5 && c.mainOpen && c.lights && c.threePin);
  CHECK(c.sections == 0x5 && c.sectionCount == 3);
  CHECK(c.twoPinDriveMs == 2500 && c.regPulseMs == -120);
  uint8_t bad[8] = {1, 1, 0xFF, 0xFF, 14, 0, 0, 0};
  CHECK(!decodeCommand(bad, 8, c));
  bad[4] = 2;
  CHECK(decodeCommand(bad, 8, c));
  CHECK(c.sections == 0x3);  // maska przycięta do liczby sekcji
  CHECK(c.twoPinDriveMs == 3000);

  Status s;
  s.counter = 9; s.mainOpen = true; s.pulseCount = 0x01020304; s.pulsePeriodUs = 23529;
  s.pressureCentiBar = 312; s.sectionFaults = 0x0102; s.faults = FAULT_REG; s.supplyDeciVolts = 138;
  s.speedCentiKmh = 815; s.sats = 11; s.fix = 2;
  s.motorDeciAmps = 123; s.lampDeciAmps = 87; s.aogMode = true;
  uint8_t f[30];
  CHECK(buildStatusFrame(s, f) == 30);
  // ten sam wektor co SprayerFirmwareVectorTest.statusFrame24FromFirmwareParses (Navigator)
  const uint8_t want[30] = {0x80, 0x81, 0x7E, 0xA1, 0x18, 0x09, 0x03, 0x04, 0x03, 0x02, 0x01, 0xE9, 0x5B, 0x00, 0x00,
                            0x38, 0x01, 0x02, 0x01, 0x02, 0x8A, 0x2F, 0x03, 0x0B, 0x02, 0x7B, 0x00, 0x57, 0x01, 0x00};
  uint8_t w[30];
  memcpy(w, want, 30);
  w[29] = crc(w, 30);
  CHECK(memcmp(f, w, 30) == 0);
  printf("ramka PGN 161:");
  for (int i = 0; i < 30; i++) printf(" %02X", f[i]);
  printf("\n");
  Status none;
  uint8_t d[STATUS_LEN];
  encodeStatusData(none, d);
  CHECK(d[10] == 0xFF && d[11] == 0xFF && d[16] == 0xFF && d[17] == 0xFF);
  CHECK(d[20] == 0xFF && d[21] == 0xFF && d[22] == 0xFF && d[23] == 0);
  uint8_t x4[4];
  encodeCanExtra(s, x4);
  CHECK(x4[0] == 0x7B && x4[1] == 0 && x4[2] == 0x57 && x4[3] == 1);

  // wektor z Navigatora: SprayerCommand(7, mainOpen, sekcja 1 z 1, motorPct = −60) — SprayerFirmwareVectorTest
  const uint8_t MOTOR_FRAME[] = {0x80, 0x81, 0x7F, 0xA0, 0x0A, 0x07, 0x05, 0x01, 0x00, 0x01, 0x1E, 0x00, 0x00, 0xC4, 0x00, 0x19};
  FrameParser pm;
  int gm = 0;
  for (uint8_t b : MOTOR_FRAME) gm += pm.feed(b);
  CHECK(gm == 1 && decodeCommand(pm.data(), pm.length(), c) && c.motorPct == -60 && c.mainOpen && c.sections == 1);
  // PGN 160 z bajtem silnika 15 A (10 bajtów) i bez (8 bajtów = stop)
  uint8_t m10[10] = {1, 1, 1, 0, 1, 0, 0, 0, (uint8_t)(-60), 0};
  CHECK(decodeCommand(m10, 10, c) && c.motorPct == -60);
  m10[8] = 120;
  CHECK(decodeCommand(m10, 10, c) && c.motorPct == 100);
  CHECK(decodeCommand(m10, 8, c) && c.motorPct == 0);
  uint8_t cm[2] = {4, (uint8_t)(-30)};
  int8_t pct;
  uint8_t cc;
  CHECK(decodeCanMotor(cm, 2, cc, pct) && cc == 4 && pct == -30);

  // CAN: 0x300 + 0x301 dają to samo co PGN 160
  Command k;
  CHECK(decodeCanCmd(CMD_FRAME + 5, 8, k));
  CHECK(k.sections == 0x5 && k.mainOpen && k.twoPinDriveMs == 2500);
  uint8_t cv[3] = {5, 0x88, 0xFF}, cnt;
  int16_t ms;
  CHECK(decodeCanValve(cv, 3, cnt, ms) && cnt == 5 && ms == -120);
  uint8_t c8[8], g4[4];
  encodeCanFlow(s, c8);
  CHECK(c8[0] == 0x04 && c8[3] == 0x01 && c8[4] == 0xE9);
  encodeCanState(s, c8);
  CHECK(c8[0] == 9 && c8[2] == 0x38 && c8[3] == 0x01 && c8[7] == 138);
  encodeCanGps(s, g4);
  CHECK(g4[0] == 0x2F && g4[1] == 0x03 && g4[2] == 11 && g4[3] == 2);
}

static Command cmd(uint8_t counter, bool main, uint16_t sec, uint8_t n, bool threePin) {
  Command c;
  c.counter = counter; c.mainOpen = main; c.sections = sec; c.sectionCount = n; c.threePin = threePin;
  c.twoPinDriveMs = 1000;
  return c;
}

static void testFailsafeAndThreePin() {
  Machine m;
  uint64_t b = m.tick(0);
  CHECK(m.failsafe());
  // po starcie: zawory przestawiane kolejno na „zamknięte”
  for (uint32_t t = 10; t <= 1000; t += 10) b = m.tick(t);
  for (int i = 0; i < 14; i++) CHECK(en(b, i) && !ina(b, i));  // 3‑pin: sygnał 0 = zamknięty
  // START: główny + sekcje 1,2,4 z 5
  uint32_t t = 1000;
  for (; t < 1400; t += 10) {
    m.command(cmd((uint8_t)(t / 100), true, 0b01011, 5, true), t);
    b = m.tick(t);
  }
  CHECK(!m.failsafe());
  CHECK(ina(b, BRIDGE_MAIN) && ina(b, S(1)) && ina(b, S(2)) && !ina(b, S(3)) && ina(b, S(4)) && !ina(b, S(5)));
  CHECK(!ina(b, S(6)));  // poza liczbą sekcji
  // kolejne przestawianie: zaraz po poleceniu tylko jeden zawór
  Machine m2;
  m2.command(cmd(1, true, 0x1FFF, 13, true), 0);
  b = m2.tick(0);
  int on = 0;
  for (int i = 0; i < 14; i++) on += ina(b, i);
  CHECK(on == 1 && ina(b, BRIDGE_MAIN));  // najpierw zawór główny
  // brak poleceń > 0,5 s → wszystko zamknięte
  for (; t < 2400; t += 10) b = m.tick(t);
  CHECK(m.failsafe());
  for (int i = 0; i < 14; i++) CHECK(!ina(b, i));
}

static void testTwoPin() {
  Machine m;
  uint32_t t = 0;
  uint64_t b = 0;
  // 2‑pin: zamknij przez 1 s (B), potem wyłączone
  for (; t <= 2000; t += 10) {
    m.command(cmd((uint8_t)t, false, 0, 1, false), t);
    b = m.tick(t);
    if (t == 100) CHECK(en(b, BRIDGE_MAIN) && !ina(b, BRIDGE_MAIN) && inb(b, BRIDGE_MAIN));
  }
  for (int i = 0; i < 14; i++) CHECK(!en(b, i));
  // otwórz sekcję 1 i główny: A=+12 przez 1 s
  uint32_t start = t;
  bool sawOpen = false;
  for (; t <= start + 2000; t += 10) {
    m.command(cmd((uint8_t)t, true, 1, 1, false), t);
    b = m.tick(t);
    if (t == start + 500) {
      sawOpen = en(b, S(1)) && ina(b, S(1)) && !inb(b, S(1)) && en(b, BRIDGE_MAIN) && ina(b, BRIDGE_MAIN);
    }
  }
  CHECK(sawOpen);
  CHECK(!en(b, S(1)) && !en(b, BRIDGE_MAIN));
}

static void testRegValve() {
  Machine m;
  uint32_t t = 0;
  m.command(cmd(1, true, 1, 1, true), t);
  m.regPulse(1, 200, t);
  m.regPulse(1, 200, t);  // powtórzona ramka — bez drugiego impulsu
  CHECK(m.regPendingMs() == 200);
  int runMs = 0;
  uint64_t b = 0;
  for (; t < 400; t += 10) {
    m.command(cmd(1, true, 1, 1, true), t);
    b = m.tick(t);
    if (en(b, BRIDGE_REG) && ina(b, BRIDGE_REG)) runMs += 10;
  }
  CHECK(runMs >= 200 && runMs <= 220);
  CHECK(!en(b, BRIDGE_REG));
  // impuls w drugą stronę (mniej cieczy)
  m.regPulse(2, -50, t);
  bool sawClose = false;
  for (uint32_t e = t + 200; t < e; t += 10) {
    m.command(cmd(2, true, 1, 1, true), t);
    b = m.tick(t);
    sawClose |= en(b, BRIDGE_REG) && inb(b, BRIDGE_REG) && !ina(b, BRIDGE_REG);
  }
  CHECK(sawClose);
  // zabezpieczenie: impuls skasowany, zawór regulacyjny stoi
  m.regPulse(3, 1000, t);
  for (uint32_t e = t + 1000; t < e; t += 10) b = m.tick(t);
  CHECK(m.failsafe() && m.regPendingMs() == 0 && !ina(b, BRIDGE_REG) && !inb(b, BRIDGE_REG));
}

static void testMapping() {
  bool seen[13] = {false};
  for (int b = 0; b < 13; b++) seen[BRIDGE_SECTION[b] - 1] = true;
  for (int s = 0; s < 13; s++) CHECK(seen[s] && BRIDGE_SECTION[bridgeOfSection(s)] == s + 1);
}

static void testFaults() {
  Machine m;
  m.command(cmd(1, true, 0x1FFF, 10, true), 0);
  uint16_t sf;
  uint8_t mf;
  m.faults(0xFF, sf, mf);
  CHECK(sf == 0 && mf == 0);
  m.faults((uint8_t)~((1 << 0) | (1 << 6) | (1 << 7)), sf, mf);  // układy 0, 6, 7
  // układ 0 = mostki 0–1 = sekcje 6 i 11 (11 poza liczbą sekcji), układ 6 = mostek 12 (sekcja 1) + główny
  CHECK(sf == ((1 << 5) | (1 << 0)));
  CHECK(mf == (FAULT_MAIN | FAULT_REG));
}

static void testSensors() {
  FlowMeter f;
  CHECK(f.periodUs(0) == 0);
  f.pulse(1000);
  f.pulse(1050);  // zakłócenie
  f.pulse(11000);
  f.pulse(21000);
  CHECK(f.count() == 3);
  CHECK(f.periodUs(25000) == 10000);
  CHECK(f.periodUs(40000) == 19000);  // przepływ maleje
  CHECK(f.periodUs(21000 + 2100000) == 0);

  CHECK(pressureCentiBar(0.0f, PressureInput::VOLT_05_45, 10) == -1);
  CHECK(pressureCentiBar(0.5f / 1.5f, PressureInput::VOLT_05_45, 10) == 0);
  CHECK(pressureCentiBar(2.5f / 1.5f, PressureInput::VOLT_05_45, 10) == 500);
  CHECK(pressureCentiBar(3.0f, PressureInput::VOLT_05_45, 10) == 1000);
  CHECK(pressureCentiBar(12e-3f * 150 / 1.5f, PressureInput::MA_4_20, 20) == 1000);
  CHECK(pressureCentiBar(0.1f, PressureInput::MA_4_20, 20) == -1);
  CHECK(supplyDeciVolts(13.8f / 11) == 138);
  CHECK(!supplyFault(138) && supplyFault(95) && supplyFault(170));

  NmeaSpeed n;
  // zdania przykładowe, sumy kontrolne liczone tutaj
  char buf[2][128];
  const char* lines[2] = {"GNGGA,123519,4807.038,N,01131.000,E,2,09,0.9,545.4,M,46.9,M,,",
                          "GNRMC,123519,A,4807.038,N,01131.000,E,004.4,084.4,230394,003.1,W"};
  for (int i = 0; i < 2; i++) {
    uint8_t x = 0;
    for (const char* p = lines[i]; *p; p++) x ^= (uint8_t)*p;
    snprintf(buf[i], sizeof buf[i], "$%s*%02X\r\n", lines[i], x);
    for (const char* p = buf[i]; *p; p++) n.feed(*p);
  }
  n.age(100);
  CHECK(n.speedCentiKmh() == 815);  // 4,4 węzła = 8,15 km/h
  CHECK(n.sats() == 9 && n.fix() == 2);
  for (const char* p = "$GNRMC,1,A,,,,,9.0,,,,*00\r\n"; *p; p++) n.feed(*p);  // zła suma
  CHECK(n.speedCentiKmh() == 815);
  n.age(2500);
  CHECK(n.speedCentiKmh() == -1);
}


// Płytka Lite: ramka z silniczkiem (wspólna z SprayerFirmwareVectorTest.motorCommandFrameMatchesFirmware)
static const uint8_t MOTOR_FRAME[] = {0x80, 0x81, 0x7F, 0xA0, 0x08, 0x06, 0x09, 0x03, 0x00, 0x02, 0x78, 0x00, 0x00, 0xB3};

static bool in1(uint32_t bits, int k) { return (bits >> (2 * k)) & 1; }
static bool in2(uint32_t bits, int k) { return (bits >> (2 * k + 1)) & 1; }

static Command motorCmd(uint16_t sections) {
  Command c;
  c.mainOpen = true;
  c.threePin = false;
  c.motor = true;
  c.sectionCount = 2;
  c.sections = sections;
  c.twoPinDriveMs = 12000;
  return c;
}

static void testLiteProtocolAndMapping() {
  FrameParser p;
  int got = 0;
  for (uint8_t b : MOTOR_FRAME) got += p.feed(b);
  CHECK(got == 1);
  Command c;
  CHECK(decodeCommand(p.data(), p.length(), c));
  CHECK(c.motor && !c.threePin && c.mainOpen && c.sections == 3 && c.twoPinDriveMs == 12000);
  // stara ramka bez bitu3 = nie silniczek
  CHECK(decodeCommand(CMD_FRAME + 5, 8, c) && !c.motor && c.threePin);
  for (int k = 0; k < LITE_OUTPUTS; k++) CHECK(liteOutputOfBridge(bridgeOfLiteOutput(k)) == k);
  CHECK(liteOutputOfBridge(S(1)) == 0 && liteOutputOfBridge(S(13)) == 12);
  CHECK(liteOutputOfBridge(15) == -1);
  Drive d[BRIDGES] = {};
  d[S(1)] = Drive::A_HIGH;
  d[S(2)] = Drive::B_HIGH;
  d[S(3)] = Drive::SIG_LOW;
  d[BRIDGE_REG] = Drive::BRAKE;
  uint32_t bits = liteBits(d);
  CHECK(in1(bits, 0) && !in2(bits, 0));
  CHECK(!in1(bits, 1) && in2(bits, 1));
  CHECK(!in1(bits, 2) && in2(bits, 2));
  CHECK(in1(bits, 14) && in2(bits, 14));
  CHECK((bits & ~((1u << 6) - 1) & ~(3u << 28)) == 0);
  CHECK(shuntMilliAmps(300.0f) == 2000 && shuntMilliAmps(-3.0f) == 0);
  CHECK(supplyDeciVoltsLite(13.8f * 15.0f / 115.0f) == 138);
}

// Lite 3‑pin: otwarty IN1, zamknięty IN2 (A do masy), na stałe
static void testLiteThreePin() {
  Machine m;
  Command c;
  c.mainOpen = true;
  c.sectionCount = 1;
  c.sections = 1;
  m.command(c, 0);
  uint32_t bits = 0;
  for (uint32_t t = 0; t <= 200; t += 10) {
    m.command(c, t);
    bits = m.tickLite(t);
  }
  CHECK(in1(bits, 13) && !in2(bits, 13));  // główny otwarty
  CHECK(in1(bits, 0) && !in2(bits, 0));    // sekcja 1 otwarta
  CHECK(!in1(bits, 1) && in2(bits, 1));    // sekcja 2 zamknięta (sygnał = masa)
  // zwarcie: prąd na ograniczeniu > 1 s → błąd sekcji 1
  for (uint32_t t = 210; t <= 1400; t += 10) {
    m.command(c, t);
    m.current(S(1), 2000, t);
    m.tickLite(t);
  }
  uint16_t sf;
  uint8_t mf;
  m.currentFaults(sf, mf);
  CHECK(sf == 1 && mf == 0);
}

// Symulacja prądu silniczka: rozruch, jazda, potem krańcówka (0 mA) albo blokada (ograniczenie 2 A).
static void testLiteMotor() {
  Machine m;
  Command c = motorCmd(0b01);
  uint32_t t = 0;
  m.command(c, t);
  m.tickLite(t);
  // po starcie zamykanie: główny i sekcje kolejno; sekcja 1 (krańcówka) — prąd 600 mA przez 2 s, potem 0
  uint32_t sec1Start = 0;
  bool sec1Ended = false;
  uint32_t sec1End = 0;
  bool sawOpenDrive = false;
  for (t = 10; t <= 4000; t += 10) {
    m.command(c, t);
    Drive d = m.drive(S(1));
    if (d == Drive::A_HIGH && !sawOpenDrive) { sawOpenDrive = true; sec1Start = t; }
    if (sawOpenDrive) {
      uint16_t ma = t - sec1Start < 2000 ? 600 : 0;
      if (t % 50 == 0) m.current(S(1), ma, t);
    }
    // zawór główny bez krańcówki — blokuje się po 1 s (prąd na ograniczeniu)
    if (t % 50 == 0) m.current(BRIDGE_MAIN, t < 1000 ? 500 : 2000, t);
    m.tickLite(t);
    if (sawOpenDrive && !sec1Ended && m.drive(S(1)) == Drive::OFF) { sec1Ended = true; sec1End = t; }
  }
  CHECK(sawOpenDrive);
  CHECK(sec1Ended && sec1End - sec1Start >= 2100 && sec1End - sec1Start <= 2300);  // ~100 ms bez prądu
  CHECK(m.drive(BRIDGE_MAIN) == Drive::OFF);  // zablokowany → hamowanie → wyłączony
  uint16_t sf;
  uint8_t mf;
  m.currentFaults(sf, mf);
  CHECK(sf == 0 && mf == 0);
}

static void testLiteMotorStallBrakeAndOpen() {
  Machine m;
  Command c = motorCmd(0);
  uint32_t t = 0;
  for (; t <= 3000; t += 10) {  // start: zamknij wszystko; prąd na ograniczeniu → hamowanie po ~300 ms
    m.command(c, t);
    for (int k = 0; k < LITE_OUTPUTS - 1; k++) m.current(bridgeOfLiteOutput(k), 2000, t);
    m.tickLite(t);
  }
  CHECK(m.drive(BRIDGE_MAIN) == Drive::OFF && m.drive(S(1)) == Drive::OFF);
  // otwórz sekcję 2 — brak prądu (przerwa w przewodzie): błąd po 0,5 s
  c.sections = 0b10;
  bool braked = false;
  for (uint32_t end = t + 1000; t <= end; t += 10) {
    m.command(c, t);
    m.current(S(2), 0, t);
    m.tickLite(t);
    if (m.drive(S(2)) == Drive::BRAKE) braked = true;
  }
  uint16_t sf;
  uint8_t mf;
  m.currentFaults(sf, mf);
  CHECK(sf == 0b10);
  CHECK(m.drive(S(2)) == Drive::A_HIGH);  // dalej próbuje do czasu maksymalnego
  CHECK(!braked);
  // zawór zablokowany na końcu: hamowanie 100 ms, potem wyłączony
  int brakeTicks = 0;
  for (uint32_t end = t + 1000; t <= end; t += 10) {
    m.command(c, t);
    m.current(S(2), 2000, t);
    m.tickLite(t);
    if (m.drive(S(2)) == Drive::BRAKE) brakeTicks++;
  }
  CHECK(brakeTicks >= 9 && brakeTicks <= 11);
  CHECK(m.drive(S(2)) == Drive::OFF);
}

// 2‑pin z pomiarem prądu: koniec po zaniku prądu zamiast pełnych 3 s
static void testLiteTwoPinCurrentEnd() {
  Machine m;
  Command c;
  c.threePin = false;
  c.mainOpen = true;
  c.sectionCount = 1;
  c.sections = 0;
  uint32_t t = 0;
  for (; t <= 4000; t += 10) {  // start: wszystko zamknij (bez pomiaru: po czasie)
    m.command(c, t);
    m.tickLite(t);
  }
  c.sections = 1;
  uint32_t start = t;
  uint32_t endAt = 0;
  for (uint32_t end = t + 4000; t <= end; t += 10) {
    m.command(c, t);
    m.current(S(1), t - start < 800 ? 400 : 10, t);
    uint32_t bits = m.tickLite(t);
    if (!endAt && t > start && !in1(bits, 0) && !in2(bits, 0)) endAt = t;
  }
  CHECK(endAt && endAt - start >= 900 && endAt - start <= 1000);
}

// Tryb AgOpenGPS (18b): PGN 239 → sekcje, hello, skan, pierwszeństwo czasu
static void testAog() {
  AogMachine a;
  const uint8_t ip[4] = {192, 168, 5, 123}, src[4] = {192, 168, 5, 10};
  uint8_t r[16];
  CHECK(!a.active(0));
  // PGN 239: prędkość 8,5 km/h, sekcje 1, 2, 10 (relayLo 0x03, relayHi 0x02)
  uint8_t m[14] = {0x80, 0x81, 0x7F, 239, 8, 0, 85, 0, 0, 0, 0, 0x03, 0x02, 0};
  m[13] = crc(m, 14);
  CHECK(a.udp(m, 14, 1000, ip, src, r) == 0);
  CHECK(a.active(1500) && !a.active(2100));
  CHECK(a.relays() == 0x0203 && a.speedKmh() > 8.49f && a.speedKmh() < 8.51f);
  Command base;
  base.sectionCount = 5; base.threePin = false; base.twoPinDriveMs = 2000; base.lights = true; base.regPulseMs = 50;
  Command c = a.command(base);
  CHECK(c.sections == 0x03 && c.mainOpen && c.sectionCount == 5);  // sekcja 10 poza liczbą sekcji
  CHECK(!c.threePin && c.twoPinDriveMs == 2000 && c.lights && c.regPulseMs == 0 && c.counter == 1);
  m[11] = 0; m[12] = 0;
  a.udp(m, 14, 1100, ip, src, r);
  c = a.command(base);
  CHECK(c.sections == 0 && !c.mainOpen && c.counter == 2);
  // hello z AgIO → hello modułu maszyny (PGN 123)
  uint8_t h[9] = {0x80, 0x81, 0x7F, 200, 3, 56, 0, 0, 0};
  CHECK(a.udp(h, 9, 1200, ip, src, r) == 11);
  CHECK(r[2] == 123 && r[3] == 123 && r[4] == 5 && r[10] == crc(r, 11));
  // skan podsieci → adres płytki i nadawcy
  uint8_t sc[8] = {0x80, 0x81, 0x7F, 202, 3, 202, 202, 0};
  CHECK(a.udp(sc, 8, 1200, ip, src, r) == 13);
  CHECK(r[3] == 203 && r[5] == 192 && r[8] == 123 && r[11] == 5 && r[12] == crc(r, 13));
  // obce źródło i śmieci ignorowane
  uint8_t other[14];
  memcpy(other, m, 14);
  other[2] = 0x7E;
  CHECK(a.udp(other, 14, 1300, ip, src, r) == 0 && a.counter() == 2);
  // prądy: lampy 0,1 V/A, silnik 60 mV/A
  CHECK(lampDeciAmps(1.5f) == 150 && lampDeciAmps(-0.1f) == 0);
  CHECK(motorDeciAmps(0.6f) == 100);
}

// Panel przełączników (22d): przekaźnik BLE ↔ PGN 162/163; wektor z SprayerPanelTest (Navigator)
static void testPanelRelay() {
  PanelRelay r;
  uint8_t f[14];
  CHECK(!r.everSeen());
  const uint8_t fromPanel[8] = {0x05, 0x00, 0x00, 0x10, 0x03, 0xFD, 0x52, 0x09};  // panel nie ustawia bitu „połączony”
  r.report(fromPanel, 8, 1000);
  CHECK(r.everSeen());
  CHECK(r.frame(1500, f) == 14);
  const uint8_t want[14] = {0x80, 0x81, 0x7E, 0xA2, 0x08, 0x05, 0x80, 0x00, 0x10, 0x03, 0xFD, 0x52, 0x09, 0x18};
  CHECK(memcmp(f, want, 14) == 0);
  // brak raportów > 1 s: „niepołączony”, dźwignie i START puszczone, przełączniki zostają, bateria zostaje
  r.frame(2100, f);
  CHECK(f[6] == 0 && f[5] == 0 && f[8] == 0 && f[9] == 0x02 && f[11] == 0x52);
  r.report(fromPanel, 8, 3000);
  r.disconnected();
  r.frame(3100, f);
  CHECK((f[6] & 0x80) == 0);
  // PGN 163 przez CAN w dwóch częściach (A, potem B)
  const uint8_t disp[12] = {0x39, 0, 0, 0, 0x03, 0x50, 0x96, 0, 0x93, 0, 0x20, 0x40};
  CHECK(!r.canDisplayPart(CAN_PANEL_DISP_B, disp + 8, 4));  // B bez A — pominięte
  CHECK(!r.canDisplayPart(CAN_PANEL_DISP_A, disp, 8));
  CHECK(r.canDisplayPart(CAN_PANEL_DISP_B, disp + 8, 4));
  CHECK(r.displayFresh() && !r.displayFresh());
  CHECK(memcmp(r.displayData(), disp, 12) == 0);
}

// Tryb „Hydraulika” (23b): aktywacja, ruch tylko przy trzymaniu, blokada dwóch kierunków, 0,3 s bez raportu, 60 s bezczynności
static void testHydraulics() {
  Hydraulics h;
  Drive d[BRIDGES];
  uint8_t r[8] = {0, 0x20, 0, 0, 0, 0, 100, 0};  // panel hydrauliki, nic nie trzymane
  h.tick(0, d);
  CHECK(!h.active());
  // dźwignia 1 w górę bez aktywacji: nic
  r[0] = 1;
  h.report(r, 0);
  h.tick(10, d);
  CHECK(d[bridgeOfSection(0)] == Drive::OFF && h.moving() == 0);
  // HYDR. AKTYWNA przy trzymanej dźwigni: nie włącza
  r[4] = 1;
  h.report(r, 20);
  CHECK(!h.active());
  r[0] = 0; r[4] = 0;
  h.report(r, 40);
  r[4] = 1;
  h.report(r, 60);  // teraz włącza
  CHECK(h.active());
  r[4] = 0;
  h.report(r, 80);
  // funkcja 1 w górę = cewka A, funkcja 2 w dół = cewka B, funkcja 3 oba = nic
  r[0] = 0x05; r[2] = 0x06;
  h.report(r, 100);
  h.tick(110, d);
  CHECK(d[bridgeOfSection(0)] == Drive::A_HIGH && d[bridgeOfSection(1)] == Drive::B_HIGH && d[bridgeOfSection(2)] == Drive::OFF);
  CHECK(h.moving() == 0x3);
  uint8_t disp[12];
  h.display(disp);
  CHECK(disp[0] == 0x05 && disp[4] == 1 && disp[10] == 0xFF);
  // puszczenie = zamknięte
  r[0] = 0; r[2] = 0;
  h.report(r, 200);
  h.tick(210, d);
  CHECK(d[bridgeOfSection(0)] == Drive::OFF && h.active());
  // brak raportu > 0,3 s: wszystko zamknięte i nieaktywna
  r[0] = 1;
  h.report(r, 300);
  h.tick(310, d);
  CHECK(d[bridgeOfSection(0)] == Drive::A_HIGH);
  h.tick(650, d);
  CHECK(d[bridgeOfSection(0)] == Drive::OFF && !h.active());
  // ponowna aktywacja, 60 s bez ruchu → sama się wyłącza; przypisanie funkcji do innego mostka
  r[0] = 0;
  h.report(r, 700); r[4] = 1; h.report(r, 720); r[4] = 0; h.report(r, 740);
  CHECK(h.active());
  for (uint32_t t = 1000; t < 60500; t += 200) h.report(r, t);
  h.tick(60500, d);  // 59,8 s od aktywacji
  CHECK(h.active());
  h.report(r, 61000);
  h.tick(61010, d);
  CHECK(!h.active());
  r[4] = 0; h.report(r, 61100); r[4] = 1; h.report(r, 61120); r[4] = 0; h.report(r, 61140);
  CHECK(h.active());
  r[4] = 0x10;
  h.report(r, 61160);  // STOP
  CHECK(!h.active());
  h.setMap(0, 15);
  CHECK(h.mapOf(0) == 15);
  h.setMap(0, 99);
  CHECK(h.mapOf(0) == -1);
  // bity płytki pełnej: mostek 15 A_HIGH → IN_A i EN
  Drive z[BRIDGES] = {};
  z[15] = Drive::A_HIGH;
  CHECK(fullBits(z) == ((1ull << 45) | (1ull << 47)));
}

// AgOpenGPS Rate Control (21): ramki 32500/32501/32502, UPM z impulsów, PID zaworu, raporty
static uint8_t sum8(const uint8_t* d, int n) { uint8_t s = 0; for (int i = 0; i < n; i++) s += d[i]; return s; }

static void testRateControl() {
  RateControl rc(1);
  // 32500: moduł 1 / czujnik 0, dawka 20,000 l/min, kalibracja 255,000 imp./l, MasterOn + AutoOn, flaga 0
  uint8_t a[14] = {244, 126, 0x10, 0x20, 0x4E, 0x00, 0x18, 0xE3, 0x03, 16 | 64, 0, 0, 0, 0};
  a[13] = sum8(a, 13);
  CHECK(rc.udp(a, 14, 100) && rc.active(100) && !rc.active(4200));
  CHECK(rc.targetUpm() > 19.99f && rc.targetUpm() < 20.01f && rc.masterOn() && rc.autoOn());
  uint8_t bad[14];
  memcpy(bad, a, 14);
  bad[2] = 0x20;  // inny moduł
  bad[13] = sum8(bad, 13);
  CHECK(!rc.udp(bad, 14, 100));
  bad[2] = 0x10; bad[13]++;  // zły CRC
  CHECK(!rc.udp(bad, 14, 100));
  // 32501: sekcje 1–3
  uint8_t r[11] = {245, 126, 0x10, 0x07, 0, 0, 0, 0, 0, 255, 0};
  r[10] = sum8(r, 10);
  CHECK(rc.udp(r, 11, 110) && rc.relays() == 7);
  // 32502: Max 100 %, Min 10 %, Kp 50, Ki 0, martwa strefa 1,5 %, brakepoint 20 %, wolno 30 %, PIDtime 50 ms
  uint8_t c[24] = {246, 126, 0x10, 100, 10, 50, 0, 15, 20, 30, 0, 1, 0, 0, 0, 0, 0, 0, 50, 0, 0, 0, 0, 0};
  c[23] = sum8(c, 23);
  CHECK(rc.udp(c, 24, 120));
  // przepływ 10 l/min przy 255 imp./l → 42,5 Hz → okres 23529 µs; po filtrze UPM zbiega do 10
  for (uint32_t t = 200, n = 0; t < 1200; t += 100) { n += 4; rc.flow(23529, n, t); }
  CHECK(rc.upm() > 9.9f && rc.upm() < 10.1f);
  float pwm = rc.step(1300);
  CHECK(pwm > 25.0f);  // za mało cieczy → otwieraj (+), co najmniej MinPWM
  Command base;
  base.sectionCount = 2; base.threePin = true;
  Command k = rc.command(base);
  CHECK(k.sections == 3 && k.mainOpen && k.regPulseMs > 10 && k.regPulseMs <= 100);
  // przepływ = dawka (w martwej strefie) → zawór stoi
  for (uint32_t t = 1400, n = 1000; t < 2400; t += 100) { n += 8; rc.flow(11765, n, t); }
  CHECK(rc.step(2500) == 0.0f);
  // za dużo → zamykaj (−)
  for (uint32_t t = 2600, n = 2000; t < 3600; t += 100) { n += 12; rc.flow(7843, n, t); }
  CHECK(rc.step(3700) < -25.0f);
  // MasterOff → zero i zawór główny zamknięty
  a[9] = 64; a[13] = sum8(a, 13);
  rc.udp(a, 14, 3800);
  CHECK(rc.step(3900) == 0.0f && !rc.command(base).mainOpen);
  // raporty: CRC i nagłówki
  uint8_t o[29];
  CHECK(rc.report32400(o) == 15 && o[0] == 144 && o[1] == 126 && o[2] == 0x10 && o[11] == 1 && o[14] == sum8(o, 14));
  CHECK(rc.report32401(312, o) == 12 && o[0] == 145 && o[3] == 31 && o[11] == sum8(o, 11));
  const uint8_t mac[6] = {1, 2, 3, 4, 5, 6};
  CHECK(rc.report32403(mac, o) == 29 && o[0] == 147 && o[25] == 4 && o[19] == 1 && o[28] == sum8(o, 28));
}


// ---------------------------------------------------------------- zasuwy rozsiewacza (20c)
static void gateCmd(Gates& g, uint8_t ctr, float l, float r, uint32_t now) {
  uint8_t d[6] = {ctr, (uint8_t)((l > 0 ? 1 : 0) | (r > 0 ? 2 : 0)), (uint8_t)(l * 2), (uint8_t)(r * 2), 0, 0};
  g.command(d, 6, now);
}

// Prosty siłownik: położenie z mostka (A = otwiera, B = zamyka), krańcówki na 0 i 100 % (prąd znika).
struct ActSim {
  float pos = 37.f;  // nieznane dla płytki
  uint32_t strokeMs = 4000;
  bool stuck = false;
  void step(Drive d, uint32_t dt) {
    if (stuck) return;
    if (d == Drive::A_HIGH) pos += 100.f * dt / strokeMs;
    if (d == Drive::B_HIGH) pos -= 100.f * dt / strokeMs;
    if (pos < 0) pos = 0;
    if (pos > 100) pos = 100;
  }
  uint16_t mA(Drive d) const {
    if (d == Drive::A_HIGH) return pos >= 100 ? 0 : 900;
    if (d == Drive::B_HIGH) return pos <= 0 ? 0 : 900;
    return 0;
  }
};

// Symulacja: polecenia co 100 ms (jeśli cmd), tick co 10 ms. Zwraca czas końcowy.
static uint32_t gateRun(Gates& g, ActSim a[2], uint32_t t0, uint32_t ms, bool cmd, float l, float r, bool current,
                        bool sensor = false) {
  uint32_t t = t0;
  for (; t < t0 + ms; t += 10) {
    if (cmd && t % 100 == 0) gateCmd(g, (uint8_t)(t / 100), l, r, t);
    Drive d[BRIDGES] = {};
    g.tick(t, d);
    for (int k = 0; k < 2; k++) {
      Drive dk = g.owns() ? d[g.cfg[k].bridge] : Drive::OFF;
      a[k].step(dk, 10);
      if (current && t % 40 == 0) g.current(g.cfg[k].bridge, a[k].mA(dk), t);
      if (sensor) g.sensorVolts(k, 0.5f + a[k].pos * 0.04f, t);
    }
  }
  return t;
}

static void testGates() {
  // dekodowanie PGN 164: flagi, ograniczenie do 100 %
  uint8_t ctr;
  float l, r;
  uint8_t d1[4] = {7, 1, 250, 100};
  CHECK(decodeSpreaderCommand(d1, 4, ctr, l, r) && ctr == 7 && l == 100.f && r == 0.f);
  CHECK(!decodeSpreaderCommand(d1, 3, ctr, l, r));

  // bez PGN 164 zasuwy nie ruszają mostków
  {
    Gates g;
    Drive d[BRIDGES] = {};
    d[g.cfg[0].bridge] = Drive::SIG_LOW;
    g.tick(0, d);
    g.tick(10, d);
    CHECK(!g.owns() && d[g.cfg[0].bridge] == Drive::SIG_LOW);
    CHECK(g.cfg[0].bridge == S(1) && g.cfg[1].bridge == S(2));
  }

  // bez czujnika: bazowanie (zamknięcie do oporu), potem lewa na 50 % z czasu, prawa zamknięta
  {
    Gates g;
    g.cfg[0].strokeMs = g.cfg[1].strokeMs = 4000;
    ActSim a[2];
    a[1].pos = 80;
    uint32_t t = gateRun(g, a, 0, 3000, true, 50, 0, false);
    CHECK(!g.homed(0));  // jeszcze się zamyka
    CHECK(g.direction(0) < 0);
    t = gateRun(g, a, t, 2500, true, 50, 0, false);  // 4000 skok + 1000 zapas
    CHECK(g.homed(0) && g.homed(1));
    CHECK(a[1].pos == 0);
    t = gateRun(g, a, t, 3000, true, 50, 0, false);
    CHECK(fabsf(a[0].pos - 50.f) < 2.f);
    CHECK(fabsf(g.position(0) - 50.f) < 2.f);
    CHECK(g.direction(0) == 0 && g.direction(1) == 0);
    CHECK(a[1].pos == 0);
    // mała zmiana (< 1 %) nie rusza siłownika
    t = gateRun(g, a, t, 500, true, 50.5f, 0, false);
    CHECK(g.direction(0) == 0);
    // status: łączność, bez błędów, położenie 0xFF (brak czujnika)
    uint8_t f[SPREADER_STATUS_FRAME];
    CHECK(g.statusFrame(f) == 10 && f[3] == 0xA5 && f[4] == 4);
    CHECK(f[6] == 1 && f[7] == 0xFF && f[8] == 0xFF);
    uint32_t sum = 0;
    for (int i = 2; i < 9; i++) sum += f[i];
    CHECK(f[9] == (uint8_t)sum);
    // brak poleceń 0,5 s → zamykanie, flaga zabezpieczenia
    t = gateRun(g, a, t, 700, false, 0, 0, false);
    CHECK(g.failsafe() && g.direction(0) < 0);
    uint8_t st[4];
    g.statusData(st);
    CHECK((st[1] & 8) && !(st[1] & 1));
    t = gateRun(g, a, t, 4000, false, 0, 0, false);
    CHECK(a[0].pos == 0 && g.position(0) == 0 && g.direction(0) == 0);
    // powrót do opryskiwacza (PGN 160): zasuwy zamknięte → mostki oddane
    gateRun(g, a, t, 300, true, 40, 0, false);
    t += 300;
    g.release(t);
    t = gateRun(g, a, t, 4000, false, 0, 0, false);
    CHECK(!g.owns() && a[0].pos == 0);
  }

  // przekaźniki w wiązce (domyślnie): prąd mostka = prąd cewek, koniec ruchu tylko z czasu, bez fałszywej „przerwy”
  {
    Gates g;
    CHECK(g.cfg[0].relay && g.cfg[1].relay);
    g.cfg[0].strokeMs = g.cfg[1].strokeMs = 4000;
    ActSim a[2];
    a[0].pos = 20;
    uint32_t t = gateRun(g, a, 0, 1500, true, 0, 0, false);
    for (int k = 0; k < 2; k++) g.current(g.cfg[k].bridge, 150, t);  // stały prąd cewki
    CHECK(!g.homed(0) && g.direction(0) < 0);                     // bez czujnika prądu: pełny skok z zapasem
    t = gateRun(g, a, t, 4000, true, 0, 0, false);
    CHECK(g.homed(0) && a[0].pos == 0);
    t = gateRun(g, a, t, 2500, true, 50, 0, false);
    for (uint32_t k = 0; k < 1000; k += 10) {
      if (k % 100 == 0) gateCmd(g, 2, 20, 0, t + k);
      Drive d[BRIDGES] = {};
      g.tick(t + k, d);
      if (k % 40 == 0) g.current(g.cfg[0].bridge, 0, t + k);
    }
    CHECK(!g.error(0));  // brak prądu nic nie znaczy przy przekaźnikach
  }

  // płytka Lite, siłownik wprost na mostku: krańcówka (zanik prądu) kończy bazowanie przed zapasem czasu
  {
    Gates g;
    g.cfg[0].relay = g.cfg[1].relay = false;
    g.cfg[0].strokeMs = g.cfg[1].strokeMs = 4000;
    ActSim a[2];
    a[0].pos = 20;
    a[1].pos = 0;  // już zamknięta — prądu nie ma od początku
    uint32_t t = gateRun(g, a, 0, 1500, true, 0, 0, true);
    CHECK(g.homed(0) && g.homed(1) && g.direction(0) == 0);
    CHECK(a[0].pos == 0 && g.position(0) == 0);
    // otwarcie do 100 %: koniec po krańcówce, położenie = 100
    t = gateRun(g, a, t, 5000, true, 100, 0, true);
    CHECK(a[0].pos == 100 && g.position(0) == 100 && g.direction(0) == 0);
    // przerwa w obwodzie: ruch z połowy skoku bez prądu → błąd lewej
    t = gateRun(g, a, t, 2500, true, 50, 0, true);
    CHECK(fabsf(a[0].pos - 50.f) < 2.f);
    a[0].stuck = true;  // brak prądu (mA liczy się z położenia — symulujemy przez zerowy prąd niżej)
    for (uint32_t k = 0; k < 1000; k += 10) {
      if (k % 100 == 0) gateCmd(g, 1, 20, 0, t + k);
      Drive d[BRIDGES] = {};
      g.tick(t + k, d);
      if (k % 40 == 0) g.current(g.cfg[0].bridge, 0, t + k);
    }
    CHECK(g.error(0) && !g.error(1) && g.direction(0) == 0);
  }

  // z czujnikiem położenia: dojazd do 30 %, położenie w PGN 165; blokada → błąd
  {
    Gates g;
    g.cfg[0].sensor = g.cfg[1].sensor = true;
    ActSim a[2];
    a[0].pos = 70;
    a[1].pos = 10;
    uint32_t t = gateRun(g, a, 0, 4000, true, 30, 75, false, true);
    CHECK(fabsf(a[0].pos - 30.f) < 1.5f && fabsf(a[1].pos - 75.f) < 1.5f);
    uint8_t st[4];
    g.statusData(st);
    CHECK(st[1] == 1 && abs(st[2] - 60) <= 3 && abs(st[3] - 150) <= 3);
    a[0].stuck = true;
    t = gateRun(g, a, t, 2500, true, 60, 75, false, true);
    CHECK(g.error(0) && g.direction(0) == 0);
    // nowe polecenie kasuje błąd ruchu
    a[0].stuck = false;
    t = gateRun(g, a, t, 3000, true, 10, 75, false, true);
    CHECK(!g.error(0) && fabsf(a[0].pos - 10.f) < 1.5f);
    // przerwany przewód czujnika (napięcie poza zakresem) → błąd w statusie, położenie 0xFF
    g.sensorVolts(0, 4.9f + 0.3f, t);
    g.statusData(st);
    CHECK((st[1] & 2) && st[2] == 0xFF);
  }

  // wektor wspólny z Navigatorem (SpreaderTest.firmwareStatusVector): licznik 9, lewa 30 % z czujnika, prawa bez
  {
    Gates g;
    g.cfg[0].sensor = true;
    gateCmd(g, 9, 30, 0, 0);
    g.sensorVolts(0, 0.5f + 30 * 0.04f, 0);
    Drive d[BRIDGES] = {};
    g.tick(0, d);
    uint8_t f[SPREADER_STATUS_FRAME];
    g.statusFrame(f);
    const uint8_t want[10] = {0x80, 0x81, 0x7E, 0xA5, 4, 9, 1, 60, 0xFF, 0x6C};
    CHECK(memcmp(f, want, 10) == 0);
  }
}

int main() {
  testGates();
  testProtocol();
  testRateControl();
  testHydraulics();
  testPanelRelay();
  testAog();
  testFailsafeAndThreePin();
  testTwoPin();
  testRegValve();
  testMapping();
  testFaults();
  testSensors();
  testLiteProtocolAndMapping();
  testLiteThreePin();
  testLiteMotor();
  testLiteMotorStallBrakeAndOpen();
  testLiteTwoPinCurrentEnd();
  printf("%d sprawdzeń, %d błędów\n", checks, fails);
  return fails ? 1 : 0;
}
