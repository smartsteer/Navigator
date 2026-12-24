// Firmware płytki Maszyna SmartSteer (ESP32-WROOM-32E) — etap 18a + 18b (AgOpenGPS przez Wi‑Fi, silnik 15 A, prądy).
// Polecenia PGN 160 z Navigatora przez USB-C (CH340C) albo Bluetooth SPP, albo CAN 0x300/0x301 z płytki Ster;
// stan PGN 161 co 100 ms tą samą drogą (CAN: 0x380/0x381/0x383). Protokół: docs/MASZYNA.md.
// Logika (zawory, zabezpieczenie, odczyty) w machine.cpp / sensors.cpp — testowana na komputerze (test/).
// Licencja GPLv3.
#include <Arduino.h>
#include <BluetoothSerial.h>
#include <SPI.h>
#include <Wire.h>
#include <driver/twai.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "ble_panel.h"
#include "gates_cfg.h"
#include "hydr_cfg.h"
#include "machine.h"
#include "net_aog.h"
#include "protocol.h"
#include "sensors.h"

using namespace ss;

static BluetoothSerial bt;
static Machine machine;
static FlowMeter flow;
static NmeaSpeed gps;
static FrameParser usbParser, btParser;
static portMUX_TYPE flowMux = portMUX_INITIALIZER_UNLOCKED;

static bool canEnabled = false;
static uint32_t lastCanRxMs = 0;
static bool canSeen = false;
static Command canCmd;
static BlePanel panel;
static Hydraulics hyd;      // tryb „Hydraulika” (23b)
static bool hydMode = false;
static uint32_t hydLastRep = 0, hydLastDispMs = 0;      // panel przełączników przez BLE (22d)
static Gates gates;         // zasuwy rozsiewacza (20c)
static float gateVolts = 0;  // napięcie wejścia czujnika ciśnienia = potencjometr lewej zasuwy
static NetAog net;          // tryb AgOpenGPS przez Wi‑Fi (18b)
static String usbLine;       // polecenia tekstowe z USB (WIFI …)
static int8_t motorTarget = 0, motorNow = 0;  // silnik 15 A, %
static int32_t lampDa = -1, motorDa = -1;     // prądy ×0,1 A z ADS1115

static uint8_t nFault = 0xFF;
static int32_t pressureCb = -1;
static uint8_t supplyDv = 0;
static uint32_t lastStatusMs = 0, lastTickMs = 0, lastAdcMs = 0;
static uint8_t adcChannel = 0;
static bool adcPending = false;
static bool adcOk = false;

static void IRAM_ATTR onFlowPulse() {
  portENTER_CRITICAL_ISR(&flowMux);
  flow.pulse(micros());
  portEXIT_CRITICAL_ISR(&flowMux);
}

// Jedna transakcja SPI: ~PL wczytuje nFAULT do 74HC165, potem 6 bajtów do 74HC595 (pierwszy bajt
// trafia do ostatniego rejestru), z MISO pierwszy bajt = nFAULT układów 7…0. RCLK zatrzaskuje wyjścia.
static void writeOutputs(uint64_t bits) {
  digitalWrite(PIN_PL, LOW);
  delayMicroseconds(1);
  digitalWrite(PIN_PL, HIGH);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  for (int r = 5; r >= 0; r--) {
    uint8_t in = SPI.transfer((uint8_t)(bits >> (8 * r)));
    if (r == 5) nFault = in;
  }
  SPI.endTransaction();
  digitalWrite(PIN_RCLK, HIGH);
  delayMicroseconds(1);
  digitalWrite(PIN_RCLK, LOW);
}

// ADS1115: pomiar pojedynczy, ±4,096 V, 128 próbek/s; kanały AIN0–AIN3 po kolei (każdy co 200 ms).
static bool adsWrite(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(ADS1115_ADDR);
  Wire.write(reg);
  Wire.write(v >> 8);
  Wire.write(v & 0xFF);
  return Wire.endTransmission() == 0;
}

static bool adsRead(int16_t& v) {
  Wire.beginTransmission(ADS1115_ADDR);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(ADS1115_ADDR, 2) != 2) return false;
  v = (int16_t)((Wire.read() << 8) | Wire.read());
  return true;
}

