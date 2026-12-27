// LLM5 - FreeAI API key check (one small blocking request)
#pragma once
#include <Arduino.h>

#include "../core/config.h"

namespace llm5 {

enum class ApiCheck : uint8_t { OK, BAD_KEY, UNREACHABLE };

// Sends a minimal chat request to FreeAI and checks the HTTP status.
// detail gets a short error text for BAD_KEY / UNREACHABLE.
ApiCheck checkApiKey(const LlmConfig& cfg, String& detail);

}  // namespace llm5
