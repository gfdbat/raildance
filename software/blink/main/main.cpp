// 邢台站 N 比例沙盘 —— ESP32-C3 SuperMini 固件（ESP-IDF）
//
// 功能：照明 PWM 调光（Q1）、3 个发车指示灯、2 块 0.49" OLED、自动演示、
//      手机网页控制（家里 Wi-Fi：http://xingtai.local；没有 Wi-Fi 时自建热点「邢台站沙盘」）。
// 硬件：models/wiring/xingtai_schematic.drawio（Rev 2.0）。引脚见 config.h。

#include "demo.h"
#include "displays.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net.h"
#include "outputs.h"
#include "state.h"
#include "wallclock.h"

static const char* TAG = "main";

extern "C" void app_main() {
    ESP_LOGI(TAG, "邢台站沙盘 启动");
    {
        std::lock_guard<std::mutex> lk(g_lock);
        wallclockBegin();
        stateLoad();
        outputsBegin();      // 先把所有输出置为确定状态
        displaysBegin();
    }
    netBegin();              // 连 Wi-Fi 期间照明渐亮、屏幕正常显示

    for (;;) {
        {
            std::lock_guard<std::mutex> lk(g_lock);
            demoLoop();
            outputsLoop();
            displaysLoop();
            buttonLoop();
            stateLoop();
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
