// Wi‑Fi i UDP trybu AgOpenGPS (etap 18b) — wspólne dla pełnej płytki i Lite. GPLv3.
// Płytka łączy się z siecią AgIO (router / punkt dostępu tabletu) jako 192.168.5.123, słucha UDP 8888, odpowiada na 9999.
// Hasło ustawia się raz przez USB (monitor portu, 115200, koniec linii \n):  WIFI nazwa_sieci haslo
// „WIFI -” kasuje (Wi‑Fi wyłączone). Bez zapisanej sieci Wi‑Fi w ogóle nie startuje.
// Etap 21: w tej samej sieci płytka jest też modułem AgOpenGPS Rate Control (UDP 28888 → 29999, numer modułu
// „RC ID n” przez USB, domyślnie 0). Pierwszeństwo: Navigator > Rate Control > AgOpenGPS (PGN 239).
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#include "aog.h"
#include "rc.h"

namespace ss {

class NetAog {
 public:
  void begin() {
    Preferences p;
    p.begin("ss", true);
    ssid_ = p.getString("wifi_ssid", "");
    pass_ = p.getString("wifi_pass", "");
    base_.sectionCount = p.getUChar("sekcje", MAX_SECTIONS);
    base_.threePin = p.getBool("trzypin", true);
    base_.motor = p.getBool("silniczek", false);
    base_.twoPinDriveMs = p.getUShort("czas2pin", 3000);
    rc_.setModuleId(p.getUChar("rc_id", 0));
    p.end();
    if (ssid_.length() == 0) return;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.config(IPAddress(192, 168, 5, 123), IPAddress(192, 168, 5, 1), IPAddress(255, 255, 255, 0));
    WiFi.begin(ssid_.c_str(), pass_.c_str());
    udp_.begin(8888);
    udpRc_.begin(RC_PORT_IN);
    on_ = true;
  }

  // Linia tekstu z USB (polecenie WIFI). true = rozpoznana.
  bool line(const String& l) {
    if (l.startsWith("RC ID ")) {
      int id = l.substring(6).toInt();
      Preferences p;
      p.begin("ss", false);
      p.putUChar("rc_id", (uint8_t)(id & 0x0F));
      p.end();
      rc_.setModuleId((uint8_t)id);
      Serial.printf("RC ID: %d\n", id & 0x0F);
      return true;
    }
    if (!l.startsWith("WIFI ")) return false;
    String a = l.substring(5);
    a.trim();
    Preferences p;
    p.begin("ss", false);
    if (a == "-") {
      p.remove("wifi_ssid");
      p.remove("wifi_pass");
      Serial.println("WIFI: skasowane, restart");
    } else {
      int sp = a.indexOf(' ');
      p.putString("wifi_ssid", sp < 0 ? a : a.substring(0, sp));
      p.putString("wifi_pass", sp < 0 ? "" : a.substring(sp + 1));
      Serial.println("WIFI: zapisane, restart");
    }
    p.end();
    delay(200);
    ESP.restart();
    return true;
  }

  // Zapamiętuje ustawienia zaworów z Navigatora (używane, gdy steruje AgOpenGPS). Zapis tylko przy zmianie.
  void navigatorCommand(const Command& c, uint32_t nowMs) {
    lastNavMs_ = nowMs;
    navSeen_ = true;
    if (c.sectionCount == base_.sectionCount && c.threePin == base_.threePin && c.motor == base_.motor &&
        c.twoPinDriveMs == base_.twoPinDriveMs)
      return;
    base_.sectionCount = c.sectionCount;
    base_.threePin = c.threePin;
    base_.motor = c.motor;
    base_.twoPinDriveMs = c.twoPinDriveMs;
    Preferences p;
    p.begin("ss", false);
    p.putUChar("sekcje", c.sectionCount);
    p.putBool("trzypin", c.threePin);
    p.putBool("silniczek", c.motor);
    p.putUShort("czas2pin", c.twoPinDriveMs);
    p.end();
  }

