#include "dns_server.h"
#include <cstring>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

static const char* TAG = "dns";
static uint32_t answerIp;

static void dnsTask(void*) {
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (sock < 0 || bind(sock, (sockaddr*)&addr, sizeof addr) < 0) {
        ESP_LOGE(TAG, "无法监听 53 端口");
        vTaskDelete(nullptr);
        return;
    }
    uint8_t buf[512];
    for (;;) {
        sockaddr_in from{};
        socklen_t fromLen = sizeof from;
        int n = recvfrom(sock, buf, sizeof buf - 16, 0, (sockaddr*)&from, &fromLen);
        if (n < 12) continue;
        // 只处理标准查询，且至少 1 个问题
        if ((buf[2] & 0x80) || buf[4] != 0 || buf[5] == 0) continue;
        // 找到第一个问题的结尾（域名 + 类型 2 字节 + 类别 2 字节）
        int p = 12;
        while (p < n && buf[p] != 0) p += buf[p] + 1;
        p += 5;
        if (p > n) continue;
        // 只保留第一个问题，丢掉附加记录
        buf[2] = 0x81; buf[3] = 0x80;          // 响应、递归可用、无错误
        buf[4] = 0; buf[5] = 1;                // 问题数 1
        buf[6] = 0; buf[7] = 1;                // 回答数 1
        buf[8] = buf[9] = buf[10] = buf[11] = 0;
        const uint8_t ans[] = {
            0xC0, 0x0C,               // 名字：指向问题里的域名
            0x00, 0x01, 0x00, 0x01,   // 类型 A，类别 IN
            0x00, 0x00, 0x00, 0x3C,   // TTL 60 秒
            0x00, 0x04,               // 数据长度 4
        };
        memcpy(buf + p, ans, sizeof ans);
        memcpy(buf + p + sizeof ans, &answerIp, 4);
        sendto(sock, buf, p + sizeof ans + 4, 0, (sockaddr*)&from, fromLen);
    }
}

void dnsServerStart(uint32_t ipNetworkOrder) {
    answerIp = ipNetworkOrder;
    xTaskCreate(dnsTask, "dns", 3072, nullptr, 4, nullptr);
}
