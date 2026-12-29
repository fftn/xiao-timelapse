#pragma once
#include <Arduino.h>

struct Settings {
    bool hd = true;
    unsigned interval = 60;
    String ssid, password, url, token;
    bool uploadConfigured() const {
        return ssid.length() && url.startsWith("https://") && url.length() > 8;
    }
};
extern Settings settings;
constexpr int powerPin = 2;
inline bool usbPowered() { return digitalRead(powerPin) == HIGH; }
void readSettings(bool cameraOnly = false);
void serviceUploads();
