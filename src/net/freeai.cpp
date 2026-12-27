// LLM5 - streaming FreeAI (OpenAI-compatible) chat client implementation
#include "freeai.h"

#include <WiFi.h>
#include <stdlib.h>
#include <string.h>

#include "ca_cert.h"

namespace llm5 {

namespace {
constexpr size_t MAX_CONTEXT_BYTES = 180000;
constexpr int IDLE_HEADER_MS = 30000;
constexpr int IDLE_BODY_MS = 60000;
constexpr uint32_t MAX_REQUEST_MS = 300000;
}  // namespace

FreeAiClient::FreeAiClient() {
    filter_["choices"][0]["delta"]["content"] = true;
    filter_["choices"][0]["message"]["content"] = true;
    filter_["error"]["message"] = true;
}

void FreeAiClient::reset() {
    client_.stop();
    state_ = State::IDLE;
    error_ = "";
    lineBuf_ = "";
    sseLine_ = "";
    chunkLine_ = "";
    trailerLine_ = "";
    errorBody_ = "";
    retryAfter_ = "";
    statusCode_ = 0;
    chunked_ = false;
    gotContent_ = false;
    sseDone_ = false;
    chunkState_ = 0;
    chunkRemaining_ = 0;
    lastDataMs_ = 0;
    startMs_ = 0;
    onText_ = nullptr;
    onDone_ = nullptr;
    onError_ = nullptr;
}

void FreeAiClient::cancel() {
    if (active()) {
        client_.stop();
        state_ = State::IDLE;
    }
}

bool FreeAiClient::start(const LlmConfig& cfg, const String& chatId, Store& store,
                         TextCallback onText, DoneCallback onDone, ErrorCallback onError) {
    reset();
    onText_ = onText;
    onDone_ = onDone;
    onError_ = onError;

    if (WiFi.status() != WL_CONNECTED) {
        error_ = "Wi-Fi not connected";
        state_ = State::FAILED;
        return false;
    }
    if (cfg.apiKey.length() == 0) {
        error_ = "API key missing";
        state_ = State::FAILED;
        return false;
    }

    size_t startOff = store.contextStartOffset(chatId, MAX_CONTEXT_BYTES);
    String prefix = String("{\"model\":\"") + cfg.model + "\",\"stream\":true,\"messages\":[";
    size_t bodyLen = prefix.length() + 2;  // "]}"
    int msgCount = 0;
    store.forEachMessageLine(chatId, startOff, [&](const String& line) {
        int t2 = line.indexOf('\t', 2);
        if (t2 < 0) return;
        size_t jsonLen = line.length() - (size_t)(t2 + 1);
        if (msgCount > 0) bodyLen += 1;  // comma
        bodyLen += strlen("{\"role\":\"") + strlen(roleForMessageLine(line)) +
                   strlen("\",\"content\":") + jsonLen + 1;
        ++msgCount;
    });
    if (msgCount == 0) {
        error_ = "no message to send";
        state_ = State::FAILED;
        return false;
    }

    client_.setCACert(ROOT_CA_PEM);
    client_.setTimeout(15000);
    client_.setHandshakeTimeout(15);
    if (!client_.connect(API_HOST, 443)) {
        error_ = "could not connect to server";
        state_ = State::FAILED;
        client_.stop();
        return false;
    }

    String head;
    head.reserve(300 + cfg.apiKey.length());
    head += "POST ";
    head += API_PATH;
    head += " HTTP/1.1\r\nHost: ";
    head += API_HOST;
    head += "\r\nAuthorization: Bearer ";
    head += cfg.apiKey;
    head += "\r\nContent-Type: application/json\r\nAccept: text/event-stream\r\n"
            "Connection: close\r\nContent-Length: ";
    head += String((unsigned long)bodyLen);
    head += "\r\n\r\n";
    client_.print(head);

    client_.write((const uint8_t*)prefix.c_str(), prefix.length());
    int idx = 0;
    store.forEachMessageLine(chatId, startOff, [&](const String& line) {
        int t2 = line.indexOf('\t', 2);
        if (t2 < 0) return;
        if (idx > 0) client_.write((const uint8_t*)",", 1);
        String pre = String("{\"role\":\"") + roleForMessageLine(line) + "\",\"content\":";
        client_.write((const uint8_t*)pre.c_str(), pre.length());
        const char* jsonPtr = line.c_str() + t2 + 1;
        size_t jsonLen = line.length() - (size_t)(t2 + 1);
        client_.write((const uint8_t*)jsonPtr, jsonLen);
        client_.write((const uint8_t*)"}", 1);
        ++idx;
        yield();
    });
    client_.write((const uint8_t*)"]}", 2);

    state_ = State::READING_HEADERS;
    startMs_ = lastDataMs_ = millis();
    lineBuf_ = "";
    sseLine_ = "";
    chunkLine_ = "";
    trailerLine_ = "";
    errorBody_ = "";
    statusCode_ = 0;
    chunked_ = false;
    chunkState_ = 0;
    sseDone_ = false;
    gotContent_ = false;
    return true;
}

void FreeAiClient::poll() {
    if (!active()) return;
    uint32_t now = millis();

    while (state_ == State::READING_HEADERS || state_ == State::READING_BODY) {
        int avail = client_.available();
        if (avail <= 0) break;
        int want = avail > (int)sizeof(rx_) ? (int)sizeof(rx_) : avail;
        int n = client_.read(rx_, want);
        if (n <= 0) break;
        lastDataMs_ = now;
        processBytes(rx_, (size_t)n);
    }
    if (!active()) return;

    if (now - startMs_ > MAX_REQUEST_MS) {
        fail("request timed out");
        return;
    }

    if (!client_.connected()) {
        if (state_ == State::READING_HEADERS) {
            fail("server did not respond");
        } else {
            endOfBody();
        }
        return;
    }

    uint32_t idle = (state_ == State::READING_HEADERS) ? IDLE_HEADER_MS : IDLE_BODY_MS;
    if (now - lastDataMs_ > idle) {
        fail(state_ == State::READING_HEADERS ? "server did not respond" : "response timed out");
    }
}

void FreeAiClient::processBytes(const uint8_t* data, size_t n) {
    size_t i = 0;
    while (i < n && state_ == State::READING_HEADERS) {
        char c = (char)data[i++];
        if (c == '\r') continue;
        if (c == '\n') {
            String line = lineBuf_;
            lineBuf_ = "";
            processHeaderLine(line);
            if (state_ != State::READING_HEADERS) break;
        } else if (lineBuf_.length() < 600) {
            lineBuf_ += c;
        }
    }
    if (state_ == State::READING_BODY && i < n) processBody(data + i, n - i);
}

void FreeAiClient::processHeaderLine(const String& line) {
    if (line.length() == 0) {
        if (statusCode_ == 0) {
            fail("invalid server response");
            return;
        }
        state_ = State::READING_BODY;
        chunkState_ = 0;
        chunkRemaining_ = 0;
        chunkLine_ = "";
        trailerLine_ = "";
        lineBuf_ = "";
        return;
    }
    if (line.startsWith("HTTP/")) {
        int sp = line.indexOf(' ');
        if (sp > 0) statusCode_ = line.substring(sp + 1, sp + 4).toInt();
        return;
    }
    String lower = line;
    lower.toLowerCase();
    if (lower.startsWith("transfer-encoding:") && lower.indexOf("chunked") >= 0) {
        chunked_ = true;
    } else if (lower.startsWith("retry-after:")) {
        retryAfter_ = line.substring(12);
        retryAfter_.trim();
    }
}

void FreeAiClient::processBody(const uint8_t* data, size_t n) {
    if (!chunked_) {
        feedBody(data, n);
        return;
    }
    size_t i = 0;
    while (i < n && state_ == State::READING_BODY) {
        switch (chunkState_) {
            case 0: {
                char c = (char)data[i++];
                if (c == '\r') break;
                if (c == '\n') {
                    int semi = chunkLine_.indexOf(';');
                    if (semi >= 0) chunkLine_ = chunkLine_.substring(0, semi);
                    chunkLine_.trim();
                    uint32_t val = (uint32_t)strtoul(chunkLine_.c_str(), nullptr, 16);
                    chunkLine_ = "";
                    if (val == 0) {
                        chunkState_ = 3;
                        trailerLine_ = "";
                    } else {
                        chunkRemaining_ = val;
                        chunkState_ = 1;
                    }
                } else if (chunkLine_.length() < 16) {
                    chunkLine_ += c;
                }
                break;
            }
            case 1: {
                size_t take = n - i;
                if (take > chunkRemaining_) take = chunkRemaining_;
                feedBody(data + i, take);
                i += take;
                chunkRemaining_ -= (uint32_t)take;
                if (chunkRemaining_ == 0) chunkState_ = 2;
                break;
            }
            case 2: {
                char c = (char)data[i++];
                if (c == '\n') chunkState_ = 0;
                break;
            }
            case 3: {
                char c = (char)data[i++];
                if (c == '\r') break;
                if (c == '\n') {
                    if (trailerLine_.length() == 0) {
                        chunkState_ = 4;
                        endOfBody();
                    } else {
                        trailerLine_ = "";
                    }
                } else if (trailerLine_.length() < 128) {
                    trailerLine_ += c;
                }
                break;
            }
            default:
                i = n;
                break;
        }
    }
}

void FreeAiClient::feedBody(const uint8_t* data, size_t len) {
    if (len == 0 || state_ != State::READING_BODY) return;
    if (statusCode_ != 200) {
        if (errorBody_.length() < 900) {
            size_t room = 900 - errorBody_.length();
            if (room > len) room = len;
            for (size_t i = 0; i < room; ++i) errorBody_ += (char)data[i];
        }
        return;
    }
    for (size_t i = 0; i < len; ++i) {
        char c = (char)data[i];
        if (c == '\r') continue;
        if (c == '\n') {
            String line = sseLine_;
            sseLine_ = "";
            processSseLine(line);
            if (state_ != State::READING_BODY) return;
        } else if (sseLine_.length() < 12000) {
            sseLine_ += c;
        }
    }
}

void FreeAiClient::processSseLine(String line) {
    line.trim();
    if (line.length() == 0) return;
    if (!line.startsWith("data:")) return;
    String payload = line.substring(5);
    payload.trim();
    if (payload == "[DONE]") {
        sseDone_ = true;
        finishStream();
        return;
    }

    doc_.clear();
    DeserializationError err =
        deserializeJson(doc_, payload, DeserializationOption::Filter(filter_));
    if (err) return;

    JsonVariantConst ev = doc_["error"]["message"];
    if (ev.is<const char*>()) {
        const char* m = ev.as<const char*>();
        if (m && *m) {
            fail(String("API: ") + m);
            return;
        }
    }

    const char* content = nullptr;
    JsonVariantConst cv = doc_["choices"][0]["delta"]["content"];
    if (cv.is<const char*>()) {
        content = cv.as<const char*>();
    } else {
        JsonVariantConst mv = doc_["choices"][0]["message"]["content"];
        if (mv.is<const char*>()) content = mv.as<const char*>();
    }
    if (content && *content) {
        gotContent_ = true;
        if (onText_) onText_(content, strlen(content));
    }
}

void FreeAiClient::endOfBody() {
    if (!active()) return;
    if (statusCode_ != 200) {
        fail(buildHttpError());
        return;
    }
    finishStream();
}

void FreeAiClient::finishStream() {
    if (state_ == State::DONE || state_ == State::FAILED) return;
    if (!gotContent_) {
        fail("empty response");
        return;
    }
    state_ = State::DONE;
    client_.stop();
    if (onDone_) onDone_();
}

void FreeAiClient::fail(const String& msg) {
    if (state_ == State::DONE || state_ == State::FAILED) return;
    state_ = State::FAILED;
    error_ = msg;
    client_.stop();
    if (onError_) onError_(error_);
}

String FreeAiClient::apiErrorDetail() {
    if (errorBody_.length() == 0) return "";
    doc_.clear();
    DeserializationError err = deserializeJson(doc_, errorBody_);
    if (err) return "";
    JsonVariantConst ev = doc_["error"]["message"];
    if (ev.is<const char*>()) {
        const char* m = ev.as<const char*>();
        if (m) return String(m);
    }
    JsonVariantConst mv = doc_["message"];
    if (mv.is<const char*>()) {
        const char* m = mv.as<const char*>();
        if (m) return String(m);
    }
    return "";
}

String FreeAiClient::buildHttpError() {
    String msg;
    if (statusCode_ == 401) {
        msg = "invalid API key (401)";
    } else if (statusCode_ == 403) {
        msg = "access denied (403)";
    } else if (statusCode_ == 404) {
        msg = "API endpoint not found (404)";
    } else if (statusCode_ == 429) {
        msg = "too many requests (429)";
        if (retryAfter_.length() > 0) msg += ", retry in " + retryAfter_ + " s";
    } else if (statusCode_ >= 500) {
        msg = String("server error (") + String(statusCode_) + ")";
    } else {
        msg = String("API error (") + String(statusCode_) + ")";
    }
    String detail = apiErrorDetail();
    if (detail.length() > 0) {
        if (detail.length() > 90) detail = detail.substring(0, 87) + "...";
        msg += ": " + detail;
    }
    if (msg.length() > 220) msg = msg.substring(0, 217) + "...";
    return msg;
}

}  // namespace llm5
