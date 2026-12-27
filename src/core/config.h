// LLM5 - persistent configuration and model list
#pragma once
#include <Arduino.h>

namespace llm5 {

struct LlmConfig {
    String wifiSsid;
    String wifiPass;
    String apiKey;
    String model;

    bool complete() const {
        return wifiSsid.length() > 0 && apiKey.length() > 0 && model.length() > 0;
    }
};

struct ModelInfo {
    const char* id;
    const char* name;
    const char* desc;
};

constexpr int MODEL_COUNT = 3;
extern const ModelInfo MODELS[MODEL_COUNT];

inline const char* defaultModel() { return MODELS[0].id; }

inline int modelIndex(const String& id) {
    for (int i = 0; i < MODEL_COUNT; ++i) {
        if (id == MODELS[i].id) return i;
    }
    return 0;
}

inline bool isValidModel(const String& id) {
    for (int i = 0; i < MODEL_COUNT; ++i) {
        if (id == MODELS[i].id) return true;
    }
    return false;
}

constexpr const char* APP_NAME = "LLM5";
constexpr const char* AP_SSID = "LLM5-setup";
constexpr const char* API_BASE_URL = "https://www.freeai.com/api/v1";
constexpr const char* API_HOST = "www.freeai.com";
constexpr const char* API_PATH = "/api/v1/chat/completions";

}  // namespace llm5
