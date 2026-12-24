// Zasuwy rozsiewacza (etap 20c). Opis: gates.h, docs/MASZYNA.md. GPLv3.
#include "gates.h"

#include <math.h>
#include <string.h>

namespace ss {

bool decodeSpreaderCommand(const uint8_t* d, size_t n, uint8_t& counter, float& leftPct, float& rightPct) {
  if (n < 4) return false;
  counter = d[0];
  uint8_t fl = d[1];
  uint8_t l = d[2] > 200 ? 200 : d[2], r = d[3] > 200 ? 200 : d[3];
  leftPct = (fl & 1) ? l * 0.5f : 0.f;
  rightPct = (fl & 2) ? r * 0.5f : 0.f;
  return true;
}

Gates::Gates() {
  cfg[0].bridge = (int8_t)bridgeOfSection(0);
  cfg[1].bridge = (int8_t)bridgeOfSection(1);
}

bool Gates::command(const uint8_t* d, size_t n, uint32_t nowMs) {
  uint8_t c;
  float t[2];
  if (!decodeSpreaderCommand(d, n, c, t[0], t[1])) return false;
  counter_ = c;
  for (int g = 0; g < 2; g++) {
    if (fabsf(t[g] - g_[g].target) > GATE_DEADBAND) g_[g].err = false;  // nowe polecenie = nowa próba po błędzie ruchu
    g_[g].target = t[g];
  }
  active_ = true;
  released_ = false;
  lastCmdMs_ = nowMs;
  return true;
}

void Gates::release(uint32_t nowMs) {
  if (active_ && !released_) {
    released_ = true;
    releaseMs_ = nowMs;
  }
}

void Gates::sensorVolts(int g, float volts, uint32_t nowMs) {
  if (g < 0 || g > 1) return;
  G& s = g_[g];
  float span = cfg[g].v100 - cfg[g].v0;
  float pct = fabsf(span) < 0.2f ? -100.f : (volts - cfg[g].v0) / span * 100.f;
  if (pct < -10.f || pct > 110.f) {  // przerwa / zwarcie przewodu czujnika albo zła kalibracja
    s.sensorOk = false;
    return;
  }
  s.sensorOk = true;
  s.sensorPos = pct < 0 ? 0.f : pct > 100.f ? 100.f : pct;
  s.sensorMs = nowMs;
}

void Gates::current(int bridge, uint16_t mA, uint32_t nowMs) {
  for (int g = 0; g < 2; g++) {
    if (cfg[g].bridge != bridge) continue;
    G& s = g_[g];
    s.hasI = true;
    if (s.dir == 0 || s.braking) {
      s.low = s.lim = false;
      continue;
    }
    if (mA >= I_MOVE_MA) s.seenI = true;
    if (mA < I_LOW_MA) {
      if (!s.low) s.lowSince = nowMs;
      s.low = true;
    } else {
      s.low = false;
    }
    if (mA >= I_LIMIT_MA) {
      if (!s.lim) s.limSince = nowMs;
      s.lim = true;
    } else {
      s.lim = false;
    }
  }
}

void Gates::driverFault(int g, bool fault) {
  if (g >= 0 && g <= 1) g_[g].drvFault = fault;
}

bool Gates::sensorUsable(int g, uint32_t) const { return cfg[g].sensor && g_[g].sensorOk; }

bool Gates::error(int g) const {
  const G& s = g_[g];
  return s.err || s.drvFault || (cfg[g].sensor && !s.sensorOk);
}

void Gates::start(G& s, int8_t dir, uint32_t nowMs) {
  s.dir = dir;
  s.moveStart = nowMs;
  s.startPos = s.pos;
  s.seenI = s.low = s.lim = false;
  s.overrun = false;
  s.stallRef = s.pos;
  s.stallMs = nowMs;
}

void Gates::stop(G& s, uint32_t nowMs) {
  s.dir = 0;
  s.overrun = false;
  s.braking = true;
  s.brakeUntil = nowMs + GATE_BRAKE_MS;
}

void Gates::stepGate(int g, uint32_t now, uint32_t dt) {
  G& s = g_[g];
  const GateConfig& c = cfg[g];
  if (c.sensor && s.sensorOk && now - s.sensorMs > GATE_SENSOR_AGE_MS) s.sensorOk = false;
  const bool sens = sensorUsable(g, now);
  const uint32_t stroke = c.strokeMs < 500 ? 500 : c.strokeMs;
  const uint32_t overrunMs = stroke / 5 > GATE_OVERRUN_MIN_MS ? stroke / 5 : GATE_OVERRUN_MIN_MS;

  if (sens) {
    s.pos = s.sensorPos;
    s.homed = true;
  } else if (s.dir != 0 && s.pos >= 0) {
    s.pos += s.dir * 100.f * (float)dt / (float)stroke;
    if (s.pos < 0) s.pos = 0;
    if (s.pos > 100) s.pos = 100;
  }

  if (s.braking) {
    if ((int32_t)(now - s.brakeUntil) < 0) return;
    s.braking = false;
  }
  if (s.drvFault) {
    if (s.dir) stop(s, now);
    return;
  }

  float tgt = failsafe_ ? 0.f : s.target;
  if (!s.homed) tgt = 0.f;  // bez czujnika: najpierw zamknięcie do oporu, potem znane położenie
  const bool end0 = tgt <= 0.5f, end100 = tgt >= 99.5f;

  if (s.dir != 0) {
    const uint32_t moving = now - s.moveStart;
    const float endPos = s.dir > 0 ? 100.f : 0.f;
    // koniec ruchu: krańcówka / zatrzymanie (położenie = koniec skoku)
    bool atEnd = false;
    if (s.hasI && !c.relay) {
      if (s.seenI && s.low && now - s.lowSince >= LOW_END_MS) {
        atEnd = true;  // krańcówka rozłączyła
      } else if (s.lim && now - s.limSince >= STALL_END_MS) {
        bool nearEnd = sens ? fabsf(s.pos - endPos) <= 5.f : (!s.homed || fabsf(s.pos - endPos) <= 30.f);
        if (!nearEnd) {
          s.err = true;  // zablokowana w połowie skoku (zbrylony nawóz, przeciążenie)
          stop(s, now);
          return;
        }
        atEnd = true;
      } else if (!s.seenI && moving >= OPEN_MS) {
        bool fromMiddle = s.homed && s.startPos > 2.f && s.startPos < 98.f;
        if (fromMiddle) {
          s.err = true;  // ruch z połowy skoku bez prądu = przerwa w obwodzie siłownika
          stop(s, now);
          return;
        }
        atEnd = true;  // już stała na krańcówce
      }
    }
    if (atEnd) {
      if (!sens) s.pos = endPos;
      s.homed = true;
      stop(s, now);
      return;
    }

    bool reached;
    if (sens) {
      if (fabsf(s.pos - s.stallRef) >= 1.f) {
        s.stallRef = s.pos;
        s.stallMs = now;
      } else if (now - s.stallMs >= GATE_STALL_MS) {
        bool mechEnd = (s.dir < 0 && s.pos <= 3.f) || (s.dir > 0 && s.pos >= 97.f);
        if (!mechEnd) s.err = true;
        stop(s, now);
        return;
      }
      reached = end0 ? s.pos <= 0.5f : end100 ? s.pos >= 99.5f : (s.dir > 0 ? s.pos >= tgt : s.pos <= tgt);
    } else if ((end0 && s.dir < 0) || (end100 && s.dir > 0)) {
      // do końca skoku z zapasem — siłownik staje na krańcówce, położenie się zeruje
      reached = false;
      if (s.pos <= 0.f || s.pos >= 100.f) {
        if (!s.overrun) {
          s.overrun = true;
          s.overrunUntil = now + overrunMs;
        } else if ((int32_t)(now - s.overrunUntil) >= 0) {
          s.pos = endPos;
          s.homed = true;
          reached = true;
        }
      }
    } else {
      reached = s.dir > 0 ? s.pos >= tgt : s.pos <= tgt;
    }
    int8_t want = end0 ? -1 : end100 ? 1 : (tgt > s.pos ? 1 : -1);
    if (reached || want != s.dir) {
      stop(s, now);
      return;
    }
    if (moving > stroke + stroke / 2 + overrunMs) {  // za długo — coś trzyma albo zły czas skoku
      if (sens) s.err = true;
      else {
        s.pos = endPos;
        s.homed = true;
      }
      stop(s, now);
    }
    return;
  }

  if (s.err) return;  // po błędzie ruchu czekamy na nowe polecenie
  if (!sens && s.pos < 0) {
    s.pos = 100.f;  // nieznane — zakładamy najgorsze i zamykamy pełny skok z zapasem
    start(s, -1, now);
    return;
  }
  if (end0) {
    if (sens ? s.pos > 0.5f : s.pos > 0.01f) start(s, -1, now);
  } else if (end100) {
    if (sens ? s.pos < 99.5f : s.pos < 99.99f) start(s, 1, now);
  } else if (fabsf(tgt - s.pos) > GATE_DEADBAND) {
    start(s, tgt > s.pos ? 1 : -1, now);
  }
}

void Gates::tick(uint32_t nowMs, Drive drives[BRIDGES]) {
  uint32_t dt = ticked_ ? nowMs - lastTickMs_ : 0;
  ticked_ = true;
  lastTickMs_ = nowMs;
  if (!active_) return;
  failsafe_ = released_ || nowMs - lastCmdMs_ > GATE_FAILSAFE_MS;
  for (int g = 0; g < 2; g++)
    if (cfg[g].bridge >= 0 && cfg[g].bridge < BRIDGES) stepGate(g, nowMs, dt);

  if (released_) {
    // powrót do opryskiwacza: mostki oddane, gdy obie zasuwy stoją zamknięte (albo po błędzie / za długo)
    bool done = true;
    for (int g = 0; g < 2; g++) {
      const G& s = g_[g];
      if (cfg[g].bridge < 0) continue;
      bool idle = s.dir == 0 && !s.braking;
      bool closed = s.homed && s.pos >= 0 && s.pos <= 0.5f;
      if (!(idle && (closed || error(g)))) done = false;
    }
    uint32_t maxMs = 2 * (cfg[0].strokeMs > cfg[1].strokeMs ? cfg[0].strokeMs : cfg[1].strokeMs) + 3000;
    if (done || nowMs - releaseMs_ > maxMs) {
      active_ = false;
      released_ = false;
      failsafe_ = true;
      return;
    }
  }

  for (int g = 0; g < 2; g++) {
    int b = cfg[g].bridge;
    if (b < 0 || b >= BRIDGES) continue;
    const G& s = g_[g];
    drives[b] = s.braking ? Drive::BRAKE : s.dir > 0 ? Drive::A_HIGH : s.dir < 0 ? Drive::B_HIGH : Drive::OFF;
  }
}

bool Gates::owns() const { return active_; }

void Gates::statusData(uint8_t out[SPREADER_STATUS_LEN]) const {
  out[0] = counter_;
  out[1] = (uint8_t)((linkOk() ? 1 : 0) | (error(0) ? 2 : 0) | (error(1) ? 4 : 0) | (failsafe_ ? 8 : 0));
  for (int g = 0; g < 2; g++) {
    if (!sensorUsable(g, 0)) {
      out[2 + g] = 0xFF;  // bez czujnika położenia (szacunek z czasu nie jest pomiarem)
    } else {
      int v = (int)lroundf(g_[g].pos * 2.f);
      out[2 + g] = (uint8_t)(v < 0 ? 0 : v > 200 ? 200 : v);
    }
  }
}

size_t Gates::statusFrame(uint8_t out[SPREADER_STATUS_FRAME]) const {
  out[0] = 0x80;
  out[1] = 0x81;
  out[2] = SOURCE_MACHINE;
  out[3] = PGN_SPREADER_STATUS;
  out[4] = SPREADER_STATUS_LEN;
  statusData(out + 5);
  uint32_t sum = 0;
  for (size_t i = 2; i < SPREADER_STATUS_FRAME - 1; i++) sum += out[i];
  out[SPREADER_STATUS_FRAME - 1] = (uint8_t)sum;
  return SPREADER_STATUS_FRAME;
}

}  // namespace ss
