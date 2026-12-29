#pragma once
#include <Arduino.h>
constexpr const char *queueRoot = "/sd/CAPTURE";
bool initStorage();
bool savePhoto(const uint8_t *bytes, size_t length);
void removeEmptyBatch(const char *path);