static void adcStep(uint32_t now) {
  if (now - lastAdcMs < 50) return;
  lastAdcMs = now;
  if (adcPending) {
    int16_t raw;
    adcOk = adsRead(raw);
    if (adcOk) {
      float volts = raw * 4.096f / 32768.0f;
      if (adcChannel == 0) {
        pressureCb = pressureCentiBar(volts, PRESSURE_INPUT, PRESSURE_RANGE_BAR);
        gateVolts = volts;
        if (gates.cfg[0].sensor) gates.sensorVolts(0, volts, now);
      }
      else if (adcChannel == 1) supplyDv = supplyDeciVolts(volts);
      else if (adcChannel == 2) lampDa = lampDeciAmps(volts);
      else motorDa = motorDeciAmps(volts);
    } else {
      pressureCb = -1;
      lampDa = motorDa = -1;
    }
    adcChannel = (adcChannel + 1) & 3;  // AIN0 ciśnienie, AIN1 zasilanie, AIN2 prąd lamp, AIN3 prąd silnika
  }
  uint16_t cfg = 0x8000 | ((4 + adcChannel) << 12) | (1 << 9) | (1 << 8) | (4 << 5) | 3;
  adcPending = adsWrite(0x01, cfg);
}

static void canBegin() {
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, TWAI_MODE_NORMAL);
  g.rx_queue_len = 16;
  g.tx_queue_len = 8;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS();
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  canEnabled = twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
}

static void canSend(uint32_t id, const uint8_t* d, uint8_t len) {
  twai_message_t m = {};
  m.identifier = id;
  m.data_length_code = len;
  memcpy(m.data, d, len);
  twai_transmit(&m, 0);
}

static void canPoll(uint32_t now) {
  if (!canEnabled) return;
  twai_status_info_t st = {};
  if (twai_get_status_info(&st) == ESP_OK && st.state == TWAI_STATE_BUS_OFF) twai_initiate_recovery();
  if (st.state == TWAI_STATE_STOPPED) twai_start();
  twai_message_t m;
  while (twai_receive(&m, 0) == ESP_OK) {
    if (m.extd || m.rtr) continue;
    if (m.identifier == CAN_CMD && decodeCanCmd(m.data, m.data_length_code, canCmd)) {
      machine.command(canCmd, now);
      net.navigatorCommand(canCmd, now);
      gates.release(now);
      lastCanRxMs = now;
      canSeen = true;
    } else if (m.identifier == CAN_SPREADER_CMD) {
      if (!hydMode) gates.command(m.data, m.data_length_code, now);
      lastCanRxMs = now;
      canSeen = true;
    } else if (m.identifier == CAN_PANEL_DISP_A || m.identifier == CAN_PANEL_DISP_B) {
      panel.relay.canDisplayPart(m.identifier, m.data, m.data_length_code);
    } else if (m.identifier == CAN_VALVE) {
      uint8_t counter;
      int16_t ms;
      if (decodeCanValve(m.data, m.data_length_code, counter, ms)) machine.regPulse(counter, ms, now);
    } else if (m.identifier == CAN_MOTOR) {
      uint8_t counter;
      int8_t pct;
      if (decodeCanMotor(m.data, m.data_length_code, counter, pct)) motorTarget = pct;
    }
  }
}

static void handleFrame(FrameParser& p, uint32_t now) {
  if (p.pgn() == PGN_PANEL_DISPLAY) {
    panel.relay.display(p.data(), p.length());
    return;
  }
  if (p.pgn() == PGN_SPREADER_CMD) {
    if (!hydMode) gates.command(p.data(), p.length(), now);
    return;
  }
  if (p.pgn() != PGN_COMMAND) return;
  Command c;
  if (!decodeCommand(p.data(), p.length(), c)) return;
  gates.release(now);  // z powrotem opryskiwacz — zasuwy zamykane, potem mostki wracają do sekcji
  machine.command(c, now);
  machine.regPulse(c.counter, c.regPulseMs, now);
  net.navigatorCommand(c, now);
  motorTarget = c.motorPct;
}

// Silnik 15 A (DRV8701E): PWM 20 kHz, łagodny rozruch 4 %/10 ms, zmiana kierunku przez 0; zabezpieczenie / AgOpenGPS = stop.
static void motorStep(uint32_t now) {
  int target = (hydMode || machine.failsafe() || net.aogActive(now)) ? 0 : motorTarget;
  int cur = motorNow;
  if (cur != 0 && (cur > 0) != (target > 0)) target = 0;
  if (cur < target) cur = cur + 4 > target ? target : cur + 4;
  else if (cur > target) cur = cur - 4 < target ? target : cur - 4;
  motorNow = (int8_t)cur;
  digitalWrite(PIN_MOT_DIR, cur > 0 ? HIGH : LOW);
  ledcWrite(0, (uint32_t)(abs(cur) * 255 / 100));  // 0 = hamowanie (EN = 0)
}

