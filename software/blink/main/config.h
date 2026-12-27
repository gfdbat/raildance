// 邢台站 N 比例沙盘 —— 硬件配置
// 引脚与 models/wiring/xingtai_schematic_v2.drawio（Rev 3.1）第 1 页系统框图一致。
// 供电：12 V → 供电板 PB（5 V 给核心板；3.3 V 给屏和灯组；7.2 V 给屏 VCC），核心板 3V3 脚不外接。
#pragma once
#include <cstdint>
#include "driver/gpio.h"

// ---------------- 照明（供电板 Q1 AO3400A 低边开关，PWM 调光） ----------------
// 不用 GPIO21：它是 UART0 TX，上电时 ROM 打印日志会让照明闪一下
constexpr gpio_num_t PIN_LIGHT_EN = GPIO_NUM_10;   // GPIO10 → PB 焊盘 U1-EN → R3 100Ω → Q1 栅极（R4 100k 下拉）
constexpr uint32_t LIGHT_PWM_FREQ = 2000;          // Hz
constexpr uint32_t LIGHT_PWM_MAX = 1023;           // 10 位分辨率

// ---------------- 发车指示灯（共阴极红绿，公共阴极串 100Ω） ----------------
// 红、绿共用一个阴极电阻：程序保证同一时刻只亮一种颜色。
struct IndicatorPins {
    gpio_num_t red, green;
};
constexpr int IND_COUNT = 3;
constexpr uint32_t GREEN_MS = 8000;               // 发车时绿灯亮多久，之后自动变回红灯
constexpr uint32_t IND_PWM_MAX = 16383;            // 14 位分辨率，低亮度也能细调
constexpr float IND_MAX_DUTY = 0.22f;              // 网页滑块 100% 对应的占空比；嫌亮就调小
constexpr IndicatorPins IND_PINS[IND_COUNT] = {
    {GPIO_NUM_0, GPIO_NUM_1},    // DS1 一站台 X335 西（LB）
    {GPIO_NUM_3, GPIO_NUM_4},    // DS2 二站台（LC，按实物：东侧）
    {GPIO_NUM_21, GPIO_NUM_20},  // DS3 三站台（LC，按实物：西侧）；GPIO21 = U0TXD，开机时红灯会闪一下
};
constexpr const char* IND_NAMES[IND_COUNT] = {"一站台", "二站台", "三站台"};   // 岛式站台：东侧 = 二站台，西侧 = 三站台

// ---------------- OLED ×2（NE049XJ-W-C08-03，SSD1315，64×32，地址固定 0x3C） ----------------
// 两块屏地址相同：SCL 共用，SDA 分开，软件 I²C 分别驱动。
constexpr gpio_num_t PIN_SCL = GPIO_NUM_6;     // SCL（共用）
constexpr gpio_num_t PIN_SDA_A = GPIO_NUM_5;   // SDA_A → SB2 二站台屏
constexpr gpio_num_t PIN_SDA_B = GPIO_NUM_7;   // SDA_B → SB1 一站台屏
constexpr int OLED_COUNT = 2;
// 下标 0 = 一站台屏，1 = 二站台屏
constexpr gpio_num_t OLED_SDA[OLED_COUNT] = {PIN_SDA_B, PIN_SDA_A};
constexpr const char* OLED_NAMES[OLED_COUNT] = {"一站台屏", "二/三站台屏"};
constexpr bool OLED_FLIP[OLED_COUNT] = {true, true};   // true = 画面旋转 180°（两块屏都是倒着装的）

// ---------------- 板载 ----------------
constexpr gpio_num_t PIN_BOARD_LED = GPIO_NUM_8;   // 板载蓝灯，低电平亮
constexpr gpio_num_t PIN_BOOT_BTN = GPIO_NUM_9;    // BOOT 键，按下为低

// ---------------- 网络 ----------------
constexpr const char* HOSTNAME = "xingtai";        // http://xingtai.local
constexpr const char* AP_SSID = "邢台站沙盘";        // 连不上家里 Wi-Fi 时自建的热点
constexpr const char* AP_PASS = "12345678";        // 至少 8 位
// 发射功率上限，单位 0.25 dBm：34 = 8.5 dBm。
// 实测这块 SuperMini 在灯脚输出时，满功率（80 = 20 dBm）的热点搜不到，8.5 dBm 正常。
constexpr int8_t WIFI_TX_POWER = 34;
constexpr uint32_t STA_TIMEOUT_MS = 15000;

// ---------------- 待机画面 ----------------
constexpr const char* STANDBY_TEXT = "邢台站欢迎您";   // 网页预览用；屏上的字是 standby_font.h 里的点阵
constexpr const char* NTP_SERVER = "ntp.aliyun.com";   // 连家里 Wi-Fi 时自动校时
constexpr const char* TIMEZONE = "CST-8";              // 北京时间
