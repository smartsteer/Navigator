// Firmware płytki Maszyna Lite SmartSteer (ESP32-WROOM-32E, 15 × DRV8870) — etap 16Lc.
// Ten sam protokół i logika co pełna płytka (machine.cpp, protocol.cpp, sensors.cpp); inaczej:
// 4 × 74HC595 (2 bity na mostek), prąd każdego mostka przez 74HC4067 → koniec ruchu zaworu / silniczka po prądzie,
// błędy wyjść z pomiaru prądu (zamiast nFAULT), ciśnienie i zasilanie z ADC1 ESP32, brak GPS na płytce.
// Protokół: docs/MASZYNA.md. Licencja GPLv3.
#include <Arduino.h>
#include <BluetoothSerial.h>
#include <SPI.h>
#include <driver/twai.h>
#include <esp_task_wdt.h>

#include "config_lite.h"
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

static int32_t pressureCb = -1;
static uint8_t supplyDv = 0;
static uint32_t lastStatusMs = 0, lastTickMs = 0, lastMuxMs = 0, lastAdcMs = 0;
static int muxOut = 0;  // wyjście Lite 0–14, którego prąd jest teraz na multiplekserze

static void IRAM_ATTR onFlowPulse() {
  portENTER_CRITICAL_ISR(&flowMux);
  flow.pulse(micros());
  portEXIT_CRITICAL_ISR(&flowMux);
}

// 4 bajty do 74HC595: pierwszy wysłany trafia do ostatniego rejestru (bity 24–31), RCLK zatrzaskuje.
static void writeOutputs(uint32_t bits) {
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  for (int r = 3; r >= 0; r--) SPI.transfer((uint8_t)(bits >> (8 * r)));
  SPI.endTransaction();
  digitalWrite(PIN_RCLK, HIGH);
  delayMicroseconds(1);
  digitalWrite(PIN_RCLK, LOW);
}

static void muxSelect(int out) {
  uint8_t ch = LITE_MUX_CH[out];
  digitalWrite(PIN_MUX_S0, ch & 1);
  digitalWrite(PIN_MUX_S1, (ch >> 1) & 1);
  digitalWrite(PIN_MUX_S2, (ch >> 2) & 1);
  digitalWrite(PIN_MUX_S3, (ch >> 3) & 1);
}

// Co MUX_SETTLE_MS: odczyt prądu wybranego wyjścia, przełączenie na następne.
static void muxStep(uint32_t now) {
  if (now - lastMuxMs < MUX_SETTLE_MS) return;
  lastMuxMs = now;
  uint16_t mA = shuntMilliAmps((float)analogReadMilliVolts(PIN_MUX_ADC));
  int b = bridgeOfLiteOutput(muxOut);
  if (gates.owns() && gates.isGateBridge(b)) gates.current(b, mA, now);  // zasuwa: koniec ruchu po prądzie
  else machine.current(b, mA, now);
  muxOut = (muxOut + 1) % (LITE_OUTPUTS - 1);  // bez zaworu regulacyjnego (krótkie impulsy, bez końca po prądzie)
  muxSelect(muxOut);
}

static void adcStep(uint32_t now) {
  if (now - lastAdcMs < 50) return;
  lastAdcMs = now;
  gateVolts = analogReadMilliVolts(PIN_PRESS) / 1000.0f;
  pressureCb = pressureCentiBar(gateVolts, PRESSURE_INPUT, PRESSURE_RANGE_BAR);
  if (gates.cfg[0].sensor) gates.sensorVolts(0, gateVolts, now);
  supplyDv = supplyDeciVoltsLite(analogReadMilliVolts(PIN_SUPPLY) / 1000.0f);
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
  machine.currentFaults(s.sectionFaults, mf);
  s.supplyDeciVolts = supplyDv;
  if (supplyFault(supplyDv)) mf |= FAULT_SUPPLY;
  s.faults = mf;
  s.speedCentiKmh = -1;  // brak GPS na płytce Lite — prędkość z Navigatora

  s.aogMode = net.aogActive(now);  // prądy silnika 15 A i lamp: brak pomiaru na Lite (−1)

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
    encodeCanExtra(s, d);
    canSend(CAN_EXTRA, d, 4);
    if (panel.relay.everSeen()) {
      panel.relay.data(now, d);
      canSend(CAN_PANEL_REPORT, d, 8);
    }
  }

  if (gates.active()) sendSpreaderStatus(now);

  bool blink = (now / 250) & 1;
  bool fs = gates.active() ? gates.failsafe() : machine.failsafe();
  digitalWrite(PIN_LED_G, fs ? blink : HIGH);
  digitalWrite(PIN_LED_R, (s.sectionFaults || s.faults || (gates.active() && (gates.error(0) || gates.error(1)))) ? HIGH : LOW);
}

void setup() {
  // Najpierw stan bezpieczny: wyjścia rejestrów odcięte (rezystory 10 k do masy na IN = mostki 0/0), lampy wyłączone.
  pinMode(PIN_NOE, OUTPUT);
  digitalWrite(PIN_NOE, HIGH);
  pinMode(PIN_LAMP, OUTPUT);
  digitalWrite(PIN_LAMP, LOW);
  pinMode(PIN_RCLK, OUTPUT);
  digitalWrite(PIN_RCLK, LOW);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_JP_CAN, INPUT);
  pinMode(PIN_FLOW, INPUT);
  delay(1);
  bool canJumperOpen = digitalRead(PIN_JP_CAN) == HIGH;  // przed SPI.begin (GPIO19 = domyślny MISO VSPI)
  pinMode(PIN_MUX_S0, OUTPUT);
  pinMode(PIN_MUX_S1, OUTPUT);
  pinMode(PIN_MUX_S2, OUTPUT);
  pinMode(PIN_MUX_S3, OUTPUT);
  muxSelect(0);
  analogSetPinAttenuation(PIN_MUX_ADC, ADC_0db);
  analogSetPinAttenuation(PIN_PRESS, ADC_11db);
  analogSetPinAttenuation(PIN_SUPPLY, ADC_11db);

  SPI.begin(PIN_SCK, -1, PIN_MOSI);
  writeOutputs(0);
  digitalWrite(PIN_NOE, LOW);  // rejestry wyzerowane — można włączyć wyjścia

  Serial.begin(115200);
  bt.begin(SS_BT_NAME);
  hydMode = hydrLoad(hyd);
  gatesLoad(gates);
  // nazwa BLE odróżnia płytkę hydrauliki — panel hydrauliki łączy się tylko z nią, panel oprysku nigdy
  panel.begin(hydMode ? "SmartSteer Hydraulika" : SS_BT_NAME);
  if (canJumperOpen) canBegin();
  attachInterrupt(digitalPinToInterrupt(PIN_FLOW), onFlowPulse, RISING);
  net.begin();

  esp_task_wdt_init(2, true);  // zawieszenie > 2 s → reset (po resecie nOE = 1, mostki 0/0)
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
  muxStep(now);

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
      writeOutputs(liteBits(hd));
      if (now - hydLastDispMs >= 100) {
        hydLastDispMs = now;
        uint8_t disp[12];
        hyd.display(disp);
        panel.relay.display(disp, 12);
      }
    } else {
      machine.tickLite(now);
      Drive d[BRIDGES];
      for (int b = 0; b < BRIDGES; b++) d[b] = machine.drive(b);
      gates.tick(now, d);  // rozsiewacz: mostki zasuw zamiast sekcji (tylko gdy przychodzi PGN 164)
      writeOutputs(liteBits(d));
    }
    digitalWrite(PIN_LAMP, !hydMode && machine.lights() ? HIGH : LOW);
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
