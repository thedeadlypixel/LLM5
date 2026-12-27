// LLM5 - clock helpers
#include "clock.h"

#include <esp_sntp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

namespace llm5 {

namespace {
bool g_sntpStarted = false;
volatile bool g_timeSynced = false;

void onTimeSync(struct timeval* tv) {
    (void)tv;
    g_timeSynced = true;
}

// Days since 1970-01-01 (Howard Hinnant's civil calendar algorithm).
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

uint32_t buildEpoch() {
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char mon[5] = {0};
    int day = 1, year = 2026, hh = 0, mm = 0, ss = 0;
    sscanf(__DATE__, "%4s %d %d", mon, &day, &year);
    sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
    int month = 1;
    for (int i = 0; i < 12; ++i) {
        if (strcmp(mon, months[i]) == 0) {
            month = i + 1;
            break;
        }
    }
    int64_t days = daysFromCivil(year, (unsigned)month, (unsigned)day);
    int64_t secs = days * 86400LL + hh * 3600LL + mm * 60LL + ss;
    // __DATE__/__TIME__ are local Istanbul time (UTC+3) at build time.
    secs -= 3 * 3600;
    return (uint32_t)secs;
}

}  // namespace

void clockInit() {
    setenv("TZ", "<+03>-3", 1);
    tzset();
    struct timeval tv;
    tv.tv_sec = (time_t)buildEpoch();
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
}

void clockStartSntp() {
    if (g_sntpStarted) return;
    g_sntpStarted = true;
    g_timeSynced = false;
    sntp_set_time_sync_notification_cb(onTimeSync);
    configTzTime("<+03>-3", "pool.ntp.org", "time.cloudflare.com");
}

bool clockSynced() {
    if (g_timeSynced) return true;
    return sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
}

uint32_t nowEpoch() {
    time_t t = time(nullptr);
    if (t < 0) return 0;
    return (uint32_t)t;
}

String fmtHm(uint32_t epoch) {
    if (epoch == 0) return String("--:--");
    time_t t = (time_t)epoch;
    struct tm tm;
    localtime_r(&t, &tm);
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
    return String(buf);
}

String fmtChatTime(uint32_t epoch, uint32_t now) {
    if (epoch == 0) return String("--:--");
    time_t t = (time_t)epoch;
    time_t n = (time_t)now;
    struct tm tm, tn;
    localtime_r(&t, &tm);
    localtime_r(&n, &tn);
    if (tm.tm_year == tn.tm_year && tm.tm_yday == tn.tm_yday) return fmtHm(epoch);
    int dayDiff = tn.tm_yday - tm.tm_yday;
    if (dayDiff == 1 && tm.tm_year == tn.tm_year) return String("yesterday");
    char buf[16];
    if (tm.tm_year == tn.tm_year) {
        snprintf(buf, sizeof(buf), "%02d.%02d", tm.tm_mday, tm.tm_mon + 1);
    } else {
        snprintf(buf, sizeof(buf), "%02d.%02d.%02d", tm.tm_mday, tm.tm_mon + 1,
                 (tm.tm_year + 1900) % 100);
    }
    return String(buf);
}

}  // namespace llm5
