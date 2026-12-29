#include "receipt.h"
#include "settings.h"
#include "storage.h"
#include <WiFi.h>
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <esp_http_client.h>
// Arduino ships another header of the same name for caller-supplied bundles.
// Link the ESP-IDF implementation backed by its compiled-in public root store.
extern "C" esp_err_t esp_crt_bundle_attach(void *conf);
#include <mbedtls/sha256.h>
#include <algorithm>

static esp_err_t onHeader(esp_http_client_event_t *event) {
    if (event->event_id == HTTP_EVENT_ON_HEADER) {
        auto *receipt = static_cast<Receipt *>(event->user_data);
        receipt->header(event->header_key, event->header_value);
    }
    return ESP_OK;
}

static bool online() { return usbPowered() && WiFi.status() == WL_CONNECTED; }

static bool hashFile(FILE *f, char hex[65], int &size) {
    uint8_t buffer[2048], digest[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok = mbedtls_sha256_starts_ret(&ctx, 0) == 0;
    size = 0;
    while (ok && online()) {
        size_t n = fread(buffer, 1, sizeof(buffer), f);
        if (!n) break;
        if (n > size_t(INT_MAX - size)) { ok = false; break; }
        size += n;
        ok = mbedtls_sha256_update_ret(&ctx, buffer, n) == 0;
    }
    ok = ok && feof(f) && !ferror(f) && size > 0 &&
         mbedtls_sha256_finish_ret(&ctx, digest) == 0 && fseek(f, 0, SEEK_SET) == 0;
    mbedtls_sha256_free(&ctx);
    if (ok) for (unsigned i = 0; i < sizeof(digest); ++i) snprintf(hex + 2*i, 3, "%02x", digest[i]);
    return ok;
}

static bool post(FILE *f, const String &id, const char *digest, int size) {
    Receipt receipt(id.c_str(), digest);
    esp_http_client_config_t cfg{};
    cfg.url = settings.url.c_str();
    cfg.method = HTTP_METHOD_POST;
    cfg.transport_type = HTTP_TRANSPORT_OVER_SSL;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = 5000;
    cfg.disable_auto_redirect = true;
    cfg.event_handler = onHeader;
    cfg.user_data = &receipt;
    esp_http_client_handle_t h = esp_http_client_init(&cfg);
    if (!h) return false;
    bool ok = esp_http_client_set_header(h, "Content-Type", "image/jpeg") == ESP_OK &&
              esp_http_client_set_header(h, "X-Photo-Id", id.c_str()) == ESP_OK &&
              esp_http_client_set_header(h, "X-Photo-SHA256", digest) == ESP_OK;
    if (settings.token.length()) {
        String auth = "Bearer " + settings.token;
        ok = ok && esp_http_client_set_header(h, "Authorization", auth.c_str()) == ESP_OK;
    }
    ok = ok && online() && esp_http_client_open(h, size) == ESP_OK;
    char buffer[2048];
    int sent = 0;
    while (ok && sent < size && online()) {
        int n = fread(buffer, 1, sizeof(buffer), f);
        if (n <= 0 || esp_http_client_write(h, buffer, n) != n) { ok = false; break; }
        sent += n;
    }
    ok = ok && sent == size && online() && esp_http_client_fetch_headers(h) >= 0 &&
         receipt.confirmed(esp_http_client_get_status_code(h));
    esp_http_client_cleanup(h);
    return ok;
}

static bool uploadOne(const String &path, const String &id) {
    FILE *file = fopen(path.c_str(), "rb");
    if (!file) return false;
    char digest[65];
    int size;
    bool confirmed = hashFile(file, digest, size) && post(file, id, digest, size);
    fclose(file);
    return confirmed && online() && unlink(path.c_str()) == 0;
}

static bool batchName(const char *s) {
    return strlen(s) == 17 && s[0] == 'B' && strspn(s + 1, "0123456789abcdefABCDEF") == 16;
}
static bool photoName(const char *s) {
    return strlen(s) == 8 && s[0] == 'P' && strspn(s + 1, "0123456789") == 3 && strcmp(s + 4, ".JPG") == 0;
}

static void poweredWait(unsigned milliseconds) {
    uint32_t start = millis();
    while (usbPowered() && millis() - start < milliseconds) delay(50);
}

static void scanQueue() {
    DIR *root = opendir(queueRoot);
    if (!root) { poweredWait(2000); return; }
    char device[16];
    snprintf(device, sizeof(device), "%012llx", (unsigned long long)ESP.getEfuseMac());
    struct dirent *entry;
    unsigned retryMs = 1000;
    while (online() && (entry = readdir(root))) {
        if (!batchName(entry->d_name)) continue;
        String batch(entry->d_name);
        String path = String(queueRoot) + "/" + batch;
        DIR *dir = opendir(path.c_str());
        if (!dir) continue;
        while (online() && (entry = readdir(dir))) {
            if (!photoName(entry->d_name)) continue;
            String name(entry->d_name);
            String id = String(device) + "-" + batch + "-" + name;
            if (uploadOne(path + "/" + name, id)) {
                retryMs = 1000;
                Serial.println("server receipt verified; local JPEG removed");
            } else {
                Serial.println("upload or receipt incomplete; JPEG retained for retry");
                poweredWait(retryMs);
                retryMs = std::min(retryMs * 2, 60000u);
            }
        }
        closedir(dir);
        removeEmptyBatch(path.c_str());
    }
    closedir(root);
}

void serviceUploads() {
    if (!settings.uploadConfigured() || !usbPowered()) { delay(100); return; }
    poweredWait(250);
    if (!usbPowered()) return;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.begin(settings.ssid.c_str(), settings.password.c_str());
    uint32_t start = millis();
    while (usbPowered() && WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(100);
    if (online()) {
        configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
        start = millis();
        while (online() && time(nullptr) < 1704067200 && millis() - start < 15000) delay(100);
        while (online() && time(nullptr) >= 1704067200) {
            scanQueue();
            poweredWait(3000);
        }
    }
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
    poweredWait(5000);
}
