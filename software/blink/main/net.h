// Wi-Fi（家里路由器 / 自建热点）+ mDNS + 网页控制面板 + HTTP 接口
#pragma once

void netBegin();   // 阻塞最多 STA_TIMEOUT_MS 等待连接家里 Wi-Fi，失败则开热点
