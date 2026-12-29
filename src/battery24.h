#pragma once
#include <unistd.h>
#include <cstring>
struct BatteryRun {
    uint64_t start, bytes;
    uint32_t timer, ext, rejected, mounts, attempts, saved, errors, busyMs;
    bool running;
};
static RTC_DATA_ATTR BatteryRun run;
static constexpr char logPath[] = "/sd/TEST24.CSV";
static constexpr char header[] =
"event,elapsed_ms,timer,ext1,rejected,mount_fail,attempts,saved,total_bytes,last_bytes,capture_ms,log_errors,usb,reset\n";

static void countEvent(const char *kind, uint32_t value) {
    if (!run.running) return;
    if (!strcmp(kind,"timer")) ++run.timer;
    if (!strcmp(kind,"ext1")) ++run.ext;
    if (!strcmp(kind,"rejected")) ++run.rejected;
    if (!strcmp(kind,"mount-failed")) ++run.mounts;
    if (!strcmp(kind,"capture")) ++run.attempts;
    if (!strcmp(kind,"verified")) { ++run.saved; run.bytes += value; }
}

static bool writeRow(const char *event, uint32_t size=0) {
    FILE *f=fopen(logPath,"a");
    if (!f) { ++run.errors; return false; }
    bool ok = fseek(f,0,SEEK_END)==0;
    if (ok && ftell(f)==0) ok=fputs(header,f)>=0;
    const uint64_t ms = run.running ? (esp_rtc_get_time_us()-run.start)/1000 : 0;
    ok = ok && fprintf(f,"%s,%llu,%u,%u,%u,%u,%u,%u,%llu,%u,%u,%u,%d,%d\n",
        event,ms,run.timer,run.ext,run.rejected,run.mounts,run.attempts,run.saved,
        run.bytes,size,run.busyMs,run.errors,usbPowered(),esp_reset_reason())>0 &&
        fflush(f)==0 && fsync(fileno(f))==0;
    if (fclose(f)!=0) ok=false;
    if (!ok) ++run.errors;
    return ok;
}

static void printRun(bool full) {
    Serial.printf("BATTERY24 running=%d usb=%d errors=%u\n",run.running,usbPowered(),run.errors);
    FILE *f=fopen(logPath,"r");
    if (!f) { Serial.println("NO LOG"); return; }
    if (!full && fseek(f,0,SEEK_END)==0 && ftell(f)>420) {
        fseek(f,-420,SEEK_END);
        while (true) { int c=fgetc(f); if (c==EOF || c=='\n') break; }
    } else rewind(f);
    char line[200];
    while (fgets(line,sizeof(line),f)) Serial.print(line);
    fclose(f);
}
