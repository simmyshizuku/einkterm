#pragma once

#include <Arduino.h>
#include <IPAddress.h>

namespace term {

bool connectSavedWifi(uint32_t timeoutMs, IPAddress& outIp);

}  // namespace term
