// Firmware panelu przełączników SmartSteer (ESP32-S3-MINI-1) — etap 22d. GPLv3.
// Płytka: hardware/panel/kicad (piny: README.md tam). Logika (raport, roller, diody) w panel_core.cpp — testy w test/.
//
// Działanie: panel jest klientem Bluetooth LE płytki Maszyna (usługa SS_PANEL_SERVICE). Co 100 ms (i od razu przy
// zmianie) zapisuje raport 8 bajtów (= dane PGN 162), dostaje powiadomienia 12 bajtów (= dane PGN 163) i z nich zapala
// diody sekcji jak na ekranie Navigatora oraz rysuje e‑papier (dawka, ciśnienie, zbiornik).
// Parowanie: START przytrzymany przy włączaniu → łączy się z najbliższą płytką i ją zapamiętuje; potem tylko z nią.
// Uśpienie: 5 min bez połączenia i bez ruchu dźwigni → deep sleep; budzi dźwignia (przerwanie ekspanderów), START, roller.
#include <Arduino.h>
#include <BLEDevice.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Preferences.h>
#include <Wire.h>

#include "panel_core.h"

using namespace panel;

// ---------------------------------------------------------------- piny (hardware/panel/kicad/README.md)
#define PIN_EXP_INT 1
#define PIN_START 2
#define PIN_ROL_PRESS 4
#define PIN_ROL_A 5
#define PIN_ROL_B 6
#define PIN_ROL_PWR 7
#define PIN_BAT_ADC 10
#define PIN_BAT_EN 11
#define PIN_REG_SLEEP 12
#define PIN_SDA 13
#define PIN_SCL 14
#define PIN_LED_SDB 15
#define PIN_EPD_SCK 16
#define PIN_EPD_MOSI 17
#define PIN_EPD_CS 18
#define PIN_EPD_DC 21
#define PIN_EPD_RST 38
#define PIN_EPD_BUSY 39
#define PIN_EPD_NPWR 40
#define PIN_ID 41

#define SS_PANEL_SERVICE "8f2a1600-5c1e-4b8a-9d6e-53534d415a00"
#define SS_PANEL_REPORT "8f2a1601-5c1e-4b8a-9d6e-53534d415a00"
#define SS_PANEL_DISPLAY "8f2a1602-5c1e-4b8a-9d6e-53534d415a00"

static const uint8_t EXP_ADDR[4] = {0x20, 0x21, 0x22, 0x23};
static const uint8_t LED_ADDR[2] = {0x3C, 0x3F};  // IS31FL3236A: AD = GND / 3V3
static const uint32_t SLEEP_AFTER_MS = 5UL * 60 * 1000;

static GxEPD2_BW<GxEPD2_420_GDEY042T81, GxEPD2_420_GDEY042T81::HEIGHT> epd(
    GxEPD2_420_GDEY042T81(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));

static Roller roller;
static Display shown;
static volatile bool dispNew = false;
static uint8_t dispRaw[12];
static portMUX_TYPE dispMux = portMUX_INITIALIZER_UNLOCKED;
static bool hydraulic = false;
static bool pairing = false;
static int battery = -1;
static uint8_t counter = 0;
static uint32_t lastActivityMs = 0, lastReportMs = 0, lastBatMs = 0, lastEpdMs = 0, lastLedMs = 0;
static uint8_t lastReport[8];
static Display epdShown;
static bool epdEver = false;

static BLEClient* client = nullptr;
static BLERemoteCharacteristic* repChar = nullptr;
static BLEAddress* target = nullptr;
static volatile bool connected = false;
static String savedAddr;

// ---------------------------------------------------------------- I²C
static bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

static uint32_t readInputs() {
  uint32_t raw = 0xFFFFFFFF;
  for (int e = 0; e < 4; e++) {
    Wire.beginTransmission(EXP_ADDR[e]);
    Wire.write(0x00);  // rejestr wejść
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(EXP_ADDR[e], (uint8_t)1) != 1) continue;
    uint8_t v = Wire.read();
    raw &= ~((uint32_t)0xFF << (8 * e));
    raw |= (uint32_t)v << (8 * e);
  }
  return raw;
}

static void ledsInit() {
  digitalWrite(PIN_LED_SDB, HIGH);
  delay(1);
  for (uint8_t a : LED_ADDR) {
    i2cWrite(a, 0x4F, 0x00);           // reset
    i2cWrite(a, 0x00, 0x01);           // praca (bez wyłączenia programowego)
    for (uint8_t r = 0x26; r <= 0x49; r++) i2cWrite(a, r, 0x01);  // każdy kanał wł., prąd maks. (R_EXT)
    i2cWrite(a, 0x4A, 0x00);           // sterowanie globalne: normalna praca
  }
}

static void ledsWrite(const uint8_t pwm[LED_CHANNELS]) {
  for (int k = 0; k < 2; k++) {
    Wire.beginTransmission(LED_ADDR[k]);
    Wire.write(0x01);  // OUT1…OUT36 PWM, autoinkrementacja adresu
    for (int i = 0; i < 36; i++) {
      int ch = 36 * k + i;
      Wire.write(ch < LED_CHANNELS ? pwm[ch] : 0);
    }
    Wire.endTransmission();
    i2cWrite(LED_ADDR[k], 0x25, 0x00);  // zatwierdzenie (update)
  }
}

