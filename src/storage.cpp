#include "storage.h"
#include <SPI.h>
#include <SD.h>
#include <esp_system.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

static SemaphoreHandle_t batchLock;
static RTC_DATA_ATTR char current[48];
static RTC_DATA_ATTR unsigned nextNumber = 256;

bool initStorage() {
    SPI.begin(7, 8, 9, 21);
    if (!SD.begin(21, SPI, 20000000, "/sd", 12, false)) return false;
    batchLock = xSemaphoreCreateMutex();
    struct stat st;
    // A card may have been swapped while asleep. Never reuse an occupied filename.
    if (nextNumber < 256) {
        char name[64];
        snprintf(name, sizeof(name), "%s/P%03u.JPG", current, nextNumber);
        if (stat(current, &st) != 0 || !S_ISDIR(st.st_mode) || stat(name, &st) == 0)
            nextNumber = 256;
    }
    return batchLock && (mkdir(queueRoot, 0777) == 0 ||
        (errno == EEXIST && stat(queueRoot, &st) == 0 && S_ISDIR(st.st_mode)));
}

static bool allocateBatch() {
    for (unsigned i = 0; i < 10; ++i) {
        char path[sizeof(current)];
        snprintf(path, sizeof(path), "%s/B%08lx%08lx", queueRoot,
                 (unsigned long)esp_random(), (unsigned long)esp_random());
        if (mkdir(path, 0777) == 0) {
            strcpy(current, path);
            nextNumber = 0;
            return true;
        }
        if (errno != EEXIST) break;
    }
    return false;
}

bool savePhoto(const uint8_t *bytes, size_t length) {
    xSemaphoreTake(batchLock, portMAX_DELAY);
    bool ready = nextNumber < 256 || allocateBatch();
    char base[64];
    if (ready) snprintf(base, sizeof(base), "%s/P%03u", current, nextNumber++);
    xSemaphoreGive(batchLock);
    if (!ready) return false;

    String partial = String(base) + ".TMP";
    String finalName = String(base) + ".JPG";
    struct stat existing;
    if (stat(finalName.c_str(), &existing) == 0 || errno != ENOENT) return false;
    int fd = open(partial.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0666);
    if (fd < 0) return false;
    size_t pos = 0;
    while (pos < length) {
        ssize_t n = write(fd, bytes + pos, length - pos);
        if (n <= 0) break;
        pos += n;
    }
    bool ok = pos == length && fsync(fd) == 0;
    if (close(fd) != 0) ok = false;
    // Verify the closed file before making it visible to the uploader.
    if (ok) {
        FILE *check = fopen(partial.c_str(), "rb");
        uint8_t block[1024];
        size_t offset = 0;
        while (check && offset < length) {
            size_t n = fread(block, 1, sizeof(block), check);
            if (!n || n > length - offset || memcmp(bytes + offset, block, n)) break;
            offset += n;
        }
        ok = check && offset == length && fgetc(check) == EOF && !ferror(check);
        if (check) fclose(check);
    }
    if (ok && rename(partial.c_str(), finalName.c_str()) == 0) return true;
    unlink(partial.c_str());
    return false;
}

void removeEmptyBatch(const char *path) {
    xSemaphoreTake(batchLock, portMAX_DELAY);
    if (strcmp(current, path) != 0) rmdir(path);
    xSemaphoreGive(batchLock);
}
