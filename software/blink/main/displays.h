// 两块 0.49" 64×32 OLED：待机画面或车次画面
#pragma once
#include "config.h"

// 开机自检结果（下标同 OLED_NAMES）
struct OledCheck {
    bool sclHigh = false;   // 空闲时 SCL 为高（上拉正常、没短路）
    bool sdaHigh = false;   // 空闲时 SDA 为高
    bool ack = false;       // 屏对地址 0x3C 有应答
};
extern OledCheck oledCheck[OLED_COUNT];

void displaysBegin();
void displaysLoop();       // 需已持有 g_lock
void displaysChanged();    // 文字或对比度改了之后调用
