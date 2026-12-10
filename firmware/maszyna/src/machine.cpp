#include "machine.h"

namespace ss {

int bridgeOfSection(int sectionIndex) {
  for (int b = 0; b < 13; b++)
    if (BRIDGE_SECTION[b] == sectionIndex + 1) return b;
  return -1;
}

void Machine::command(const Command& c, uint32_t nowMs) {
  cmd_ = c;
  have_ = true;
  lastCmdMs_ = nowMs;
  failsafe_ = false;
}

void Machine::regPulse(uint8_t counter, int16_t ms, uint32_t nowMs) {
  (void)nowMs;
  if (counter == lastPulseCounter_) return;
  lastPulseCounter_ = counter;
  if (failsafe_) return;
  int32_t p = regPending_ + ms;
  if (p > REG_MAX_PENDING_MS) p = REG_MAX_PENDING_MS;
  if (p < -REG_MAX_PENDING_MS) p = -REG_MAX_PENDING_MS;
  regPending_ = p;
}

void Machine::startBrake(uint32_t nowMs, uint32_t ms) {
  regDir_ = 0;
  braking_ = true;
  regBrakeUntil_ = nowMs + ms;
}

void Machine::bridge(uint64_t& bits, int b, bool ina, bool inb, bool en) const {
  if (ina) bits |= 1ull << (3 * b);
  if (inb) bits |= 1ull << (3 * b + 1);
  if (en) bits |= 1ull << (3 * b + 2);
}

int liteOutputOfBridge(int b) {
  if (b >= 0 && b < 13) return BRIDGE_SECTION[b] - 1;
  if (b == BRIDGE_MAIN || b == BRIDGE_REG) return b;
  return -1;
}

int bridgeOfLiteOutput(int k) {
  if (k >= 0 && k < 13) return bridgeOfSection(k);
  if (k == BRIDGE_MAIN || k == BRIDGE_REG) return k;
  return -1;
}

uint32_t liteBits(const Drive* drives) {
  uint32_t bits = 0;
  for (int b = 0; b < BRIDGES; b++) {
    int k = liteOutputOfBridge(b);
    if (k < 0) continue;
    bool in1 = drives[b] == Drive::A_HIGH || drives[b] == Drive::BRAKE;
    bool in2 = drives[b] == Drive::B_HIGH || drives[b] == Drive::SIG_LOW || drives[b] == Drive::BRAKE;
    if (in1) bits |= 1u << (2 * k);
    if (in2) bits |= 1u << (2 * k + 1);
  }
  return bits;
}

void Machine::current(int b, uint16_t mA, uint32_t nowMs) {
  if (b < 0 || b >= 14) return;
  fb_[b] = true;
  mA_[b] = mA;
  if (mA >= I_MOVE_MA) seen_[b] = true;
  if (mA < I_LOW_MA) {
    if (!low_[b]) lowSince_[b] = nowMs;
    low_[b] = true;
  } else {
    low_[b] = false;
  }
  if (mA >= I_LIMIT_MA) {
    if (!limit_[b]) limitSince_[b] = nowMs;
    limit_[b] = true;
  } else {
    limit_[b] = false;
  }
}

// Koniec ruchu po prądzie: krańcówka rozłączyła (był prąd, teraz brak) albo silniczek zablokowany na końcu.
bool Machine::currentEnd(int b, uint32_t nowMs, bool motor, bool& brake) {
  brake = false;
  if (!fb_[b]) return false;
  if (seen_[b] && low_[b] && nowMs - lowSince_[b] >= LOW_END_MS) return true;
  if (motor && limit_[b] && nowMs - limitSince_[b] >= STALL_END_MS) {
    brake = true;
    return true;
  }
  return false;
}

void Machine::step(uint32_t nowMs) {
  uint32_t dt = ticked_ ? nowMs - lastTickMs_ : 0;
  ticked_ = true;
  lastTickMs_ = nowMs;

  if (!have_ || nowMs - lastCmdMs_ > FAILSAFE_MS) {
    failsafe_ = true;
    regPending_ = 0;  // zawór regulacyjny zostaje w miejscu
  }
  bool active = have_ && !failsafe_;
  bool motor = cmd_.motor;
  bool threePin = cmd_.threePin && !motor;
  uint32_t driveMs = cmd_.twoPinDriveMs;

  // Zadany stan zaworów: zabezpieczenie / brak poleceń = wszystko zamknięte.
  int8_t want[14];
  for (int b = 0; b < 13; b++) {
    int s = BRIDGE_SECTION[b] - 1;
    want[b] = (active && cmd_.mainOpen && s < cmd_.sectionCount && (cmd_.sections & (1u << s))) ? 1 : 0;
  }
  want[BRIDGE_MAIN] = (active && cmd_.mainOpen) ? 1 : 0;

  // Kolejno, co SWITCH_GAP_MS: najpierw zawór główny, potem sekcje.
  if ((int32_t)(nowMs - nextSwitchMs_) >= 0) {
    for (int i = 0; i < 14; i++) {
      int b = i == 0 ? BRIDGE_MAIN : bridgeOfSection(i - 1);  // najpierw główny, potem sekcje 1–13
      if (applied_[b] != want[b]) {
        knownBefore_[b] = applied_[b] >= 0;
        applied_[b] = want[b];
        driving_[b] = true;
        driveUntil_[b] = nowMs + driveMs;
        driveStart_[b] = nowMs;
        seen_[b] = low_[b] = limit_[b] = false;
        motorBraking_[b] = false;
        nextSwitchMs_ = nowMs + SWITCH_GAP_MS;
        break;
      }
    }
  }

  for (int b = 0; b < 14; b++) {
    drives_[b] = Drive::OFF;
    if (applied_[b] < 0) continue;  // jeszcze nie przestawiony po starcie — wyłączony
    bool open = applied_[b] == 1;
    if (threePin) {
      // 3‑pin: sygnał na stałe; na ograniczeniu prądu długo = zwarcie (DRV8870 sam się chroni)
      drives_[b] = open ? Drive::A_HIGH : Drive::SIG_LOW;
      fault_[b] = fb_[b] && limit_[b] && nowMs - limitSince_[b] >= SHORT_MS;
      continue;
    }
    if (driving_[b]) {
      bool brake = false;
      bool timeUp = (int32_t)(nowMs - driveUntil_[b]) >= 0;
      if (currentEnd(b, nowMs, motor, brake)) {
        driving_[b] = false;
        fault_[b] = false;  // ruch zakończony prawidłowo
      } else if (!motor && fb_[b] && limit_[b] && nowMs - limitSince_[b] >= SHORT_MS) {
        driving_[b] = false;  // 2‑pin z krańcówkami nie stoi na ograniczeniu — zwarcie
        fault_[b] = true;
      } else if (timeUp) {
        driving_[b] = false;
        brake = motor;
      }
      // ruch bez prądu (a położenie było znane) = przerwa w obwodzie
      if (fb_[b] && !seen_[b] && knownBefore_[b] && nowMs - driveStart_[b] >= OPEN_MS) fault_[b] = true;
      if (!driving_[b] && brake) {
        motorBraking_[b] = true;
        brakeUntil_[b] = nowMs + MOTOR_BRAKE_MS;
      }
    }
    if (motorBraking_[b] && (int32_t)(nowMs - brakeUntil_[b]) >= 0) motorBraking_[b] = false;
    // 2‑pin / silniczek: biegunowość do końca ruchu, potem wyłączone (silniczek: chwila hamowania)
    if (driving_[b]) drives_[b] = open ? Drive::A_HIGH : Drive::B_HIGH;
    else if (motorBraking_[b]) drives_[b] = Drive::BRAKE;
  }

  // Zawór regulacyjny: zaległy impuls, potem krótkie hamowanie i wyłączenie.
  if (braking_ && (int32_t)(nowMs - regBrakeUntil_) >= 0) braking_ = false;
  if (regPending_ != 0) {
    int8_t dir = regPending_ > 0 ? 1 : -1;
    if (regDir_ != 0 && dir != regDir_) {
      startBrake(nowMs, 10);  // zmiana kierunku: chwila hamowania
    } else if (!braking_) {
      if (regDir_ == dir) {   // czas od poprzedniego taktu = czas pracy silnika
        int32_t run = (int32_t)dt;
        if (dir > 0) regPending_ = regPending_ > run ? regPending_ - run : 0;
        else regPending_ = -regPending_ > run ? regPending_ + run : 0;
      }
      regDir_ = dir;
      if (regPending_ == 0) startBrake(nowMs, REG_BRAKE_MS);
    }
  } else if (regDir_ != 0) {
    startBrake(nowMs, REG_BRAKE_MS);
  }
  if (regDir_ > 0) drives_[BRIDGE_REG] = Drive::A_HIGH;
  else if (regDir_ < 0) drives_[BRIDGE_REG] = Drive::B_HIGH;
  else if (braking_) drives_[BRIDGE_REG] = Drive::BRAKE;
  else drives_[BRIDGE_REG] = Drive::OFF;
  drives_[15] = Drive::OFF;
}

uint64_t fullBits(const Drive* drives) {
  uint64_t bits = 0;
  auto set = [&](int b, bool ina, bool inb, bool en) {
    if (ina) bits |= 1ull << (3 * b);
    if (inb) bits |= 1ull << (3 * b + 1);
    if (en) bits |= 1ull << (3 * b + 2);
  };
  for (int b = 0; b < BRIDGES; b++) {
    switch (drives[b]) {
      case Drive::A_HIGH: set(b, true, false, true); break;
      case Drive::B_HIGH: set(b, false, true, true); break;
      case Drive::SIG_LOW:  // A do masy
      case Drive::BRAKE: set(b, false, false, true); break;
      case Drive::OFF: break;
    }
  }
  return bits;
}

uint64_t Machine::tick(uint32_t nowMs) {
  step(nowMs);
  return fullBits(drives_);
}

uint32_t Machine::tickLite(uint32_t nowMs) {
  step(nowMs);
  return liteBits(drives_);
}

void Machine::currentFaults(uint16_t& sectionFaults, uint8_t& machineFaults) const {
  sectionFaults = 0;
  machineFaults = 0;
  for (int b = 0; b < 13; b++) {
    int s = BRIDGE_SECTION[b] - 1;
    if (fault_[b] && s < cmd_.sectionCount) sectionFaults |= 1u << s;
  }
  if (fault_[BRIDGE_MAIN]) machineFaults |= FAULT_MAIN;
}

void Machine::faults(uint8_t nFault, uint16_t& sectionFaults, uint8_t& machineFaults) const {
  sectionFaults = 0;
  machineFaults = 0;
  for (int k = 0; k < 8; k++) {
    if (nFault & (1u << k)) continue;  // 1 = w porządku
    for (int b = 2 * k; b <= 2 * k + 1; b++) {
      if (b < 13) {
        int s = BRIDGE_SECTION[b] - 1;
        if (s < cmd_.sectionCount) sectionFaults |= 1u << s;
      } else if (b == BRIDGE_MAIN) {
        machineFaults |= FAULT_MAIN;
      } else if (b == BRIDGE_REG) {
        machineFaults |= FAULT_REG;
      }
    }
  }
}

}  // namespace ss
