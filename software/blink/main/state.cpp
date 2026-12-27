#include "state.h"
#include <cstdio>
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char* TAG = "state";

AppState g;
std::mutex g_lock;

static bool dirty = false;
static uint32_t dirtyAt = 0;

constexpr uint8_t SETTINGS_VER = 3;   // 3：屏幕改存车次，指示灯平时为红灯

uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000); }

static std::string getStr(nvs_handle_t h, const char* key, const char* def) {
    size_t len = 0;
    if (nvs_get_str(h, key, nullptr, &len) != ESP_OK || len == 0) return def;
    std::string s(len, '\0');
    if (nvs_get_str(h, key, s.data(), &len) != ESP_OK) return def;
    s.resize(len - 1);   // 去掉结尾 '\0'
    return s;
}

static uint8_t getU8(nvs_handle_t h, const char* key, uint8_t def) {
    uint8_t v;
    return nvs_get_u8(h, key, &v) == ESP_OK ? v : def;
}

void stateLoad() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    nvs_handle_t h;
    if (nvs_open("xingtai", NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "首次启动，使用默认设置");
        return;
    }
    uint8_t ver = getU8(h, "ver", 1);
    g.lightOn = getU8(h, "lightOn", 1);
    g.brightness = getU8(h, "bright", 60);
    g.oledContrast = getU8(h, "contrast", 128);
    g.demo = getU8(h, "demo", 0);
    g.indBrightness = getU8(h, "indBright", 50);
    char k[8];
    for (int i = 0; i < IND_COUNT; i++) {
        snprintf(k, sizeof k, "ind%d", i);
        uint8_t v = getU8(h, k, 0);
        // 平时都是红灯；只有手动关掉的才保持灭
        g.ind[i] = ver >= SETTINGS_VER && v == (uint8_t)IndMode::Off ? IndMode::Off : IndMode::Red;
    }
    for (int i = 0; i < OLED_COUNT; i++) {
        OledText& o = g.oled[i];
        snprintf(k, sizeof k, "o%dno", i);
        o.no = getStr(h, k, "");
        snprintf(k, sizeof k, "o%ddep", i);
        o.dep = getStr(h, k, "");
        snprintf(k, sizeof k, "o%dto", i);
        o.dest = getStr(h, k, "");
        snprintf(k, sizeof k, "o%dw", i);
        o.west = getU8(h, k, i == 0);   // 一站台只有西侧有车
    }
    g.staSsid = getStr(h, "ssid", "");
    g.staPass = getStr(h, "pass", "");
    nvs_close(h);
}

void stateSaveNow() {
    dirty = false;
    nvs_handle_t h;
    if (nvs_open("xingtai", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "lightOn", g.lightOn);
    nvs_set_u8(h, "bright", g.brightness);
    nvs_set_u8(h, "contrast", g.oledContrast);
    nvs_set_u8(h, "demo", g.demo);
    nvs_set_u8(h, "indBright", g.indBrightness);
    // 演示期间屏幕文字和指示灯由演示程序接管，不保存（闪存里保留演示前的手动设置）
    if (!g.demo) {
        char k[8];
        for (int i = 0; i < IND_COUNT; i++) {
            snprintf(k, sizeof k, "ind%d", i);
            nvs_set_u8(h, k, (uint8_t)g.ind[i]);
        }
        for (int i = 0; i < OLED_COUNT; i++) {
            const OledText& o = g.oled[i];
            snprintf(k, sizeof k, "o%dno", i);
            nvs_set_str(h, k, o.no.c_str());
            snprintf(k, sizeof k, "o%ddep", i);
            nvs_set_str(h, k, o.dep.c_str());
            snprintf(k, sizeof k, "o%dto", i);
            nvs_set_str(h, k, o.dest.c_str());
            snprintf(k, sizeof k, "o%dw", i);
            nvs_set_u8(h, k, o.west);
        }
        nvs_set_u8(h, "ver", SETTINGS_VER);   // 和文字一起写，演示期间不更新
    }
    nvs_set_str(h, "ssid", g.staSsid.c_str());
    nvs_set_str(h, "pass", g.staPass.c_str());
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "设置已保存");
}

void stateMarkDirty() {
    dirty = true;
    dirtyAt = millis();
}

void stateLoop() {
    if (dirty && millis() - dirtyAt > 2000) stateSaveNow();
}

const char* indModeName(IndMode m) {
    switch (m) {
        case IndMode::Red: return "red";
        case IndMode::Green: return "green";
        default: return "off";
    }
}

bool indModeParse(const std::string& s, IndMode& out) {
    if (s == "off") out = IndMode::Off;
    else if (s == "red") out = IndMode::Red;
    else if (s == "green") out = IndMode::Green;
    else return false;
    return true;
}