  // Odbiór UDP; true = nowe polecenie w cmd (Navigator milczy > 1 s): z Rate Control (co 100 ms, z impulsem zaworu
  // regulacyjnego w cmd.regPulseMs) albo z AgOpenGPS (PGN 239). periodUs / pulses / pressureCb — przepływomierz
  // i ciśnienie płytki do regulatora i raportów RC.
  bool poll(uint32_t nowMs, Command& cmd, uint32_t periodUs, uint32_t pulses, int32_t pressureCb) {
    if (!on_) return false;
    // Rate Control
    int rn;
    while ((rn = udpRc_.parsePacket()) > 0) {
      uint8_t buf[64];
      int len = udpRc_.read(buf, sizeof(buf));
      if (len > 0) rc_.udp(buf, (size_t)len, nowMs);
    }
    rc_.step(nowMs);
    bool rcCmd = false;
    if (nowMs - lastRcMs_ >= 100) {
      lastRcMs_ = nowMs;
      rc_.flow(periodUs, pulses, nowMs);
      if (rc_.active(nowMs) && !navigatorActive(nowMs)) {
        cmd = rc_.command(base_);
        rcCmd = true;
      }
      if (nowMs - lastRcRepMs_ >= 200 && WiFi.isConnected()) {
        lastRcRepMs_ = nowMs;
        IPAddress me = WiFi.localIP();
        IPAddress dest(me[0], me[1], me[2], 255);
        uint8_t r[29];
        size_t k;
        if (rc_.active(nowMs)) {
          k = rc_.report32400(r);
          sendRc(dest, r, k);
        }
        k = rc_.report32401(pressureCb, r);
        sendRc(dest, r, k);
        if (nowMs - lastRcIdMs_ >= 2000) {
          lastRcIdMs_ = nowMs;
          uint8_t mac[6];
          WiFi.macAddress(mac);
          k = rc_.report32403(mac, r);
          sendRc(dest, r, k);
        }
      }
    }
    if (rcCmd) return true;
    bool got = false;
    int n;
    while ((n = udp_.parsePacket()) > 0) {
      uint8_t buf[64], reply[16];
      int len = udp_.read(buf, sizeof(buf));
      if (len <= 0) continue;
      IPAddress me = WiFi.localIP(), src = udp_.remoteIP();
      const uint8_t myIp[4] = {me[0], me[1], me[2], me[3]}, srcIp[4] = {src[0], src[1], src[2], src[3]};
      uint8_t before = aog_.counter();
      size_t r = aog_.udp(buf, (size_t)len, nowMs, myIp, srcIp, reply);
      if (r) {
        IPAddress dest = buf[3] == 202 ? IPAddress(255, 255, 255, 255) : IPAddress(me[0], me[1], me[2], 255);
        udp_.beginPacket(dest, 9999);
        udp_.write(reply, r);
        udp_.endPacket();
      }
      if (aog_.counter() != before) got = true;
    }
    if (!got || navigatorActive(nowMs) || rc_.active(nowMs)) return false;
    cmd = aog_.command(base_);
    return true;
  }

  bool navigatorActive(uint32_t nowMs) const { return navSeen_ && nowMs - lastNavMs_ <= AOG_NAVIGATOR_MS; }
  bool aogActive(uint32_t nowMs) const {
    return on_ && (aog_.active(nowMs) || rc_.active(nowMs)) && !navigatorActive(nowMs);
  }

 private:
  void sendRc(const IPAddress& dest, const uint8_t* d, size_t n) {
    udpRc_.beginPacket(dest, RC_PORT_OUT);
    udpRc_.write(d, n);
    udpRc_.endPacket();
  }

  WiFiUDP udp_, udpRc_;
  RateControl rc_;
  uint32_t lastRcMs_ = 0, lastRcRepMs_ = 0, lastRcIdMs_ = 0;
  AogMachine aog_;
  Command base_;
  String ssid_, pass_;
  bool on_ = false, navSeen_ = false;
  uint32_t lastNavMs_ = 0;
};

}  // namespace ss
