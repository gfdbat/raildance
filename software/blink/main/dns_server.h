// 热点模式下的极简 DNS：任何域名都解析到本机，手机连上热点后自动弹出控制面板
#pragma once
#include <cstdint>

void dnsServerStart(uint32_t ipNetworkOrder);
