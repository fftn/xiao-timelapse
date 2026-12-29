#include "settings.h"
#include "storage.h"
#include <esp_camera.h>
#include <esp_rom_crc.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <soc/esp32s3/rtc.h>
#include <soc/rtc_cntl_reg.h>
#include <SD.h>
#include <SPI.h>

static bool startCamera() {
    camera_config_t c{};
    c.pin_pwdn = c.pin_reset = -1;
    c.pin_xclk = 10;
    c.pin_sccb_sda = 40; c.pin_sccb_scl = 39;
    c.pin_d0 = 15; c.pin_d1 = 17; c.pin_d2 = 18; c.pin_d3 = 16;
    c.pin_d4 = 14; c.pin_d5 = 12; c.pin_d6 = 11; c.pin_d7 = 48;
    c.pin_vsync = 38; c.pin_href = 47; c.pin_pclk = 13;
    c.xclk_freq_hz = 20000000;
    c.ledc_timer = LEDC_TIMER_0; c.ledc_channel = LEDC_CHANNEL_0;
    c.pixel_format = PIXFORMAT_JPEG; c.frame_size = settings.hd ? FRAMESIZE_QXGA : FRAMESIZE_UXGA;
    c.jpeg_quality = settings.hd ? 8 : 12; c.fb_count = 1;
    c.fb_location = CAMERA_FB_IN_PSRAM; c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    return esp_camera_init(&c) == ESP_OK;
}

// The RTC counter runs through deep sleep and is independent of NTP adjustments.
static RTC_DATA_ATTR uint64_t nextCaptureUs;
static RTC_DATA_ATTR unsigned lastInterval = 60;
static TaskHandle_t controller;
static bool uploading;
static bool mounted;

#ifdef BATTERY24
#include "battery24.h"
#endif

// RTC memory survives deep sleep. Send '?' over USB to inspect recent cycles.
struct Event {
    uint64_t ms;
    const char *kind;
    uint32_t value;
    bool usb;
};
static RTC_DATA_ATTR Event events[64];
static RTC_DATA_ATTR uint32_t eventCount;
static void recordEvent(const char *kind, uint32_t value = 0) {
#ifdef BATTERY24
    countEvent(kind,value);
#endif
    events[eventCount++ % 64] = {esp_rtc_get_time_us() / 1000, kind, value, usbPowered()};
}
static void reportEvents() {
    Serial.printf("STATUS filter=v1 mounted=%d interval=%u upload=%d now=%llu\n", mounted,
        settings.interval, settings.uploadConfigured(), esp_rtc_get_time_us() / 1000);
    for (uint32_t i = eventCount > 64 ? eventCount - 64 : 0; i < eventCount; ++i) {
        const Event &e = events[i % 64];
        Serial.printf("%u %llu %s %u usb=%d\n", i, e.ms, e.kind, e.value, e.usb);
    }
    Serial.printf("PHOTO_MODE=%s\n", settings.hd ? "hd" : "standard");
    Serial.println("END STATUS");
}

static void captureOnce(bool preview = false) {
    recordEvent("capture");
    if (!startCamera()) {
        recordEvent("camera-failed");
        Serial.println("camera init failed");
        return;
    }
    // Let auto-exposure settle after the sensor reset, then discard the queued frame.
    sensor_t *s = esp_camera_sensor_get();
    if (settings.hd && s && s->id.PID == OV3660_PID) {
        if (s->set_whitebal && s->set_whitebal(s, 1)) Serial.println("AWB unavailable");
        if (!s->set_sharpness || s->set_sharpness(s, 1)) Serial.println("sharpness unavailable");
    }
    delay(settings.hd ? 500 : 300);
    for (int i=0; i < (settings.hd ? 2 : 1); ++i) {
        camera_fb_t *old = esp_camera_fb_get();
        if (old) esp_camera_fb_return(old);
    }
    camera_fb_t *f = esp_camera_fb_get();
    bool valid = f && f->len >= 4 && f->width == (settings.hd ? 2048 : 1600) && f->height == (settings.hd ? 1536 : 1200) &&
        f->buf[0] == 0xff && f->buf[1] == 0xd8 &&
        f->buf[f->len - 2] == 0xff && f->buf[f->len - 1] == 0xd9;
    bool saved = valid && savePhoto(f->buf, f->len);
    recordEvent(saved ? "verified" : "failed", f ? f->len : 0);
    if (preview && saved) {
        Serial.printf("PHOTO %u %08x %04x %u %u %u\n", unsigned(f->len),
            unsigned(esp_rom_crc32_le(0, f->buf, f->len)), s ? s->id.PID : 0,
            s ? s->status.quality : 0, s ? s->status.awb : 0, s ? s->status.sharpness : 0);
        Serial.write(f->buf, f->len);
    }
    if (f) esp_camera_fb_return(f);
    sensor_t *sensor = esp_camera_sensor_get();
    if (sensor && sensor->id.PID == 0x3660 &&
        sensor->set_reg(sensor, 0x3008, 0x40, 0x40) != 0) {
        Serial.println("OV3660 standby command failed");
    }
    esp_camera_deinit();
    Serial.println(saved ? "capture saved" : "capture failed; check camera/card/free space");
}

static void uploadTask(void *) {
    while (usbPowered()) serviceUploads();
    // serviceUploads has closed its files and switched off Wi-Fi before returning.
    xTaskNotifyGive(controller);
    vTaskDelete(nullptr);
}

