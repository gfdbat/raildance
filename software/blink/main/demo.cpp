#include "demo.h"
#include <string>
#include "config.h"
#include "displays.h"
#include "state.h"
#include "wallclock.h"

// 示例车次（虚构，可随意改）。ind：用哪个发车指示灯（0=DS1，1=DS2，2=DS3）
struct DemoTrain {
    const char* no;     // 一个字母（G D C S Z T K L Y，可省略）+ 1–4 位数字
    const char* dest;   // 3 个字以内不滚动
    const char* dep;    // 还没校时的时候显示这个时间；校时后按实际发车时刻显示
    int ind;
};

// 屏 0 = 一站台屏（DS1）：下行，往南，单数车次
static const DemoTrain TRAINS_P1[] = {
    {"K101", "广州", "08:12", 0},
    {"T203", "汉口", "10:25", 0},
    {"Z305", "郑州", "13:40", 0},
};
// 屏 1 = 二/三站台屏（1 = DS2 二站台，东侧；2 = DS3 三站台，西侧）：上行，往北，双数车次
static const DemoTrain TRAINS_P2[] = {
    {"K108", "北京西", "16:39", 2},
    {"Z202", "石家庄", "09:06", 1},
    {"T404", "保定", "11:33", 2},
    {"K606", "北京西", "14:18", 1},
};

constexpr uint32_t T_WAIT = 30000;   // 有车：显示车次，红灯
constexpr uint32_t T_IDLE = 10000;   // 车走了：待机画面，红灯
// 发车：画面不变，绿灯亮 GREEN_MS（config.h）

enum Phase : uint8_t { Waiting, Depart, Idle, PHASE_COUNT };

struct Platform {
    int screen;
    const DemoTrain* trains;
    int count;
    int train;
    Phase phase;
    uint32_t phaseStart;
};

static Platform plats[2] = {
    {0, TRAINS_P1, sizeof(TRAINS_P1) / sizeof(TRAINS_P1[0]), 0, Idle, 0},
    {1, TRAINS_P2, sizeof(TRAINS_P2) / sizeof(TRAINS_P2[0]), 0, Idle, 0},
};

static bool running = false;
static OledText savedText[OLED_COUNT];
static IndMode savedInd[IND_COUNT];

static uint32_t phaseLen(Phase p) { return p == Waiting ? T_WAIT : p == Depart ? GREEN_MS : T_IDLE; }

static void enter(Platform& p, Phase ph) {
    p.phase = ph;
    p.phaseStart = millis();
    const DemoTrain& t = p.trains[p.train];
    OledText& o = g.oled[p.screen];
    switch (ph) {
        case Waiting: {
            std::string dep = wallclockHm(T_WAIT / 1000);
            o = {t.no, dep.empty() ? t.dep : dep, t.dest, t.ind != 1};   // DS2 二站台在东侧，其余在西侧
            break;
        }
        case Depart:
            g.ind[t.ind] = IndMode::Green;
            return;   // 画面不变
        default:
            o = {};
            g.ind[t.ind] = IndMode::Red;
            p.train = (p.train + 1) % p.count;
            break;
    }
    displaysChanged();
}

void demoStart() {
    if (running) return;
    running = true;
    for (int i = 0; i < OLED_COUNT; i++) savedText[i] = g.oled[i];
    for (int i = 0; i < IND_COUNT; i++) {
        savedInd[i] = g.ind[i] == IndMode::Off ? IndMode::Off : IndMode::Red;
        g.ind[i] = IndMode::Red;
    }
    enter(plats[0], Waiting);
    enter(plats[1], Idle);                       // 二站台错开半个周期
    plats[1].phaseStart = millis() - T_IDLE / 2;
}

void demoStop() {
    if (!running) return;
    running = false;
    for (int i = 0; i < OLED_COUNT; i++) g.oled[i] = savedText[i];
    for (int i = 0; i < IND_COUNT; i++) g.ind[i] = savedInd[i];
    displaysChanged();
}

void demoLoop() {
    if (!g.demo) {
        demoStop();
        return;
    }
    demoStart();
    uint32_t now = millis();
    for (auto& p : plats) {
        if (now - p.phaseStart >= phaseLen(p.phase)) enter(p, (Phase)((p.phase + 1) % PHASE_COUNT));
    }
}
