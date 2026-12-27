#include "net.h"
#include <cstdio>
#include <cstring>
#include <string>
#include "config.h"
#include "demo.h"
#include "displays.h"
#include "dns_server.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "mdns.h"
#include "outputs.h"
#include "state.h"
#include "wallclock.h"

static const char* TAG = "net";

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

static esp_netif_t* staNetif = nullptr;
static esp_netif_t* apNetif = nullptr;
static EventGroupHandle_t wifiEvents;
constexpr EventBits_t BIT_CONNECTED = BIT0;
static bool apMode = false;

// ======================= 工具 =======================
static std::string urlDecode(const char* s) {
    std::string o;
    for (; *s; s++) {
        if (*s == '+') o += ' ';
        else if (*s == '%' && s[1] && s[2]) {
            char hex[3] = {s[1], s[2], 0};
            o += (char)strtol(hex, nullptr, 16);
            s += 2;
        } else o += *s;
    }
    return o;
}

struct Query {
    std::string q;
    explicit Query(httpd_req_t* req) {
        size_t len = httpd_req_get_url_query_len(req);
        if (len) {
            q.resize(len + 1);
            if (httpd_req_get_url_query_str(req, q.data(), len + 1) != ESP_OK) q.clear();
        }
    }
    bool get(const char* key, std::string& out) const {
        if (q.empty()) return false;
        char val[700];
        if (httpd_query_key_value(q.c_str(), key, val, sizeof val) != ESP_OK) return false;
        out = urlDecode(val);
        return true;
    }
    bool has(const char* key) const {
        std::string tmp;
        return get(key, tmp);
    }
};

static int clampInt(const std::string& s, int lo, int hi) {
    int v = atoi(s.c_str());
    return v < lo ? lo : v > hi ? hi : v;
}

// 截到最多 n 个字符（按 UTF-8 计，不切断汉字）
static std::string utf8Truncate(const std::string& s, size_t n) {
    size_t i = 0, chars = 0;
    while (i < s.size() && chars < n) {
        unsigned char c = s[i];
        i += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        chars++;
    }
    return s.substr(0, i);
}

static std::string jsonStr(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((unsigned char)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += c;
    }
    return o + "\"";
}

static std::string ipString(esp_netif_t* netif) {
    esp_netif_ip_info_t ip{};
    esp_netif_get_ip_info(netif, &ip);
    char b[16];
    snprintf(b, sizeof b, IPSTR, IP2STR(&ip.ip));
    return b;
}

// 需已持有 g_lock
static std::string stateJson() {
    std::string j = "{\"light\":{\"on\":";
    j += g.lightOn ? "true" : "false";
    j += ",\"brightness\":" + std::to_string(g.brightness) + "},\"ind\":[";
    for (int i = 0; i < IND_COUNT; i++) {
        if (i) j += ",";
        j += "{\"name\":" + jsonStr(IND_NAMES[i]) + ",\"mode\":\"" + indModeName(g.ind[i]) + "\"}";
    }
    j += "],\"indBrightness\":" + std::to_string(g.indBrightness) + ",\"oled\":[";
    for (int i = 0; i < OLED_COUNT; i++) {
        if (i) j += ",";
        const OledCheck& c = oledCheck[i];
        const char* chk = !c.sclHigh ? "scl_low" : !c.sdaHigh ? "sda_low" : !c.ack ? "no_ack" : "ok";
        j += "{\"name\":" + jsonStr(OLED_NAMES[i]) + ",\"no\":" + jsonStr(g.oled[i].no) +
             ",\"dep\":" + jsonStr(g.oled[i].dep) + ",\"to\":" + jsonStr(g.oled[i].dest) +
             ",\"west\":" + (g.oled[i].west ? "true" : "false") + ",\"chk\":\"" + chk + "\",\"standby\":" +
             (g.oled[i].standby() ? "true" : "false") + "}";
    }
    j += "],\"contrast\":" + std::to_string(g.oledContrast);
    j += ",\"standbyText\":" + jsonStr(STANDBY_TEXT) + ",\"time\":\"" + wallclockText() + "\"";
    j += ",\"demo\":";
    j += g.demo ? "true" : "false";
    int rssi = 0;
    if (!apMode) {
        wifi_ap_record_t ap{};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) rssi = ap.rssi;
    }
    j += ",\"wifi\":{\"mode\":\"" + std::string(apMode ? "ap" : "sta") + "\",\"ssid\":" +
         jsonStr(apMode ? AP_SSID : g.staSsid) + ",\"ip\":\"" + ipString(apMode ? apNetif : staNetif) +
         "\",\"rssi\":" + std::to_string(rssi) + "}}";
    return j;
}

static esp_err_t sendState(httpd_req_t* req) {
    std::string j = stateJson();
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, j.data(), j.size());
}

static esp_err_t sendErr(httpd_req_t* req, const char* msg) {
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, msg);
}

// 手动改屏幕 / 指示灯时退出演示（先恢复演示前的设置，再应用本次修改）
static void leaveDemo() {
    if (!g.demo) return;
    g.demo = false;
    demoStop();
}

