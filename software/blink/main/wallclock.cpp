#include "wallclock.h"
#include <atomic>
#include <cstdlib>
#include <ctime>
#include <sys/time.h>
#include "config.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"

static const char* TAG = "clock";
constexpr int64_t EPOCH_MIN = 1767225600;   // 2026-01-01，早于它视为没校过时
constexpr int64_t EPOCH_MAX = 4102444800;   // 2100-01-01
static std::atomic<bool> ntpSynced{false};

void wallclockBegin() {
    setenv("TZ", TIMEZONE, 1);
    tzset();
}

void wallclockStartNtp() {
    esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(NTP_SERVER);
    cfg.sync_cb = [](struct timeval*) {
        ntpSynced = true;
        ESP_LOGI(TAG, "NTP 校时完成");
    };
    esp_err_t e = esp_netif_sntp_init(&cfg);
    if (e != ESP_OK) ESP_LOGW(TAG, "NTP 启动失败：%s", esp_err_to_name(e));
}

void wallclockSetFromPhone(int64_t epoch) {
    if (ntpSynced || epoch < EPOCH_MIN || epoch > EPOCH_MAX) return;
    struct timeval tv{};
    tv.tv_sec = (time_t)epoch;
    settimeofday(&tv, nullptr);
    ESP_LOGI(TAG, "手机校时：%s", wallclockText().c_str());
}

static std::string format(const char* fmt, int addSecs) {
    time_t t = time(nullptr);
    if ((int64_t)t < EPOCH_MIN) return "";
    t += addSecs;
    struct tm tm{};
    localtime_r(&t, &tm);
    char b[24];
    strftime(b, sizeof b, fmt, &tm);
    return b;
}

std::string wallclockText() { return format("%Y-%m-%d %H:%M", 0); }
std::string wallclockHm(int addSecs) { return format("%H:%M", addSecs); }
