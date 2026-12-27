#include "displays.h"
#include <cstring>
#include "config.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "standby_font.h"
#include "state.h"
#include "u8g2.h"
#include "wallclock.h"

// 屏：NE049XJ-W-C08-03（SSD1315 COG，64×32，显存第 32–95 列，I²C 地址 0x3C）
// 8 针 FPC 没有 VBAT / 飞电容脚，内部电荷泵不能用：VCC（第 8 脚）由供电板 LM317L 外供 7.2 V。
// U8g2 的 ssd1306_i2c_64x32_1f 序列默认开电荷泵（0x8D 0x14），初始化后按规格书 4.4.1
//「VCC Supplied Externally」覆盖：0x8D 0x10（关电荷泵）、0xD9 0x1F（预充电）、0xDB 0x40（VCOMH）。
// 两块屏地址相同：每块屏一个 u8g2 实例，SCL 共用、SDA 各自一根，用软件 I²C。
// 一块屏通信时另一块的 SDA 保持高电平，看不到起始信号，不会误响应。

// ---------------- U8g2 ⇄ ESP-IDF 引脚/延时适配 ----------------
// 引脚用开漏输出：写 1 = 释放（由 4.7k 上拉拉高），写 0 = 拉低，符合 I²C 电气规范。
static uint8_t gpioAndDelay(u8x8_t* u8x8, uint8_t msg, uint8_t arg, void*) {
    switch (msg) {
        case U8X8_MSG_GPIO_AND_DELAY_INIT:
            for (uint8_t idx : {U8X8_PIN_I2C_CLOCK, U8X8_PIN_I2C_DATA}) {
                gpio_num_t pin = (gpio_num_t)u8x8->pins[idx];
                gpio_config_t io{};
                io.pin_bit_mask = 1ULL << pin;
                io.mode = GPIO_MODE_INPUT_OUTPUT_OD;
                io.pull_up_en = GPIO_PULLUP_ENABLE;   // 内部弱上拉（~45k），外部 4.7k 漏焊时也能慢速工作
                gpio_config(&io);
                gpio_set_level(pin, 1);
            }
            break;
        case U8X8_MSG_DELAY_MILLI:
            vTaskDelay(pdMS_TO_TICKS(arg) ? pdMS_TO_TICKS(arg) : 1);
            break;
        case U8X8_MSG_DELAY_10MICRO:
            esp_rom_delay_us(10 * arg);
            break;
        case U8X8_MSG_DELAY_100NANO:
            esp_rom_delay_us(1);
            break;
        case U8X8_MSG_DELAY_I2C:      // arg = 1（100kHz）或 4（400kHz）
            // 半周期 2 µs（约 200 kHz）：线束较长、SDA 只有 4.7k 上拉，给上升沿留余量
            esp_rom_delay_us(arg <= 2 ? 5 : 2);
            break;
        case U8X8_MSG_GPIO_I2C_CLOCK:
            gpio_set_level((gpio_num_t)u8x8->pins[U8X8_PIN_I2C_CLOCK], arg);
            break;
        case U8X8_MSG_GPIO_I2C_DATA:
            gpio_set_level((gpio_num_t)u8x8->pins[U8X8_PIN_I2C_DATA], arg);
            break;
        default:
            u8x8_SetGPIOResult(u8x8, 1);
            break;
    }
    return 1;
}

// ---------------- 文字显示 ----------------
constexpr int W = 64;
constexpr int DEST_X = 28;               // 第二行「开往」之后终点站的起点
constexpr int DEST_W = W - DEST_X;       // 正好 3 个汉字，更长就在这个窗口里滚动
constexpr int GAP = 16;                  // 滚动时首尾间隔（像素）
constexpr uint32_t SCROLL_MS = 45;       // 每移动 1 像素的间隔
constexpr uint32_t SCROLL_PAUSE_MS = 1500;

struct LineState {
    int width = 0;
    int offset = 0;
};