// ---------------------------------------------------------------- bateria i e‑papier
static void measureBattery() {
  digitalWrite(PIN_BAT_EN, HIGH);
  delay(2);
  uint32_t mv = analogReadMilliVolts(PIN_BAT_ADC);
  digitalWrite(PIN_BAT_EN, LOW);
  battery = batteryPct(batteryVolts(mv / 1000.0f));
}

static void epdDraw(const Display& d) {
  digitalWrite(PIN_EPD_NPWR, LOW);  // zasilanie modułu
  delay(10);
  epd.init(0, !epdEver, 2, false);
  epd.setRotation(0);
  epd.setFullWindow();
  epd.firstPage();
  do {
    epd.fillScreen(GxEPD_WHITE);
    epd.setTextColor(GxEPD_BLACK);
    char b[32];
    epd.setFont(&FreeSansBold9pt7b);
    epd.setCursor(12, 28);
    epd.print("DAWKA l/ha   zadana / rzeczywista");
    epd.setFont(&FreeSansBold18pt7b);
    snprintf(b, sizeof b, "%u / %u", d.targetLha, d.running ? d.actualLha : 0);
    epd.setCursor(12, 80);
    epd.print(b);
    epd.setFont(&FreeSansBold9pt7b);
    epd.setCursor(12, 130);
    epd.print("CISNIENIE bar");
    epd.setCursor(212, 130);
    epd.print("ZBIORNIK");
    epd.setFont(&FreeSansBold18pt7b);
    if (d.pressureDeci >= 0) snprintf(b, sizeof b, "%d,%d", d.pressureDeci / 10, d.pressureDeci % 10);
    else snprintf(b, sizeof b, "-");
    epd.setCursor(12, 180);
    epd.print(b);
    if (d.tankPct >= 0) snprintf(b, sizeof b, "%d %%", d.tankPct);
    else snprintf(b, sizeof b, "-");
    epd.setCursor(212, 180);
    epd.print(b);
    epd.setFont(&FreeSansBold9pt7b);
    epd.setCursor(12, 240);
    epd.print(d.running ? "OPRYSK: START" : "OPRYSK: STOP");
    epd.setCursor(212, 240);
    epd.print(d.autoRate ? "DAWKA: AUTO" : "DAWKA: RECZNIE");
    epd.setCursor(12, 285);
    snprintf(b, sizeof b, "bateria panelu %d %%", battery < 0 ? 0 : battery);
    epd.print(b);
  } while (epd.nextPage());
  epd.hibernate();
  digitalWrite(PIN_EPD_NPWR, HIGH);
  epdEver = true;
  epdShown = d;
}

static bool epdChanged(const Display& a, const Display& b) {
  return a.targetLha != b.targetLha || a.actualLha / 2 != b.actualLha / 2 || a.pressureDeci != b.pressureDeci ||
         a.tankPct != b.tankPct || a.running != b.running || a.autoRate != b.autoRate;
}

// ---------------------------------------------------------------- BLE
class ClientCb : public BLEClientCallbacks {
  void onConnect(BLEClient*) override { connected = true; }
  void onDisconnect(BLEClient*) override { connected = false; }
};

static void onDisplay(BLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  if (len < 12) return;
  portENTER_CRITICAL(&dispMux);
  memcpy(dispRaw, data, 12);
  dispNew = true;
  portEXIT_CRITICAL(&dispMux);
}

class ScanCb : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    if (!dev.haveServiceUUID() || !dev.isAdvertisingService(BLEUUID(SS_PANEL_SERVICE))) return;
    // panel hydrauliki tylko z płytką w trybie „Hydraulika”, panel oprysku tylko z pozostałymi
    bool hydBoard = dev.haveName() && String(dev.getName().c_str()).indexOf("Hydraulika") >= 0;
    if (hydBoard != hydraulic) return;
    String a = dev.getAddress().toString().c_str();
    if (!pairing && savedAddr.length() && a != savedAddr) return;
    BLEDevice::getScan()->stop();
    if (target) delete target;
    target = new BLEAddress(dev.getAddress());
  }
};

static ScanCb scanCb;
static ClientCb clientCb;

static bool bleConnect() {
  if (!target) return false;
  if (!client) {
    client = BLEDevice::createClient();
    client->setClientCallbacks(&clientCb);
  }
  if (!client->connect(*target)) return false;
  BLERemoteService* svc = client->getService(SS_PANEL_SERVICE);
  if (!svc) { client->disconnect(); return false; }
  repChar = svc->getCharacteristic(SS_PANEL_REPORT);
  BLERemoteCharacteristic* disp = svc->getCharacteristic(SS_PANEL_DISPLAY);
  if (!repChar || !disp) { client->disconnect(); return false; }
  if (disp->canNotify()) disp->registerForNotify(onDisplay);
  String a = target->toString().c_str();
  if (a != savedAddr) {  // parowanie: zapamiętaj płytkę
    Preferences p;
    p.begin("panel", false);
    p.putString("plytka", a);
    p.end();
    savedAddr = a;
  }
  pairing = false;
  return true;
}