// ======================= 接口 =======================
// GET /  控制面板
static esp_err_t hRoot(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start - 1);
}

// GET /api/state
static esp_err_t hState(httpd_req_t* req) {
    std::lock_guard<std::mutex> lk(g_lock);
    return sendState(req);
}

// GET /api/light?on=0|1&b=0..100
static esp_err_t hLight(httpd_req_t* req) {
    Query q(req);
    std::string v;
    std::lock_guard<std::mutex> lk(g_lock);
    if (q.get("on", v)) g.lightOn = v == "1";
    if (q.get("b", v)) g.brightness = clampInt(v, 0, 100);
    stateMarkDirty();
    return sendState(req);
}

// GET /api/ind?i=0..2|all&m=off|red|green（green = 发车，亮 GREEN_MS 后自动变红）   或  /api/ind?b=5..100（亮度）
static esp_err_t hInd(httpd_req_t* req) {
    Query q(req);
    std::string is, ms;
    IndMode m;
    if (q.get("b", is)) {   // 只调亮度，不退出演示
        std::lock_guard<std::mutex> lk(g_lock);
        g.indBrightness = clampInt(is, 5, 100);
        stateMarkDirty();
        return sendState(req);
    }
    if (!q.get("m", ms) || !indModeParse(ms, m)) return sendErr(req, "bad m");
    if (!q.get("i", is)) return sendErr(req, "bad i");
    int i = atoi(is.c_str());
    if (is != "all" && (is.empty() || i < 0 || i >= IND_COUNT)) return sendErr(req, "bad i");
    std::lock_guard<std::mutex> lk(g_lock);
    leaveDemo();
    if (is == "all") {
        for (auto& x : g.ind) x = m;
    } else {
        g.ind[i] = m;
    }
    stateMarkDirty();
    return sendState(req);
}

// GET /api/time?t=Unix秒   手机校时（热点模式没有外网，靠打开网页的手机对时）
static esp_err_t hTime(httpd_req_t* req) {
    Query q(req);
    std::string v;
    if (!q.get("t", v)) return sendErr(req, "bad t");
    std::lock_guard<std::mutex> lk(g_lock);
    wallclockSetFromPhone(strtoll(v.c_str(), nullptr, 10));
    return sendState(req);
}

// 车次：可带一个字母（与 standby_font.h 的字形一致）+ 1–4 位数字
static bool validNo(const std::string& s) {
    size_t i = !s.empty() && strchr("GDCSZTKLY", s[0]) ? 1 : 0;
    size_t digits = s.size() - i;
    if (digits < 1 || digits > 4) return false;
    for (; i < s.size(); i++)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

static bool validTime(const std::string& s) {
    if (s.size() != 5 || s[2] != ':') return false;
    for (int i : {0, 1, 3, 4})
        if (s[i] < '0' || s[i] > '9') return false;
    return atoi(s.c_str()) < 24 && s[3] < '6';
}

// GET /api/oled?i=0|1&no=K108&dep=16:39&to=北京西&west=0|1（车在西侧，只对二站台有效）   no 为空 = 待机画面
//     /api/oled?c=0..255（屏幕亮度）
static esp_err_t hOled(httpd_req_t* req) {
    Query q(req);
    std::string v;
    std::lock_guard<std::mutex> lk(g_lock);
    if (q.get("c", v)) g.oledContrast = clampInt(v, 0, 255);
    if (q.get("i", v)) {
        int i = atoi(v.c_str());
        if (i < 0 || i >= OLED_COUNT) return sendErr(req, "bad i");
        OledText o;
        q.get("no", o.no);
        if (!o.no.empty()) {
            q.get("dep", o.dep);
            q.get("to", o.dest);
            o.dest = utf8Truncate(o.dest, 10);
            if (!validNo(o.no) || !validTime(o.dep) || o.dest.empty()) return sendErr(req, "bad train");
        }
        o.west = i == 0 || (q.get("west", v) && v == "1");
        leaveDemo();
        g.oled[i] = o;
    }
    displaysChanged();
    stateMarkDirty();
    return sendState(req);
}

// GET /api/demo?on=0|1
static esp_err_t hDemo(httpd_req_t* req) {
    Query q(req);
    std::string v;
    bool on = q.get("on", v) && v == "1";
    std::lock_guard<std::mutex> lk(g_lock);
    if (on && !g.demo) {
        g.demo = true;
        demoStart();
    } else if (!on) {
        leaveDemo();
    }
    stateMarkDirty();
    return sendState(req);
}

// GET /api/wifi?ssid=..&pass=..   保存后重启去连接；ssid 为空 = 只用热点
static esp_err_t hWifi(httpd_req_t* req) {
    Query q(req);
    std::string ssid, pass;
    q.get("ssid", ssid);
    q.get("pass", pass);
    {
        std::lock_guard<std::mutex> lk(g_lock);
        g.staSsid = ssid.substr(0, 32);
        g.staPass = pass.substr(0, 64);
        stateSaveNow();
    }
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_sendstr(req, "已保存，正在重启…");
    // 1 秒后重启（让响应先发出去）
    esp_timer_create_args_t a{};
    a.callback = [](void*) { esp_restart(); };
    a.name = "reboot";
    esp_timer_handle_t t;
    esp_timer_create(&a, &t);
    esp_timer_start_once(t, 1000 * 1000);
    return ESP_OK;
}

// 其他地址：热点模式下统一跳到控制面板（iPhone 连热点时会自动弹出）
static esp_err_t hOther(httpd_req_t* req) {
    if (!apMode) return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "not found");
    std::string loc = "http://" + ipString(apNetif) + "/";
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", loc.c_str());
    return httpd_resp_send(req, nullptr, 0);
}