static u8g2_t screens[OLED_COUNT];
static bool ready[OLED_COUNT];          // 已应答并完成初始化
static uint32_t lastProbe = 0;
constexpr uint32_t PROBE_MS = 2000;     // 未就绪的屏每 2 s 重测一次（例如先插 USB、后接 12 V）
static LineState destLine[OLED_COUNT];
static bool needRedraw = true;
static bool contrastChanged = true;
static uint32_t lastScroll = 0;
static uint32_t pauseUntil = 0;

void displaysChanged() {
    needRedraw = true;
    contrastChanged = true;
    for (auto& l : destLine) l.offset = 0;
    pauseUntil = millis() + SCROLL_PAUSE_MS;
}

// ---------------- 开机自检：逐块屏检查 I²C 总线电平和 0x3C 应答 ----------------
OledCheck oledCheck[OLED_COUNT];

static void odPin(gpio_num_t pin) {
    gpio_config_t io{};
    io.pin_bit_mask = 1ULL << pin;
    io.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    io.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&io);
    gpio_set_level(pin, 1);
}

static OledCheck probe(gpio_num_t scl, gpio_num_t sda) {
    OledCheck r;
    odPin(scl);
    odPin(sda);
    esp_rom_delay_us(50);
    r.sclHigh = gpio_get_level(scl);
    r.sdaHigh = gpio_get_level(sda);
    if (!r.sclHigh || !r.sdaHigh) return r;       // 总线被拉低：短路或接错，不再往下测
    auto half = [] { esp_rom_delay_us(10); };
    gpio_set_level(sda, 0); half(); gpio_set_level(scl, 0); half();   // 起始信号
    uint8_t b = 0x78;                              // 0x3C 写地址
    for (int i = 0; i < 8; i++, b <<= 1) {
        gpio_set_level(sda, (b & 0x80) ? 1 : 0); half();
        gpio_set_level(scl, 1); half();
        gpio_set_level(scl, 0); half();
    }
    gpio_set_level(sda, 1); half();                // 释放 SDA，第 9 个时钟读应答
    gpio_set_level(scl, 1); half();
    r.ack = gpio_get_level(sda) == 0;
    gpio_set_level(scl, 0); half();
    gpio_set_level(sda, 0); half(); gpio_set_level(scl, 1); half(); gpio_set_level(sda, 1);   // 停止信号
    return r;
}

static void selfTest() {
    static const char* TAG = "oled";
    for (int i = 0; i < OLED_COUNT; i++) {
        oledCheck[i] = probe(PIN_SCL, OLED_SDA[i]);
        const OledCheck& r = oledCheck[i];
        if (!r.sclHigh) ESP_LOGE(TAG, "%s：SCL(GPIO%d) 被拉低——SCL 对地短路或接错", OLED_NAMES[i], PIN_SCL);
        else if (!r.sdaHigh) ESP_LOGE(TAG, "%s：SDA(GPIO%d) 被拉低——SDA 对地短路或接错", OLED_NAMES[i], OLED_SDA[i]);
        else if (!r.ack) ESP_LOGE(TAG, "%s：地址 0x3C 无应答——检查屏的 VDD/GND、SCL/SDA 是否接对（排线 1–8 脚是否反了）、焊点", OLED_NAMES[i]);
        else ESP_LOGI(TAG, "%s：0x3C 应答正常", OLED_NAMES[i]);
    }
}

// 规格书上电顺序：VDD → 关显示 → 初始化 → 清屏 → VCC 稳定后延时 100 ms → 开显示。
// VDD（3.3 V）与 VCC（7.2 V）都由供电板随 12 V 一起上电，ESP32 启动到这里已过数百毫秒。
static void initScreen(int i) {
    u8g2_t* s = &screens[i];
    u8g2_InitDisplay(s);                          // 含 0xAE 关显示
    u8g2_SendF(s, "ca", 0x8D, 0x10);              // 关内部电荷泵，VCC 外供
    u8g2_SendF(s, "ca", 0xD9, 0x1F);              // 预充电周期（外供 VCC 推荐值）
    u8g2_SendF(s, "ca", 0xDB, 0x40);              // VCOMH 取消选择电平
    u8g2_ClearDisplay(s);                         // 清显存
    vTaskDelay(pdMS_TO_TICKS(100));
    u8g2_SetPowerSave(s, 0);                      // 0xAF 开显示
    u8g2_SetContrast(s, g.oledContrast);
    ready[i] = true;
    ESP_LOGI("oled", "%s：初始化完成（外供 VCC）", OLED_NAMES[i]);
}

