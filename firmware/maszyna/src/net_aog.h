// Wi‑Fi i UDP trybu AgOpenGPS (etap 18b) — wspólne dla pełnej płytki i Lite. GPLv3.
// Płytka łączy się z siecią AgIO (router / punkt dostępu tabletu) jako 192.168.5.123, słucha UDP 8888, odpowiada na 9999.
// Hasło ustawia się raz przez USB (monitor portu, 115200, koniec linii \n):  WIFI nazwa_sieci haslo
// „WIFI -” kasuje (Wi‑Fi wyłączone). Bez zapisanej sieci Wi‑Fi w ogóle nie startuje.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#include "aog.h"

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
    p.end();
    if (ssid_.length() == 0) return;
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.config(IPAddress(192, 168, 5, 123), IPAddress(192, 168, 5, 1), IPAddress(255, 255, 255, 0));
    WiFi.begin(ssid_.c_str(), pass_.c_str());
    udp_.begin(8888);
    on_ = true;
  }

  // Linia tekstu z USB (polecenie WIFI). true = rozpoznana.
  bool line(const String& l) {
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

  // Odbiór UDP; true = nowe polecenie z AgOpenGPS w cmd (Navigator milczy > 1 s).
  bool poll(uint32_t nowMs, Command& cmd) {
    if (!on_) return false;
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
    if (!got || navigatorActive(nowMs)) return false;
    cmd = aog_.command(base_);
    return true;
  }

  bool navigatorActive(uint32_t nowMs) const { return navSeen_ && nowMs - lastNavMs_ <= AOG_NAVIGATOR_MS; }
  bool aogActive(uint32_t nowMs) const { return on_ && aog_.active(nowMs) && !navigatorActive(nowMs); }

 private:
  WiFiUDP udp_;
  AogMachine aog_;
  Command base_;
  String ssid_, pass_;
  bool on_ = false, navSeen_ = false;
  uint32_t lastNavMs_ = 0;
};

}  // namespace ss