static void bleStep(uint32_t now) {
  static uint32_t lastTry = 0;
  if (connected || now - lastTry < 3000) return;
  lastTry = now;
  if (target && bleConnect()) return;
  BLEScan* sc = BLEDevice::getScan();
  sc->setAdvertisedDeviceCallbacks(&scanCb, false);
  sc->setActiveScan(true);
  sc->start(2, false);  // 2 s, blokujące — wystarcza przy szukaniu (diody i tak tylko migają)
}

// ---------------------------------------------------------------- uśpienie
static void goSleep() {
  digitalWrite(PIN_LED_SDB, LOW);
  digitalWrite(PIN_ROL_PWR, LOW);
  digitalWrite(PIN_EPD_NPWR, HIGH);
  digitalWrite(PIN_REG_SLEEP, LOW);
  uint64_t mask = (1ULL << PIN_EXP_INT) | (1ULL << PIN_START) | (1ULL << PIN_ROL_PRESS);
  esp_sleep_enable_ext1_wakeup(mask, ESP_EXT1_WAKEUP_ANY_LOW);
  esp_deep_sleep_start();
}

void setup() {
  pinMode(PIN_LED_SDB, OUTPUT);
  digitalWrite(PIN_LED_SDB, LOW);
  pinMode(PIN_EPD_NPWR, OUTPUT);
  digitalWrite(PIN_EPD_NPWR, HIGH);
  pinMode(PIN_BAT_EN, OUTPUT);
  digitalWrite(PIN_BAT_EN, LOW);
  pinMode(PIN_ROL_PWR, OUTPUT);
  digitalWrite(PIN_ROL_PWR, HIGH);  // roller zasilany przy pracy
  pinMode(PIN_REG_SLEEP, OUTPUT);
  digitalWrite(PIN_REG_SLEEP, HIGH);
  pinMode(PIN_EXP_INT, INPUT_PULLUP);
  pinMode(PIN_START, INPUT_PULLUP);
  pinMode(PIN_ROL_PRESS, INPUT_PULLUP);
  pinMode(PIN_ROL_A, INPUT);
  pinMode(PIN_ROL_B, INPUT);
  // identyfikacja: 100 k do masy = panel oprysku; bez rezystora (podciągnięty) = panel hydrauliki
  pinMode(PIN_ID, INPUT_PULLUP);
  delay(2);
  hydraulic = analogReadMilliVolts(PIN_ID) > 2900;

  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  SPI.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, PIN_EPD_CS);
  ledsInit();

  Preferences p;
  p.begin("panel", true);
  savedAddr = p.getString("plytka", "");
  p.end();
  pairing = digitalRead(PIN_START) == LOW || savedAddr.length() == 0;
  BLEDevice::init(hydraulic ? "SmartSteer Panel H" : "SmartSteer Panel");
  measureBattery();
  lastActivityMs = millis();
}

void loop() {
  uint32_t now = millis();
  roller.feed(digitalRead(PIN_ROL_A), digitalRead(PIN_ROL_B));

  Inputs in;
  in.raw = readInputs();
  in.start = digitalRead(PIN_START) == LOW;
  in.rollerPress = digitalRead(PIN_ROL_PRESS) == LOW;
  uint8_t rep[8];
  buildReport(in, roller.steps(), battery, counter, hydraulic, rep);
  bool changed = memcmp(rep, lastReport, 8) != 0;
  if (changed) lastActivityMs = now;

  bleStep(now);
  if (connected && repChar && (changed || now - lastReportMs >= 100)) {
    counter++;
    rep[7] = counter;
    repChar->writeValue(rep, 8, false);
    memcpy(lastReport, rep, 8);
    lastReportMs = now;
    lastActivityMs = now;
  }

  if (dispNew) {
    portENTER_CRITICAL(&dispMux);
    uint8_t d[12];
    memcpy(d, dispRaw, 12);
    dispNew = false;
    portEXIT_CRITICAL(&dispMux);
    decodeDisplay(d, 12, shown);
  }
  if (now - lastLedMs >= 50) {
    lastLedMs = now;
    uint8_t pwm[LED_CHANNELS];
    Link l = connected ? Link::CONNECTED : (pairing ? Link::PAIRING : Link::SEARCHING);
    ledPwm(shown, l, battery, (now / 250) & 1, pwm, hydraulic);
    ledsWrite(pwm);
  }
  if (connected && now - lastEpdMs >= 5000 && (!epdEver || epdChanged(shown, epdShown))) {
    lastEpdMs = now;
    epdDraw(shown);
  }
  if (now - lastBatMs >= 60000) {
    lastBatMs = now;
    measureBattery();
  }
  if (!connected && now - lastActivityMs > SLEEP_AFTER_MS) goSleep();
  delay(2);
}
