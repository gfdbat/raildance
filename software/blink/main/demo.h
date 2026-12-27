// 自动演示：两个站台各自 候车（红）→ 检票（绿闪）→ 发车（绿）→ 清空 循环
// 所有函数都需已持有 g_lock
#pragma once

void demoStart();
void demoStop();      // 恢复演示前的手动设置
void demoLoop();