static void startHttp() {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.max_uri_handlers = 12;
    cfg.lru_purge_enable = true;
    httpd_handle_t server = nullptr;
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));
    const struct {
        const char* uri;
        esp_err_t (*fn)(httpd_req_t*);
    } routes[] = {
        {"/", hRoot},          {"/api/state", hState}, {"/api/light", hLight}, {"/api/ind", hInd},
        {"/api/oled", hOled},  {"/api/demo", hDemo},   {"/api/wifi", hWifi},
        {"/api/time", hTime},  {"/*", hOther},   // 最后注册
    };
    for (const auto& r : routes) {
        httpd_uri_t u{};
        u.uri = r.uri;
        u.method = HTTP_GET;
        u.handler = r.fn;
        httpd_register_uri_handler(server, &u);
    }
}

// ======================= Wi-Fi =======================
// 必须在 esp_wifi_start() 之后调用
static void limitTxPower() {
    esp_err_t e = esp_wifi_set_max_tx_power(WIFI_TX_POWER);
    if (e != ESP_OK) ESP_LOGW(TAG, "设置发射功率失败：%s", esp_err_to_name(e));
}

static void onEvent(void*, esp_event_base_t base, int32_t id, void*) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        limitTxPower();
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifiEvents, BIT_CONNECTED);
        if (!apMode) {
            ESP_LOGW(TAG, "Wi-Fi 断开，重连中…");
            esp_wifi_connect();
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifiEvents, BIT_CONNECTED);
    }
}

static void startAp() {
    apMode = true;
    esp_wifi_stop();
    wifi_config_t ap{};
    size_t n = strlen(AP_SSID);
    memcpy(ap.ap.ssid, AP_SSID, n);
    ap.ap.ssid_len = n;
    strncpy((char*)ap.ap.password, AP_PASS, sizeof ap.ap.password - 1);
    ap.ap.channel = 6;
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());
    limitTxPower();
    esp_netif_ip_info_t ip{};
    esp_netif_get_ip_info(apNetif, &ip);
    dnsServerStart(ip.ip.addr);
    boardLedPattern(2);
    ESP_LOGI(TAG, "热点「%s」已开启，密码 %s，打开 http://" IPSTR, AP_SSID, AP_PASS, IP2STR(&ip.ip));
}

// 等待期间照常刷新灯和屏
static void serviceWhileWaiting(uint32_t ms) {
    uint32_t t0 = millis();
    while (millis() - t0 < ms) {
        {
            std::lock_guard<std::mutex> lk(g_lock);
            outputsLoop();
            displaysLoop();
        }
        if (xEventGroupWaitBits(wifiEvents, BIT_CONNECTED, pdFALSE, pdTRUE, pdMS_TO_TICKS(20)) & BIT_CONNECTED) return;
    }
}

void netBegin() {
    wifiEvents = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    staNetif = esp_netif_create_default_wifi_sta();
    apNetif = esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(staNetif, HOSTNAME);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));   // 账号由本程序自己保存
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onEvent, nullptr);

    std::string ssid, pass;
    {
        std::lock_guard<std::mutex> lk(g_lock);
        ssid = g.staSsid;
        pass = g.staPass;
    }
    bool connected = false;
    if (!ssid.empty()) {
        wifi_config_t sta{};
        strncpy((char*)sta.sta.ssid, ssid.c_str(), sizeof sta.sta.ssid);
        strncpy((char*)sta.sta.password, pass.c_str(), sizeof sta.sta.password);
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
        ESP_ERROR_CHECK(esp_wifi_start());
        esp_wifi_set_ps(WIFI_PS_NONE);   // 网页响应更快
        ESP_LOGI(TAG, "连接「%s」…", ssid.c_str());
        serviceWhileWaiting(STA_TIMEOUT_MS);
        connected = xEventGroupGetBits(wifiEvents) & BIT_CONNECTED;
    }
    if (connected) {
        boardLedPattern(0);
        wallclockStartNtp();
        ESP_LOGI(TAG, "已连接，打开 http://%s.local 或 http://%s", HOSTNAME, ipString(staNetif).c_str());
    } else {
        startAp();
    }

    mdns_init();
    mdns_hostname_set(HOSTNAME);
    mdns_instance_name_set("邢台站沙盘");
    mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0);

    startHttp();
}
