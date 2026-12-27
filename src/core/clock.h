// LLM5 - clock helpers (build-time fallback, SNTP, Turkish local time)
#pragma once
#include <Arduino.h>

namespace llm5 {

void clockInit();
void clockStartSntp();
bool clockSynced();
uint32_t nowEpoch();
String fmtHm(uint32_t epoch);
String fmtChatTime(uint32_t epoch, uint32_t now);

}  // namespace llm5