static void sleepUntil(uint64_t deadline) {
    recordEvent("sleep");
    if (mounted) { SD.end(); SPI.end(); }
    // Keep the TF card deselected and its shared active-low LED off during sleep.
    rtc_gpio_init(GPIO_NUM_21);
    rtc_gpio_set_level(GPIO_NUM_21, 1);
    rtc_gpio_set_direction(GPIO_NUM_21, RTC_GPIO_MODE_OUTPUT_ONLY);
    rtc_gpio_hold_en(GPIO_NUM_21);
    constexpr auto wakePin = static_cast<gpio_num_t>(powerPin);
    rtc_gpio_init(wakePin);
    rtc_gpio_set_direction(wakePin, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_dis(wakePin);
    rtc_gpio_pulldown_dis(wakePin);
    ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup(1ULL << powerPin, ESP_EXT1_WAKEUP_ANY_HIGH));
    REG_SET_BIT(RTC_CNTL_EXT_WAKEUP_CONF_REG, RTC_CNTL_GPIO_WAKEUP_FILTER);
    uint64_t now = esp_rtc_get_time_us();
    ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(deadline > now ? deadline - now : 1000));
    esp_deep_sleep_start();
}

// Require a continuous level. Keep the wait bounded even on noisy inputs.
static bool stablePower(bool expected, unsigned durationMs) {
    const uint32_t start = millis();
    while (usbPowered() == expected) {
        if (millis() - start >= durationMs) return true;
        delay(5);
    }
    return false;
}

static bool wasPowered;
void setup() {
    const auto wake = esp_sleep_get_wakeup_cause();
    const uint32_t mask = wake == ESP_SLEEP_WAKEUP_EXT1 ? esp_sleep_get_ext1_wakeup_status() : 0;
    Serial.begin(115200);
    for (gpio_num_t pin : {static_cast<gpio_num_t>(powerPin), GPIO_NUM_21}) {
        rtc_gpio_hold_dis(pin);
        rtc_gpio_deinit(pin);
    }
    pinMode(powerPin, INPUT);
    if (wake == ESP_SLEEP_WAKEUP_EXT1) {
        recordEvent("ext1", mask);
        if (!stablePower(true, 100) && stablePower(false, 150)) {
            recordEvent("rejected", mask);
            // Preserve the capture schedule even when a pulse overlaps a deadline.
            if (nextCaptureUs > esp_rtc_get_time_us() + 250000)
                sleepUntil(nextCaptureUs);
        }
    }
    else if (wake == ESP_SLEEP_WAKEUP_TIMER) recordEvent("timer");
    else recordEvent("boot", esp_reset_reason());
    wasPowered = usbPowered();
    controller = xTaskGetCurrentTaskHandle();
    mounted = initStorage();
    if (!mounted) {
        recordEvent("mount-failed");
        Serial.println("TF mount failed");
        return;
    }
#ifdef BATTERY24
    readSettings(true);
    if (!run.running && usbPowered()) writeRow("ready");
#else
    readSettings();
#endif
    if (!nextCaptureUs || lastInterval != settings.interval) nextCaptureUs = esp_rtc_get_time_us();
    lastInterval = settings.interval;
}

void loop() {
    if (Serial.available()) {
        int cmd=Serial.read();
#ifdef BATTERY24
        if (cmd=='T' && mounted && !run.running && stablePower(true,100)) captureOnce(true);
        if (mounted && (cmd=='?' || cmd=='L')) printRun(cmd=='L');
#endif
        if (cmd=='?' || cmd=='L') reportEvents();
    }
    if (!mounted) {
        if (!usbPowered()) sleepUntil(esp_rtc_get_time_us() + uint64_t(lastInterval) * 1000000);
        delay(10000);
        ESP.restart();
    }
#ifdef BATTERY24
    // USB is the boundary between runs. No automatic USB photos or uploads in this build.
    if (usbPowered()) {
        if (run.running && stablePower(true,500)) {
            writeRow("usb");
            run.running=false;
        }
        delay(20);
        return;
    }
    if (!run.running) {
        if (!stablePower(false,800)) return;
        run={};
        run.running=true;
        run.start=nextCaptureUs=esp_rtc_get_time_us();
        writeRow("start");
        wasPowered=false;
    }
#endif
    if (uploading && ulTaskNotifyTake(pdTRUE, 0)) uploading = false;
    if (usbPowered()) wasPowered = true;
    if (!uploading && settings.uploadConfigured() && stablePower(true, 100)) {
        uploading = xTaskCreate(uploadTask, "upload", 12288, nullptr, 1, nullptr) == pdPASS;
    }
    if (esp_rtc_get_time_us() >= nextCaptureUs) {
#ifdef BATTERY24
        const uint32_t before=millis();
        const uint64_t bytesBefore=run.bytes;
#endif
        captureOnce();
#ifdef BATTERY24
        run.busyMs+=millis()-before;
        writeRow(run.bytes>bytesBefore ? "ok" : "fail",run.bytes-bytesBefore);
#endif
        uint64_t now = esp_rtc_get_time_us();
        uint64_t period = uint64_t(settings.interval) * 1000000;
        nextCaptureUs += ((now - nextCaptureUs) / period + 1) * period;
    }
    // Only the controller enters sleep, once capture and any upload have closed their files.
    if (!uploading && !usbPowered()) {
        // Allow VBUS to discharge only on unplug, not after each timer wake.
        if (wasPowered && !stablePower(false, 800)) return;
        wasPowered = false;
        if (nextCaptureUs > esp_rtc_get_time_us() + 200000) sleepUntil(nextCaptureUs);
    }
    delay(50);
}
