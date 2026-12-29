#include "settings.h"
#include <stdio.h>

Settings settings;

void readSettings(bool cameraOnly) {
    FILE *f = fopen("/sd/camera.ini", "r");
    if (!f) return;
    char line[1200];
    while (fgets(line, sizeof(line), f)) {
        if (!strchr(line, '\n') && !feof(f)) {
            int c;
            do { c = fgetc(f); } while (c != EOF && c != '\n');
            continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        char *sep = strchr(line, '=');
        if (!sep || line[0] == '#') continue;
        *sep = 0;
        String key(line);
        key.trim();
        const char *value = sep + 1;
        if (key == "photo_mode") {
            String mode(value);
            mode.trim();
            if (mode == "hd" || mode == "standard") settings.hd = mode == "hd";
        } else if (cameraOnly) continue;
        else if (key == "interval_seconds") {
            char *end;
            long seconds = strtol(value, &end, 10);
            if (*end == 0 && seconds >= 1 && seconds <= 86400) settings.interval = seconds;
        } else if (key == "wifi_ssid") settings.ssid = value;
        else if (key == "wifi_password") settings.password = value;
        else if (key == "upload_url") settings.url = value;
        else if (key == "bearer_token") settings.token = value;
    }
    fclose(f);
}
