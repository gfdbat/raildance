// 日期时间（北京时间）。来源：连家里 Wi-Fi 时用 NTP；热点模式下由打开网页的手机校时。
#pragma once
#include <cstdint>
#include <string>

void wallclockBegin();                    // 设时区
void wallclockStartNtp();                 // 连上路由器后调用
void wallclockSetFromPhone(int64_t epoch);   // NTP 已校准时忽略
std::string wallclockHm(int addSecs);      // 若干秒之后的 "hh:mm"；还没校时返回空串
std::string wallclockText();              // "yyyy-mm-dd hh:mm"；还没校时返回空串