// PGN 165 (stan zasuw) co 100 ms, dopóki płytka obsługuje rozsiewacz; przez Ster: CAN 0x382.
static void sendSpreaderStatus(uint32_t now) {
  uint8_t f[SPREADER_STATUS_FRAME];
  size_t n = gates.statusFrame(f);
  Serial.write(f, n);
  if (bt.hasClient()) bt.write(f, n);
  if (canEnabled && canSeen && now - lastCanRxMs < 1000) canSend(CAN_SPREADER_STATUS, f + 5, SPREADER_STATUS_LEN);
}

static void sendStatus(uint32_t now) {
  Status s;
  s.counter = machine.last().counter;
  s.linkOk = true;
  s.mainOpen = machine.mainOpenNow();
  s.lights = digitalRead(PIN_LAMP) == HIGH;
  s.failsafe = machine.failsafe();
  portENTER_CRITICAL(&flowMux);
  s.pulseCount = flow.count();
  s.pulsePeriodUs = flow.periodUs(micros());
  portEXIT_CRITICAL(&flowMux);
  s.pressureCentiBar = pressureCb;
  uint8_t mf;
  machine.faults(nFault, s.sectionFaults, mf);
  for (int g = 0; g < 2; g++) {
    int b = gates.cfg[g].bridge;
    if (b >= 0 && b < BRIDGES) gates.driverFault(g, !((nFault >> (b / 2)) & 1));
  }
  s.supplyDeciVolts = supplyDv;
  if (adcOk && supplyFault(supplyDv)) mf |= FAULT_SUPPLY;
  s.faults = mf;
  gps.age(now);
  s.speedCentiKmh = gps.speedCentiKmh();
  s.sats = gps.sats();
  s.fix = gps.fix();
  s.motorDeciAmps = motorDa;
  s.lampDeciAmps = lampDa;
  s.aogMode = net.aogActive(now);

  uint8_t f[STATUS_FRAME];
  size_t n = buildStatusFrame(s, f);
  Serial.write(f, n);
  if (bt.hasClient()) bt.write(f, n);
  if (panel.relay.everSeen()) {
    uint8_t pf[PANEL_REPORT_LEN + 6];
    size_t pn = panel.relay.frame(now, pf);
    Serial.write(pf, pn);
    if (bt.hasClient()) bt.write(pf, pn);
  }
  if (canEnabled && canSeen && now - lastCanRxMs < 1000) {
    uint8_t d[8];
    encodeCanFlow(s, d);
    canSend(CAN_FLOW, d, 8);
    encodeCanState(s, d);
    canSend(CAN_STATE, d, 8);
    encodeCanGps(s, d);
    canSend(CAN_GPS, d, 4);
    encodeCanExtra(s, d);
    canSend(CAN_EXTRA, d, 4);
    if (panel.relay.everSeen()) {
      panel.relay.data(now, d);
      canSend(CAN_PANEL_REPORT, d, 8);
    }
  }

  // Diody: zielona = polecenia docierają (miga przy zabezpieczeniu), czerwona = błąd wyjścia / zasilania.
  if (gates.active()) sendSpreaderStatus(now);

  bool blink = (now / 250) & 1;
  bool fs = gates.active() ? gates.failsafe() : machine.failsafe();
  digitalWrite(PIN_LED_G, fs ? blink : HIGH);
  digitalWrite(PIN_LED_R, (s.sectionFaults || s.faults || (gates.active() && (gates.error(0) || gates.error(1)))) ? HIGH : LOW);
}

