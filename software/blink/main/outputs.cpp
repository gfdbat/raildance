#include "outputs.h"
#include <cmath>
#include "config.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "esp_system.h"
#include "soc/gpio_sig_map.h"
#include "state.h"

static const char* TAG = "io";

static float lightLevel = 0;      // 当前占空比 0..1（已含伽马）
static uint32_t lastStep = 0;
static uint8_t ledPattern = 0;

static void outputPin(gpio_num_t pin) {
    gpio_config_t io{};
    io.pin_bit_mask = 1ULL << pin;
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    gpio_set_level(pin, 0);
}

constexpr ledc_channel_t IND_CHANNEL = LEDC_CHANNEL_1;

// 亮：把 PWM 信号接到该脚；灭：断开 PWM，脚固定输出低电平
static void indicatorPin(gpio_num_t pin, bool on) {
    if (!on) gpio_set_level(pin, 0);
    esp_rom_gpio_connect_out_signal(pin, on ? LEDC_LS_SIG_OUT0_IDX + IND_CHANNEL : SIG_GPIO_OUT_IDX, false, false);
}

void outputsBegin() {
    // 照明 PWM：LEDC 定时器 0 / 通道 0
    ledc_timer_config_t t{};
    t.speed_mode = LEDC_LOW_SPEED_MODE;
    t.duty_resolution = LEDC_TIMER_10_BIT;
    t.timer_num = LEDC_TIMER_0;
    t.freq_hz = LIGHT_PWM_FREQ;
    t.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&t));

    ledc_channel_config_t c{};
    c.gpio_num = PIN_LIGHT_EN;
    c.speed_mode = LEDC_LOW_SPEED_MODE;
    c.channel = LEDC_CHANNEL_0;
    c.timer_sel = LEDC_TIMER_0;
    c.duty = 0;
    ESP_ERROR_CHECK(ledc_channel_config(&c));

    // 指示灯 PWM：定时器 1 / 通道 1。6 个灯脚共用这一路（C3 只有 6 个通道，不够每脚一路），
    // 哪个灯该亮就把信号接到哪个脚。配置时必须给一个脚，下面马上断开；此时占空比为 0，不会闪。
    t.timer_num = LEDC_TIMER_1;
    t.duty_resolution = LEDC_TIMER_14_BIT;
    ESP_ERROR_CHECK(ledc_timer_config(&t));
    c.timer_sel = LEDC_TIMER_1;
    c.gpio_num = IND_PINS[0].red;
    c.channel = IND_CHANNEL;
    ESP_ERROR_CHECK(ledc_channel_config(&c));
    for (const auto& p : IND_PINS) {
        for (gpio_num_t pin : {p.red, p.green}) {
            outputPin(pin);
            indicatorPin(pin, false);
        }
    }
    outputPin(PIN_BOARD_LED);
    gpio_set_level(PIN_BOARD_LED, 1);   // 低电平亮 → 先灭

    gpio_config_t btn{};
    btn.pin_bit_mask = 1ULL << PIN_BOOT_BTN;
    btn.mode = GPIO_MODE_INPUT;
    btn.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&btn);
}

void boardLedPattern(uint8_t p) { ledPattern = p; }

static void writeIndicator(int i, bool red, bool green) {
    // 红绿共用阴极电阻，绝不能同时点亮：先关再开
    static uint8_t shown[IND_COUNT] = {};   // 0 灭，1 红，2 绿
    uint8_t want = red ? 1 : green ? 2 : 0;
    if (want == shown[i]) return;
    shown[i] = want;
    if (want != 1) indicatorPin(IND_PINS[i].red, false);
    if (want != 2) indicatorPin(IND_PINS[i].green, false);
    if (want == 1) indicatorPin(IND_PINS[i].red, true);
    if (want == 2) indicatorPin(IND_PINS[i].green, true);
}

void outputsLoop() {
    uint32_t now = millis();

    // 照明：约 0.8 秒从全灭渐变到全亮；人眼感知按 2.2 次方伽马
    if (now - lastStep >= 10) {
        lastStep = now;
        float target = (g.lightOn && g.brightness) ? powf(g.brightness / 100.0f, 2.2f) : 0.0f;
        const float step = 0.0125f;
        if (fabsf(target - lightLevel) <= step) lightLevel = target;
        else lightLevel += target > lightLevel ? step : -step;
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (uint32_t)(lightLevel * LIGHT_PWM_MAX + 0.5f));
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    }

    // 指示灯亮度（同样按 2.2 次方伽马）
    static int indShown = -1;
    if (indShown != g.indBrightness) {
        indShown = g.indBrightness;
        uint32_t duty = (uint32_t)(powf(indShown / 100.0f, 2.2f) * IND_MAX_DUTY * IND_PWM_MAX + 0.5f);
        ledc_set_duty(LEDC_LOW_SPEED_MODE, IND_CHANNEL, duty ? duty : 1);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, IND_CHANNEL);
    }

    // 指示灯：绿灯亮满 GREEN_MS 自动变回红灯
    static uint32_t greenSince[IND_COUNT] = {};
    static bool wasGreen[IND_COUNT] = {};
    for (int i = 0; i < IND_COUNT; i++) {
        bool green = g.ind[i] == IndMode::Green;
        if (green && !wasGreen[i]) greenSince[i] = now;
        if (green && wasGreen[i] && now - greenSince[i] >= GREEN_MS) {
            g.ind[i] = IndMode::Red;
            green = false;
        }
        wasGreen[i] = green;
        writeIndicator(i, g.ind[i] == IndMode::Red, green);
    }

    bool on = ledPattern == 1 || (ledPattern == 2 && (now / 1000) % 2 == 0);
    gpio_set_level(PIN_BOARD_LED, on ? 0 : 1);
}

void buttonLoop() {
    static bool last = true;
    static uint32_t downAt = 0;
    static bool longDone = false;
    bool up = gpio_get_level(PIN_BOOT_BTN);
    uint32_t now = millis();
    if (!up && last) {
        downAt = now;
        longDone = false;
    }
    if (!up && !longDone && now - downAt > 5000) {
        longDone = true;
        ESP_LOGW(TAG, "长按 BOOT：清除 Wi-Fi，重启");
        g.staSsid.clear();
        g.staPass.clear();
        stateSaveNow();
        esp_restart();
    }
    if (up && !last && !longDone && now - downAt > 30 && now - downAt < 1000) {
        g.lightOn = !g.lightOn;
        stateMarkDirty();
        ESP_LOGI(TAG, "BOOT 短按：照明 %s", g.lightOn ? "开" : "关");
    }
    last = up;
}
