// Ustawienia płytki Maszyna Lite (piny wg hardware/maszyna-lite/kicad/lite.py i hardware/maszyna-lite/README.md).
#pragma once
#include "sensors.h"

#define SS_FW_VERSION "0.1 (etap 16Lc, Lite)"
#define SS_BT_NAME "SmartSteer Maszyna Lite"

// SPI (tylko zapis) do łańcucha 4 × 74HC595: IN1/IN2 15 mostków DRV8870
#define PIN_SCK 18
#define PIN_MOSI 23
#define PIN_RCLK 5     // zatrzaśnięcie 74HC595
#define PIN_NOE 4      // ~OE 74HC595 (10 k do 3,3 V: po resecie wyjścia odcięte, mostki 0/0)
// Multiplekser 74HC4067: prąd wybranego mostka → ADC1
#define PIN_MUX_S0 16
#define PIN_MUX_S1 17
#define PIN_MUX_S2 13
#define PIN_MUX_S3 14
#define PIN_MUX_ADC 34  // ADC1_CH6, 0 dB (bocznik 0,15 Ω: 0,3 V przy 2 A)
#define PIN_PRESS 36    // ADC1_CH0 (SENSOR_VP), dzielnik 10k/20k
#define PIN_SUPPLY 39   // ADC1_CH3 (SENSOR_VN), dzielnik 100k/15k
#define PIN_FLOW 35
#define PIN_CAN_TX 32
#define PIN_CAN_RX 33
#define PIN_LAMP 25    // bramka AO3400 → cewka przekaźnika lamp w wiązce
#define PIN_LED_G 26
#define PIN_LED_R 27
#define PIN_JP_CAN 19  // zworka: założona (0) = bez CAN, tylko USB / Bluetooth

#define MUX_SETTLE_MS 3  // filtr RC 1 kΩ / 1 µF na kanale ≈ 1 ms; 15 kanałów ≈ 45 ms na obieg

// Czujnik ciśnienia — do czasu ustawień z Navigatora (etap 18b) wpisane tutaj.
static const ss::PressureInput PRESSURE_INPUT = ss::PressureInput::VOLT_05_45;
static const float PRESSURE_RANGE_BAR = 10.0f;
