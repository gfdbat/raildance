// 照明 PWM + 发车指示灯 + 板载灯 + BOOT 键
#pragma once
#include <cstdint>

void outputsBegin();
void outputsLoop();                    // 照明渐变、指示灯绿灯计时（需已持有 g_lock）
void boardLedPattern(uint8_t p);       // 0 灭，1 常亮，2 慢闪（热点模式）
void buttonLoop();                     // 短按开关照明；长按 5 秒清除 Wi-Fi 并重启
