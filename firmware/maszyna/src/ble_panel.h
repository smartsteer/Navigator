// Panel przełączników przez Bluetooth LE (etap 22d) — wspólne dla pełnej płytki i Lite. GPLv3.
// Płytka = serwer GATT (obok Bluetooth SPP do tabletu). Panel = klient: zapisuje raport (8 bajtów = dane PGN 162),
// dostaje powiadomienia z danymi PGN 163 (12 bajtów). Jeden panel naraz; parowanie robi panel (START przy włączaniu).
#pragma once
#include <Arduino.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>

#include "protocol.h"

namespace ss {

// UUID usługi i cech panelu SmartSteer — te same w firmware/panel/src/main.cpp.
#define SS_PANEL_SERVICE "8f2a1600-5c1e-4b8a-9d6e-53534d415a00"
#define SS_PANEL_REPORT "8f2a1601-5c1e-4b8a-9d6e-53534d415a00"
#define SS_PANEL_DISPLAY "8f2a1602-5c1e-4b8a-9d6e-53534d415a00"

class BlePanel : public BLEServerCallbacks, public BLECharacteristicCallbacks {
 public:
  PanelRelay relay;

  void begin(const char* name) {
    BLEDevice::init(name);
    BLEServer* srv = BLEDevice::createServer();
    srv->setCallbacks(this);
    BLEService* svc = srv->createService(SS_PANEL_SERVICE);
    BLECharacteristic* rep = svc->createCharacteristic(
        SS_PANEL_REPORT, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
    rep->setCallbacks(this);
    disp_ = svc->createCharacteristic(SS_PANEL_DISPLAY, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
    disp_->addDescriptor(new BLE2902());
    svc->start();
    BLEAdvertising* adv = BLEDevice::getAdvertising();
    adv->addServiceUUID(SS_PANEL_SERVICE);
    adv->setScanResponse(true);
    BLEDevice::startAdvertising();
  }

  // Wywoływać w pętli: nowe dane PGN 163 → powiadomienie panelu.
  void loop() {
    if (relay.displayFresh() && connected_) {
      disp_->setValue((uint8_t*)relay.displayData(), PANEL_DISPLAY_LEN);
      disp_->notify();
    }
    if (restartAdv_) {
      restartAdv_ = false;
      BLEDevice::startAdvertising();
    }
  }

  void onConnect(BLEServer*) override { connected_ = true; }
  void onDisconnect(BLEServer*) override {
    connected_ = false;
    relay.disconnected();
    restartAdv_ = true;  // znów widoczna dla panelu
  }
  void onWrite(BLECharacteristic* c) override {
    std::string v = c->getValue();
    relay.report((const uint8_t*)v.data(), v.size(), millis());
  }

 private:
  BLECharacteristic* disp_ = nullptr;
  volatile bool connected_ = false, restartAdv_ = false;
};

}  // namespace ss