void displaysBegin() {
    selfTest();
    for (int i = 0; i < OLED_COUNT; i++) {
        u8g2_t* s = &screens[i];
        u8g2_Setup_ssd1306_i2c_64x32_1f_f(s, OLED_FLIP[i] ? U8G2_R2 : U8G2_R0, u8x8_byte_sw_i2c, gpioAndDelay);
        u8x8_SetPin(u8g2_GetU8x8(s), U8X8_PIN_I2C_CLOCK, PIN_SCL);
        u8x8_SetPin(u8g2_GetU8x8(s), U8X8_PIN_I2C_DATA, OLED_SDA[i]);
        u8x8_SetPin(u8g2_GetU8x8(s), U8X8_PIN_RESET, U8X8_PIN_NONE);   // RES 用屏端 RC 复位
        u8g2_SetFont(s, u8g2_font_wqy12_t_gb2312);   // 12 像素中文点阵（GB2312），每行约 5 个汉字
        u8g2_SetFontPosBaseline(s);
        if (oledCheck[i].ack) initScreen(i);         // 屏没电（只插 USB）时不初始化，等它出现
    }
    lastProbe = millis();
    displaysChanged();
}

// 未就绪的屏定期重测；应答了就初始化（屏在 ESP32 之后上电的情况）
static void reprobe(uint32_t now) {
    if (now - lastProbe < PROBE_MS) return;
    lastProbe = now;
    for (int i = 0; i < OLED_COUNT; i++) {
        if (ready[i]) continue;
        oledCheck[i] = probe(PIN_SCL, OLED_SDA[i]);
        if (oledCheck[i].ack) {
            initScreen(i);
            needRedraw = true;
        }
    }
}

// ---------------- 待机画面：欢迎语 + 日期时间，两行都正好放得下，不滚动 ----------------
// 汉字仿黑体、数字仿宋体，点阵在 standby_font.h。
static int drawBitmap(u8g2_t* s, const char* const* rows, int h, int x, int y) {
    int w = strlen(rows[0]);
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++)
            if (rows[r][c] == '#') u8g2_DrawPixel(s, x + c, y + r);
    return w + 1;   // 含 1 像素字距
}

static int drawTimeChar(u8g2_t* s, char c, int x, int y) {
    if (c >= '0' && c <= '9') return drawBitmap(s, SONG_DIGIT[c - '0'], SONG_H, x, y);
    if (c == '-') {
        u8g2_DrawHLine(s, x, y + 4, 3);
        return 4;
    }
    if (c == ':') {
        u8g2_DrawPixel(s, x, y + 3);
        u8g2_DrawPixel(s, x, y + 7);
        return 2;
    }
    return 3;   // 空格
}

static std::string standbyTime;   // 当前显示的时间；空 = 还没校时

static void renderStandby(u8g2_t* s) {
    int hx = 0;
    for (const auto& glyph : HEI_GLYPH) hx += drawBitmap(s, glyph, HEI_H, hx, 4);

    const std::string t = standbyTime.empty() ? "---------- --:--" : standbyTime;
    int x = 1;   // 总宽 61 像素
    for (char c : t) x += drawTimeChar(s, c, x, 19);
}

// ---------------- 车次画面：「← K108 16:39开」/「开往 北京西」 ----------------
constexpr int LINE1_Y = 4;            // 窄字体顶边
constexpr int LINE1_BASE = 13;        // 汉字基线
constexpr int LINE2_BASE = 29;

