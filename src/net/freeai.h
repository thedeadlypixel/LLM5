// LLM5 - streaming FreeAI (OpenAI-compatible) chat client
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include <functional>

#include "../core/config.h"
#include "../core/store.h"

namespace llm5 {

class FreeAiClient {
public:
    using TextCallback = std::function<void(const char*, size_t)>;
    using DoneCallback = std::function<void()>;
    using ErrorCallback = std::function<void(const String&)>;

    FreeAiClient();

    // Blocking connect + request upload. Returns false on setup failure (see lastError()).
    bool start(const LlmConfig& cfg, const String& chatId, Store& store, TextCallback onText,
               DoneCallback onDone, ErrorCallback onError);

    // Incremental response pump. Call from the main loop.
    void poll();
    void cancel();
    void reset();

    bool active() const { return state_ == State::READING_HEADERS || state_ == State::READING_BODY; }
    bool finished() const { return state_ == State::DONE || state_ == State::FAILED; }
    const String& lastError() const { return error_; }

private:
    enum class State : uint8_t { IDLE, READING_HEADERS, READING_BODY, DONE, FAILED };

    State state_ = State::IDLE;
    WiFiClientSecure client_;
    TextCallback onText_;
    DoneCallback onDone_;
    ErrorCallback onError_;
    String error_;

    JsonDocument filter_;
    JsonDocument doc_;

    uint8_t rx_[512];
    String lineBuf_;
    String sseLine_;
    String chunkLine_;
    String trailerLine_;
    String errorBody_;
    String retryAfter_;

    int statusCode_ = 0;
    bool chunked_ = false;
    bool gotContent_ = false;
    bool sseDone_ = false;
    uint8_t chunkState_ = 0;  // 0=size, 1=data, 2=data CRLF, 3=trailers, 4=done
    uint32_t chunkRemaining_ = 0;
    uint32_t lastDataMs_ = 0;
    uint32_t startMs_ = 0;

    void processBytes(const uint8_t* data, size_t n);
    void processHeaderLine(const String& line);
    void processBody(const uint8_t* data, size_t n);
    void feedBody(const uint8_t* data, size_t n);
    void processSseLine(String line);
    void endOfBody();
    void finishStream();
    void fail(const String& msg);
    String buildHttpError();
    String apiErrorDetail();
};

}  // namespace llm5
