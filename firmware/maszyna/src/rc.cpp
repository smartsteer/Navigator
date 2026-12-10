// Zgodność z AgOpenGPS Rate Control (etap 21). Opis i pochodzenie: rc.h. GPLv3.
// Na podstawie AOG_RC (© SK21 i współtwórcy, GPLv3), Modules/ESP32 Rate/RC_ESP32/{Receive,Send,PID,Rate}.ino.
#include "rc.h"

#include <math.h>
#include <string.h>

namespace ss {

static uint8_t rcCrc(const uint8_t* d, size_t n) {
  uint8_t s = 0;
  for (size_t i = 0; i < n; i++) s += d[i];
  return s;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

bool RateControl::udp(const uint8_t* p, size_t n, uint32_t nowMs) {
  if (n < 3) return false;
  uint16_t pgn = (uint16_t)(p[0] | (p[1] << 8));
  if (pgn == 32500 && n >= 14) {  // ustawienia dawki: Mod/Sen, dawka ×1000, kalibracja ×1000, polecenie, ręczne PWM, flagi
    if (rcCrc(p, 13) != p[13] || (p[2] >> 4) != id_ || (p[2] & 0x0F) != 0) return false;
    targetUpm_ = (float)(p[3] | ((uint32_t)p[4] << 8) | ((uint32_t)p[5] << 16)) * 0.001f;
    meterCal_ = (float)(p[6] | ((uint32_t)p[7] << 8) | ((uint32_t)p[8] << 16)) * 0.001f;
    uint8_t c = p[9];
    if (c & 1) totalPulses_ = 0;
    controlType_ = (uint8_t)(((c >> 1) & 1) + ((c >> 2) & 1) * 2 + ((c >> 3) & 1) * 4);
    masterOn_ = c & 16;
    autoOn_ = c & 64;
    flowExpected_ = (p[12] & 1) == 0;
    manual_ = (int16_t)(p[10] | (p[11] << 8));
    seen_ = true;
    lastMs_ = nowMs;
    return true;
  }
  if (pgn == 32501 && n >= 11) {  // przekaźniki (sekcje) 0–15
    if (rcCrc(p, 10) != p[10] || (p[2] >> 4) != id_) return false;
    relays_ = (uint16_t)(p[3] | (p[4] << 8));
    return true;
  }
  if (pgn == 32502 && n >= 24) {  // ustawienia regulatora
    if (rcCrc(p, 23) != p[23] || (p[2] >> 4) != id_ || (p[2] & 0x0F) != 0) return false;
    maxPwm_ = 255.0f * p[3] / 100.0f;
    minPwm_ = 255.0f * p[4] / 100.0f;
    kp_ = p[5] / 100.0f;
    ki_ = p[6] / 100.0f;
    deadband_ = p[7] / 1000.0f;   // % ×10 → ułamek
    brakePoint_ = p[8];
    slowAdjust_ = p[9];
    maxIntegral_ = p[11] / 10.0f;
    pidTimeMs_ = p[18] ? p[18] : 50;
    return true;
  }
  return false;
}

void RateControl::flow(uint32_t periodUs, uint32_t pulseCount, uint32_t nowMs) {
  if (!havePulses_) {
    havePulses_ = true;
    pulsesLast_ = pulseCount;
    pulses0_ = pulseCount;
  }
  uint32_t d = pulseCount - pulsesLast_;
  pulsesLast_ = pulseCount;
  totalPulses_ += d;
  if (d) lastPulseMs_ = nowMs;
  if (periodUs > 0 && (int32_t)(nowMs - lastPulseMs_) <= (int32_t)RC_FLOW_TIMEOUT_MS) {
    float hz = 1000000.0f / periodUs;
    hz_ = hz * 0.8f + hz_ * 0.2f;  // jak w Rate.ino (GetUPM)
    upm_ = meterCal_ > 0 ? 60.0f * hz_ / meterCal_ : 0;
  } else {
    hz_ = 0;
    upm_ = 0;
  }
}

float RateControl::step(uint32_t nowMs) {
  bool enabled = autoOn_ && masterOn_ && flowExpected_ && targetUpm_ > 0 && relays_ != 0;
  if (!autoOn_) {  // ręcznie: PWM z RC
    float m = manual_;
    if (fabsf(m) > maxPwm_) m = maxPwm_ * (m >= 0 ? 1 : -1);
    pwm_ = (masterOn_ && relays_) ? m : 0;
    integral_ = 0;
    return pwm_;
  }
  if (!enabled) {
    pwm_ = 0;
    integral_ = 0;
    refUpm_ = 0;
    return pwm_;
  }
  if ((int32_t)(nowMs - lastPid_) < (int32_t)pidTimeMs_) return pwm_;
  lastPid_ = nowMs;
  // PIDvalve z AOG_RC: błąd jako ułamek dawki odniesienia (największa zadana w tej pracy), wyjście jako ułamek PWM
  if (targetUpm_ > refUpm_) refUpm_ = targetUpm_;
  float err = targetUpm_ - upm_;
  float band = deadband_ * targetUpm_;
  if (err > band && !errPositive_) { errPositive_ = true; integral_ = 0; }
  else if (err < -band && errPositive_) { errPositive_ = false; integral_ = 0; }
  if (fabsf(err) <= band) {
    pwm_ = 0;
    integral_ = 0;
    return pwm_;
  }
  err = clampf(err, -targetUpm_, targetUpm_);
  float frac = err / refUpm_;
  float authority = maxPwm_ - minPwm_;
  if (authority < 1) authority = 1;
  bool near = fabsf(frac) <= brakePoint_ / 100.0f;
  const float kpScale = 1.2f, kiScale = 0.14f, base = 255.0f;
  if (near) integral_ += clampf(frac * ki_ * kiScale * base, -maxIntegral_, maxIntegral_);
  if (ki_ <= 0) integral_ = 0;
  integral_ = clampf(integral_, -authority, authority);
  float brake = near ? slowAdjust_ / 100.0f : 1.0f;
  float change = frac * kp_ * kpScale * brake * base + integral_;
  if (fabsf(change) < 0.1f) pwm_ = 0;
  else pwm_ = clampf(fabsf(change) + minPwm_, minPwm_, maxPwm_) * (change >= 0 ? 1 : -1);
  return pwm_;
}

Command RateControl::command(const Command& base) {
  Command c = base;
  counter_++;
  c.counter = counter_;
  uint8_t n = base.sectionCount < 1 ? 1 : (base.sectionCount > MAX_SECTIONS ? MAX_SECTIONS : base.sectionCount);
  c.sectionCount = n;
  c.sections = relays_ & (uint16_t)((1u << n) - 1);
  c.mainOpen = masterOn_ && c.sections != 0;
  c.regPulseMs = (int16_t)lroundf(pwm_ / 255.0f * 100.0f);  // zawór „Standard Valve”: PWM = szybkość silnika zaworu
  c.motorPct = 0;
  return c;
}

size_t RateControl::report32400(uint8_t d[15]) const {
  d[0] = 144; d[1] = 126;                 // PGN 32400
  d[2] = (uint8_t)(id_ << 4);             // moduł / czujnik 0
  uint32_t applied = (uint32_t)lroundf(upm_ * 1000.0f);
  d[3] = (uint8_t)applied; d[4] = (uint8_t)(applied >> 8); d[5] = (uint8_t)(applied >> 16);
  uint32_t units = meterCal_ > 0 ? (uint32_t)(totalPulses_ * 10.0f / meterCal_) : 0;
  d[6] = (uint8_t)units; d[7] = (uint8_t)(units >> 8); d[8] = (uint8_t)(units >> 16);
  int16_t pw = (int16_t)pwm_;
  d[9] = (uint8_t)pw; d[10] = (uint8_t)(pw >> 8);
  d[11] = 1;                              // czujnik podłączony
  uint16_t hz = (uint16_t)(hz_ * 10.0f);
  d[12] = (uint8_t)hz; d[13] = (uint8_t)(hz >> 8);
  d[14] = rcCrc(d, 14);
  return 15;
}

size_t RateControl::report32401(int32_t pressureCentiBar, uint8_t d[12]) const {
  memset(d, 0, 12);
  d[0] = 145; d[1] = 126;                 // PGN 32401
  d[2] = id_;
  uint16_t p = pressureCentiBar > 0 ? (uint16_t)(pressureCentiBar / 10) : 0;  // ×0,1 bar — kalibracja w RC
  d[3] = (uint8_t)p; d[4] = (uint8_t)(p >> 8);
  d[10] = 0x20 | 0x08;                    // dobra konfiguracja pinów, Wi‑Fi dobre
  d[11] = rcCrc(d, 11);
  return 12;
}

size_t RateControl::report32403(const uint8_t mac[6], uint8_t d[29]) const {
  memset(d, 0, 29);
  d[0] = 147; d[1] = 126;                 // PGN 32403
  d[2] = id_;
  const char* label = "SmartSteer";
  for (int i = 0; label[i] && i < 16; i++) d[3 + i] = (uint8_t)label[i];
  memcpy(d + 19, mac, 6);
  d[25] = RC_INO_TYPE;
  d[26] = (uint8_t)RC_INO_ID; d[27] = (uint8_t)(RC_INO_ID >> 8);
  d[28] = rcCrc(d, 28);
  return 29;
}

}  // namespace ss