static const char* const* narrowGlyph(char c) {
    if (c >= '0' && c <= '9') return NARROW_DIGIT[c - '0'];
    for (const auto& l : NARROW_LETTER)
        if (l.c == c) return l.rows;
    return nullptr;
}

static void renderTrain(u8g2_t* s, const OledText& o, LineState& ls) {
    // 第一行：箭头靠左，时间和「开」靠右，车次居中在两者之间
    drawBitmap(s, o.west ? ARROW_LEFT : ARROW_RIGHT, ARROW_H, 0, LINE1_Y + 2);
    int noW = -1;
    for (char c : o.no)
        if (auto* g9 = narrowGlyph(c)) noW += strlen(g9[0]) + 1;
    bool small = o.no.size() > 4;     // 5 位车次：时间换更窄的数字
    int dw = small ? 4 : 5;
    int x = W - 11 - (dw * 4 + 2);
    int noX = 6 + (x - 7 - noW) / 2;   // 略靠左，和时间拉开
    for (char c : o.no)
        if (auto* g9 = narrowGlyph(c)) noX += drawBitmap(s, g9, NARROW_H, noX, LINE1_Y);
    for (char c : o.dep) {
        if (c == ':') {
            u8g2_DrawPixel(s, x, LINE1_Y + 3);
            u8g2_DrawPixel(s, x, LINE1_Y + 7);
            x += 2;
        } else {
            x += drawBitmap(s, small ? SONG_DIGIT[c - '0'] : NARROW_DIGIT[c - '0'], NARROW_H, x, LINE1_Y);
        }
    }
    u8g2_DrawUTF8(s, x, LINE1_BASE, "开");

    // 第二行
    u8g2_DrawUTF8(s, 0, LINE2_BASE, "开往");
    ls.width = u8g2_GetUTF8Width(s, o.dest.c_str());
    if (ls.width <= DEST_W) {
        u8g2_DrawUTF8(s, DEST_X, LINE2_BASE, o.dest.c_str());
        return;
    }
    u8g2_SetClipWindow(s, DEST_X, 0, W, 32);
    u8g2_DrawUTF8(s, DEST_X - ls.offset, LINE2_BASE, o.dest.c_str());
    u8g2_DrawUTF8(s, DEST_X - ls.offset + ls.width + GAP, LINE2_BASE, o.dest.c_str());   // 首尾相接循环滚动
    u8g2_SetMaxClipWindow(s);
}

static void render(int i) {
    u8g2_t* s = &screens[i];
    u8g2_ClearBuffer(s);
    if (g.oled[i].standby()) {
        destLine[i].width = 0;   // 不参与滚动
        renderStandby(s);
    } else {
        renderTrain(s, g.oled[i], destLine[i]);
    }
    u8g2_SendBuffer(s);
}

void displaysLoop() {
    uint32_t now = millis();
    reprobe(now);
    if (contrastChanged) {
        contrastChanged = false;
        for (int i = 0; i < OLED_COUNT; i++)
            if (ready[i]) u8g2_SetContrast(&screens[i], g.oledContrast);
    }

    static uint32_t lastClock = 0;
    if (now - lastClock >= 200) {   // 分钟变了才重画
        lastClock = now;
        std::string t = wallclockText();
        if (t != standbyTime) {
            standbyTime = t;
            for (const auto& o : g.oled)
                if (o.standby()) needRedraw = true;
        }
    }

    bool scrolled = false;
    if ((int32_t)(now - pauseUntil) >= 0 && now - lastScroll >= SCROLL_MS) {
        lastScroll = now;
        for (auto& l : destLine)
            if (l.width > DEST_W) {
                l.offset = (l.offset + 1) % (l.width + GAP);
                scrolled = true;
            }
    }

    if (needRedraw || scrolled) {
        needRedraw = false;
        for (int i = 0; i < OLED_COUNT; i++)
            if (ready[i]) render(i);
    }
}
