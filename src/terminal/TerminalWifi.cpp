#include "TerminalWifi.h"

#ifdef TERMINAL_DISPLAY_MODE

#include <WiFi.h>

#include "Logging.h"
#include "WifiCredentialStore.h"

namespace term {

bool connectSavedWifi(uint32_t timeoutMs, IPAddress& outIp) {
  if (!WIFI_STORE.loadFromFile()) {
    LOG_ERR("TERM", "No saved WiFi credential file");
    return false;
  }

  const WifiCredential* selected = nullptr;
  const std::string& lastSsid = WIFI_STORE.getLastConnectedSsid();
  if (!lastSsid.empty()) {
    selected = WIFI_STORE.findCredential(lastSsid);
  }
  if (selected == nullptr) {
    const auto& credentials = WIFI_STORE.getCredentials();
    if (!credentials.empty()) {
      selected = &credentials.front();
    }
  }
  if (selected == nullptr || selected->ssid.empty()) {
    LOG_ERR("TERM", "No saved WiFi credentials");
    return false;
  }

  LOG_INF("TERM", "Connecting WiFi SSID: %s", selected->ssid.c_str());
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);
  delay(100);

  String mac = WiFi.macAddress();
  mac.replace(":", "");
  String hostname = "X4-Terminal-" + mac;
  WiFi.setHostname(hostname.c_str());

  if (selected->password.empty()) {
    WiFi.begin(selected->ssid.c_str());
  } else {
    WiFi.begin(selected->ssid.c_str(), selected->password.c_str());
  }

  const uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    if (WiFi.status() == WL_CONNECTED) {
      outIp = WiFi.localIP();
      WIFI_STORE.setLastConnectedSsid(selected->ssid);
      LOG_INF("TERM", "WiFi connected: %s", outIp.toString().c_str());
      return true;
    }
    delay(50);
  }

  LOG_ERR("TERM", "WiFi connect timed out");
  return false;
}

}  // namespace term

#endif  // TERMINAL_DISPLAY_MODE
