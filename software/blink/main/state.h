// 全局状态 + 掉电保存（NVS）
#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include "config.h"

enum class IndMode : uint8_t { Off, Red, Green };   // Green 亮 GREEN_MS 后自动变 Red

// 屏上的车次。有车时只有一种画面：「← K108 16:39开」/「开往 北京西」
struct OledText {
    std::string no;     // 车次，如 K108；空 = 没有车，显示待机画面
    std::string dep;    // 开车时间 hh:mm
    std::string dest;   // 终点站
    bool west = true;   // 车停在站台西侧（一站台、三站台）。按实物安装方向：西侧 ←，东侧（二站台）→
    bool standby() const { return no.empty(); }
};

struct AppState {
    bool lightOn = true;
    uint8_t brightness = 60;          // 0..100（%）
    IndMode ind[IND_COUNT] = {IndMode::Red, IndMode::Red, IndMode::Red};
    uint8_t indBrightness = 50;       // 指示灯亮度 5..100（%）
    OledText oled[OLED_COUNT];
    uint8_t oledContrast = 128;       // 0..255
    bool demo = false;                // 自动演示
    std::string staSsid;              // 家里 Wi-Fi
    std::string staPass;
};

extern AppState g;
// 网页服务器在自己的任务里运行：读写 g 之前都要先锁住
extern std::mutex g_lock;

void stateLoad();
void stateMarkDirty();       // 改动后调用：2 秒内无新改动才写入闪存
void stateLoop();            // 主循环里调用（需已持有 g_lock）
void stateSaveNow();         // 立即保存（需已持有 g_lock）

uint32_t millis();
const char* indModeName(IndMode m);
bool indModeParse(const std::string& s, IndMode& out);
