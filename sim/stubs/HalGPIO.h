#pragma once

#include <Arduino.h>

class HalGPIO {
 public:
  enum class DeviceType : uint8_t { X4, X3 };
  enum class WakeupReason { PowerButton, AfterFlash, AfterUSBPower, Other };

  bool deviceIsX3() const { return false; }
  bool deviceIsX4() const { return true; }
  void begin() {}
  void update() {}
  bool isPressed(uint8_t buttonIndex) const { return false; }
  bool wasPressed(uint8_t buttonIndex) const { return false; }
  bool wasAnyPressed() const { return false; }
  bool wasReleased(uint8_t buttonIndex) const { return false; }
  bool wasAnyReleased() const { return false; }
  unsigned long getHeldTime() const { return 0; }
  unsigned long getPowerButtonHeldTime() const { return 0; }
  void startDeepSleep() {}
  void verifyPowerButtonWakeup(uint16_t requiredDurationMs, bool shortPressAllowed) {}
  bool isUsbConnected() const { return false; }
  bool wasUsbStateChanged() const { return false; }
  WakeupReason getWakeupReason() const { return WakeupReason::Other; }

  static constexpr uint8_t BTN_BACK = 0;
  static constexpr uint8_t BTN_CONFIRM = 1;
  static constexpr uint8_t BTN_LEFT = 2;
  static constexpr uint8_t BTN_RIGHT = 3;
  static constexpr uint8_t BTN_UP = 4;
  static constexpr uint8_t BTN_DOWN = 5;
  static constexpr uint8_t BTN_POWER = 6;
};

extern HalGPIO gpio;