void setup() {
  // Najpierw stan bezpieczny: mostki uśpione, lampy i silnik wyłączone.
  pinMode(PIN_NSLEEP, OUTPUT);
  digitalWrite(PIN_NSLEEP, LOW);
  pinMode(PIN_LAMP, OUTPUT);
  digitalWrite(PIN_LAMP, LOW);
  pinMode(PIN_MOT_PWM, OUTPUT);
  digitalWrite(PIN_MOT_PWM, LOW);
  pinMode(PIN_MOT_DIR, OUTPUT);
  digitalWrite(PIN_MOT_DIR, LOW);
  pinMode(PIN_RCLK, OUTPUT);
  digitalWrite(PIN_RCLK, LOW);
  pinMode(PIN_PL, OUTPUT);
  digitalWrite(PIN_PL, HIGH);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_JP_CAN, INPUT);
  pinMode(PIN_FLOW, INPUT);

  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  writeOutputs(0);
  digitalWrite(PIN_NSLEEP, HIGH);  // rejestry wyzerowane — można obudzić mostki

  Serial.begin(115200);
  Serial2.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  bt.begin(SS_BT_NAME);
  hydMode = hydrLoad(hyd);
  gatesLoad(gates);
  // nazwa BLE odróżnia płytkę hydrauliki — panel hydrauliki łączy się tylko z nią, panel oprysku nigdy
  panel.begin(hydMode ? "SmartSteer Hydraulika" : SS_BT_NAME);
  if (digitalRead(PIN_JP_CAN) == HIGH) canBegin();
  attachInterrupt(digitalPinToInterrupt(PIN_FLOW), onFlowPulse, RISING);
  ledcSetup(0, 20000, 8);
  ledcAttachPin(PIN_MOT_PWM, 0);
  ledcWrite(0, 0);
  net.begin();

  esp_task_wdt_init(2, true);  // zawieszenie > 2 s → reset (po resecie mostki uśpione)
  esp_task_wdt_add(NULL);
}

void loop() {
  uint32_t now = millis();
  while (Serial.available()) {
    uint8_t b = (uint8_t)Serial.read();
    if (usbParser.feed(b)) handleFrame(usbParser, now);
    if (b == '\n') {
      usbLine.trim();
      if (!hydrLine(usbLine, hyd) && !gatesLine(usbLine, gates, gateVolts)) net.line(usbLine);
      usbLine = "";
    } else if (b >= 0x20 && b < 0x7F && usbLine.length() < 100) {
      usbLine += (char)b;
    } else if (b != '\r') {
      usbLine = "";
    }
  }
  while (bt.available())
    if (btParser.feed((uint8_t)bt.read())) handleFrame(btParser, now);
  while (Serial2.available()) gps.feed((char)Serial2.read());
  canPoll(now);
  {
    // tryby zgodne z AgOpenGPS przez Wi‑Fi: Rate Control (dawka, zawór regulacyjny, sekcje) albo PGN 239 (sekcje)
    portENTER_CRITICAL(&flowMux);
    uint32_t per = flow.periodUs(micros()), cnt = flow.count();
    portEXIT_CRITICAL(&flowMux);
    Command ac;
    if (net.poll(now, ac, per, cnt, pressureCb)) {
      machine.command(ac, now);
      if (ac.regPulseMs) machine.regPulse(ac.counter, ac.regPulseMs, now);
    }
  }

  if (now - lastTickMs >= 10) {
    lastTickMs = now;
    if (hydMode) {
      // hydraulika: wyjścia tylko z panelu (zabezpieczenie 0,3 s w Hydraulics), Navigator nie steruje zaworami
      if (panel.relay.lastMs() != hydLastRep) {
        hydLastRep = panel.relay.lastMs();
        hyd.report(panel.relay.raw(), hydLastRep);
      }
      Drive hd[BRIDGES];
      hyd.tick(now, hd);
      writeOutputs(fullBits(hd));
      if (now - hydLastDispMs >= 100) {
        hydLastDispMs = now;
        uint8_t disp[12];
        hyd.display(disp);
        panel.relay.display(disp, 12);
      }
    } else {
      machine.tick(now);
      Drive d[BRIDGES];
      for (int b = 0; b < BRIDGES; b++) d[b] = machine.drive(b);
      gates.tick(now, d);  // rozsiewacz: mostki zasuw zamiast sekcji (tylko gdy przychodzi PGN 164)
      writeOutputs(fullBits(d));
    }
    digitalWrite(PIN_LAMP, !hydMode && machine.lights() ? HIGH : LOW);
    motorStep(now);
  }
  adcStep(now);
  if (now - lastStatusMs >= 100) {
    lastStatusMs = now;
    sendStatus(now);
  }
  panel.loop();
  esp_task_wdt_reset();
  delay(1);
}
