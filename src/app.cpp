// LLM5 - application state machine and all screens
#include "app.h"

#include <M5Cardputer.h>
#include <WiFi.h>
#include <iterator>
#include <math.h>
#include <string.h>

#include "core/clock.h"
#include "net/apicheck.h"
#include "net/web_pages.h"
#include "ui/logo_data.h"

namespace llm5 {

namespace {

constexpr uint32_t SPLASH_MS = 2000;
constexpr uint32_t CONNECT_TIMEOUT_MS = 15000;
constexpr uint32_t SNTP_WAIT_MS = 2500;
constexpr uint32_t WEB_SAVE_DELAY_MS = 8000;
constexpr uint32_t WIFI_OK_MS = 2000;
constexpr uint32_t API_OK_MS = 2000;
constexpr uint32_t API_CHECK_DELAY_MS = 150;
constexpr uint32_t DELETE_DONE_MS = 1500;
constexpr int CHAT_VIEW_TOP = 0;
constexpr int CHAT_VIEW_H = 97;
constexpr int CHAT_VIEW_BOTTOM = CHAT_VIEW_TOP + CHAT_VIEW_H;  // 97
constexpr size_t CHAT_WINDOW_BYTES = 12000;
constexpr size_t CHAT_WINDOW_MAX_MSGS = 24;
constexpr size_t CHAT_UI_MAX_BYTES = 30000;
constexpr int BUBBLE_FONT_H = 17;   // font_chat line height
constexpr int BUBBLE_PAD_X = 8;
constexpr int BUBBLE_PAD_Y = 4;
constexpr int BUBBLE_GAP = 6;
constexpr int BUBBLE_TEXT_MAX_W = 188;
constexpr int INPUT_MAX_LEN = 400;
constexpr int WIFI_ROWS = 5;
constexpr int HOME_ROWS = 3;

TextLine mkLine(int start, int len) {
    TextLine t;
    t.start = (uint32_t)start;
    t.len = (uint32_t)len;
    return t;
}

String ellipsizeTitle(const String& raw) {
    String out;
    out.reserve(64);
    bool lastSpace = false;
    for (size_t i = 0; i < raw.length(); ++i) {
        char c = raw.charAt(i);
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (c == ' ') {
            if (lastSpace || out.length() == 0) continue;
            lastSpace = true;
        } else {
            lastSpace = false;
        }
        out += c;
    }
    out.trim();
    if (out.length() == 0) out = "new chat";
    if (out.length() > 48) {
        size_t n = 48;
        while (n > 0 && (((uint8_t)out.charAt(n)) & 0xC0) == 0x80) --n;
        out = out.substring(0, n);
        out.trim();
    }
    return out;
}

// Decodes a 4-bit indexed RLE bitmap (count, index pairs ended by 0).
void drawIndexedRle(Display& d, const uint16_t* pal, const uint8_t* rle, int x, int y, int w) {
    const uint8_t* p = rle;
    int px = x, py = y, col = 0;
    for (;;) {
        uint8_t n = *p++;
        if (!n) break;
        uint8_t v = *p++;
        uint16_t c = pal[v & 15];
        for (uint8_t i = 0; i < n; ++i) {
            d.pixel(px + col, py, c);
            if (++col == w) {
                col = 0;
                ++py;
            }
        }
    }
}

void drawWifiIcon(Display& d, int cx, int cy, uint16_t dim, int lit, uint16_t litColor) {
    // Small Wi-Fi icon: a dot with three arcs above it. (cx, cy) is the dot center.
    // Arcs 0..lit-1 light up in litColor; the rest stay in dim.
    d.fillCircle(cx, cy, 1, litColor);
    for (int i = 0; i < 3; ++i) {
        uint16_t color = (i < lit) ? litColor : dim;
        float r = 3.0f + i * 3.0f;
        for (int deg = -140; deg <= -40; ++deg) {
            float a = (float)deg * 0.0174533f;
            d.pixel(cx + (int)lroundf(cosf(a) * r), cy + (int)lroundf(sinf(a) * r), color);
            d.pixel(cx + (int)lroundf(cosf(a) * (r + 0.7f)),
                    cy + (int)lroundf(sinf(a) * (r + 0.7f)), color);
        }
    }
}

}  // namespace

// ============================================================================
// Lifecycle
// ============================================================================

void App::begin() {
    clockInit();
    disp_.begin();

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);

    state_ = State::BOOT;
    splashStart_ = millis();
    lastRenderMs_ = 0;
    dirty_ = true;
}

void App::update() {
    uint32_t now = millis();

    // Captive portal web server
    if (apOn_) {
        dns_.processNextRequest();
        server_.handleClient();
        if (webCheck_ == 3) updateWebCheck(now);
        if (webSaved_ && (uint32_t)(now - webSavedAt_) >= WEB_SAVE_DELAY_MS) {
            finishWebSetup();
        }
    }

    // Timer-driven state updates
    switch (state_) {
        case State::BOOT:
            if ((uint32_t)(now - splashStart_) >= SPLASH_MS) {
                // Check the SD card after the splash so the logo shows first
                if (!store_.mount()) {
                    state_ = State::SD_ERROR;
                    dirty_ = true;
                } else {
                    store_.loadConfig(cfg_);
                    finishBoot();
                }
            }
            break;
        case State::WIFI_LIST:
            if (scanning_ && scanPending_) {
                scanPending_ = false;
                startScan();
            }
            break;
        case State::CONNECTING:
            updateConnect(now);
            break;
        case State::WIFI_OK:
            if ((uint32_t)(now - wifiOkStartMs_) >= WIFI_OK_MS) {
                if (origin_ == Origin::SETUP || origin_ == Origin::BOOT) {
                    reloadChats();
                    homeSel_ = -1;
                    homeScroll_ = 0;
                    state_ = State::HOME;
                } else {
                    state_ = State::API_KEY;
                    field_ = "";
                }
                dirty_ = true;
            }
            break;
        case State::API_CHECK:
            if (!apiChecked_ && (uint32_t)(now - apiCheckStartMs_) >= API_CHECK_DELAY_MS) {
                apiChecked_ = true;
                String msg;
                ApiCheck res = checkApiKey(cfg_, msg);
                apiErrMsg_ = msg;
                apiErrBad_ = res == ApiCheck::BAD_KEY;
                if (res == ApiCheck::OK) {
                    apiOkStartMs_ = now ? now : 1;
                    state_ = State::API_OK;
                } else {
                    state_ = State::API_FAIL;
                }
                dirty_ = true;
            }
            break;
        case State::API_OK:
            if ((uint32_t)(now - apiOkStartMs_) >= API_OK_MS) {
                if (flow_ == Flow::SETUP) {
                    modelSel_ = modelIndex(cfg_.model);
                    state_ = State::MODEL_SELECT;
                } else {
                    store_.saveConfig(cfg_);
                    state_ = State::SETTINGS;
                }
                dirty_ = true;
            }
            break;
        case State::CHAT:
            if (streaming_) ai_.poll();
            break;
        case State::DELETE_DONE:
            if ((uint32_t)(now - deleteDoneMs_) >= DELETE_DONE_MS) {
                homeSel_ = -1;
                homeScroll_ = 0;
                state_ = State::HOME;
                dirty_ = true;
            }
            break;
        default:
            break;
    }

    // Keyboard
    KeyEvent ev = keys_.poll(textModeFor(state_));
    // Backspace acts as back in menus, in an empty text field and in an empty chat input.
    // On the home screen it stays a delete key for the selected chat.
    if (ev.del) {
        if (!textModeFor(state_) && state_ != State::HOME) {
            ev.del = false;
            ev.back = true;
        } else if (state_ == State::CHAT && input_.length() == 0) {
            ev.del = false;
            ev.back = true;
        } else if (state_ != State::CHAT && state_ != State::HOME && field_.length() == 0) {
            ev.del = false;
            ev.back = true;
        }
    }
    if (ev.any()) {
        handleKey(ev, now);
        dirty_ = true;
    }

    // Render
    bool anim = state_ == State::BOOT || state_ == State::AP_HELP ||
                state_ == State::CONNECTING || state_ == State::API_CHECK ||
                state_ == State::CHAT || (state_ == State::WIFI_LIST && scanning_);
    if (dirty_ || (anim && (uint32_t)(now - lastRenderMs_) >= 100)) {
        render(now);
        disp_.push();
        lastRenderMs_ = now;
        dirty_ = false;
    }
}

bool App::textModeFor(State s) const {
    return s == State::CHAT || s == State::WIFI_PASS || s == State::API_KEY ||
           s == State::WIFI_SSID;
}

// ============================================================================
// Flow helpers
// ============================================================================

void App::finishBoot() {
    if (cfg_.complete()) {
        startConnect(Origin::BOOT);
    } else {
        flow_ = Flow::SETUP;
        origin_ = Origin::SETUP;
        startAP();
        state_ = State::AP_HELP;
    }
    dirty_ = true;
}

void App::startAP() {
    if (apOn_) return;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID, nullptr, 6);
    delay(50);
    dns_.start(53, "*", WiFi.softAPIP());

    server_.on("/", HTTP_GET, [this]() {
        server_.sendHeader("Cache-Control", "no-store");
        if (webCheck_ == 1) {
            server_.send_P(200, PSTR("text/html; charset=utf-8"), WEB_SAVED_HTML);
        } else {
            server_.send_P(200, PSTR("text/html; charset=utf-8"), WEB_SETUP_HTML);
        }
    });
    server_.on("/check", HTTP_POST, [this]() { handleWebCheck(); });
    server_.on("/status", HTTP_GET, [this]() {
        server_.sendHeader("Cache-Control", "no-store");
        String json;
        if (webCheck_ == 1) {
            json = "{\"state\":\"ok\"}";
        } else if (webCheck_ == 2) {
            json = String("{\"state\":\"fail\",\"error\":\"") + webCheckErr_ + "\"}";
        } else if (webCheck_ == 3) {
            json = "{\"state\":\"pending\"}";
        } else {
            json = "{\"state\":\"idle\"}";
        }
        server_.send(200, "application/json", json);
    });
    server_.on("/scan", HTTP_GET, [this]() {
        WiFi.scanDelete();
        int n = WiFi.scanNetworks();  // blocking, a few seconds
        String json = "[";
        for (int i = 0; i < n; ++i) {
            if (i) json += ",";
            String ssid = WiFi.SSID(i);
            // JSON-escape the SSID
            String esc;
            for (size_t c = 0; c < ssid.length(); ++c) {
                char ch = ssid[c];
                if (ch == '"' || ch == '\\') { esc += '\\'; esc += ch; }
                else if (ch == '\n') esc += "\\n";
                else if (ch == '\r') esc += "\\r";
                else if (ch == '\t') esc += "\\t";
                else esc += ch;
            }
            json += "{\"ssid\":\"" + esc + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
        }
        json += "]";
        WiFi.scanDelete();
        server_.send(200, "application/json", json);
    });
    server_.onNotFound([this]() {
        if (server_.method() == HTTP_GET) {
            server_.sendHeader("Location", "http://192.168.4.1/", true);
            server_.send(302, "text/plain", "");
        } else {
            server_.send(404, "text/plain", "not found");
        }
    });
    server_.begin();
    apOn_ = true;
    webSaved_ = false;
    webCheck_ = 0;
    webCheckErr_ = "";
    webPhase_ = 0;
}

void App::stopAP() {
    if (!apOn_) return;
    server_.stop();
    dns_.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apOn_ = false;
    webSaved_ = false;
}

void App::handleWebCheck() {
    String ssid = server_.arg("ssid");
    String pass = server_.arg("pass");
    String key = server_.arg("key");
    String model = server_.arg("model");
    ssid.trim();
    key.trim();
    if (!isValidModel(model)) model = defaultModel();

    if (ssid.length() == 0 || key.length() == 0) {
        webCheck_ = 2;
        webCheckErr_ = "Enter the Wi-Fi network name and the FreeAI API key.";
        server_.send(200, "application/json", "{\"ok\":false,\"error\":\"Enter the Wi-Fi network name and the FreeAI API key.\"}");
        return;
    }

    // Do the slow work (join Wi-Fi, check the API key) in the main loop so this
    // request answers at once. The page polls /status for the result.
    webSsid_ = ssid;
    webPass_ = pass;
    webKey_ = key;
    webModel_ = model;
    webCheckErr_ = "";
    webPhase_ = 0;
    webCheck_ = 3;
    dirty_ = true;
    server_.send(200, "application/json", "{\"ok\":true,\"pending\":true}");
}

void App::updateWebCheck(uint32_t now) {
    auto fail = [this](const String& msg) {
        webCheck_ = 2;
        webCheckErr_ = msg;
        webPhase_ = 0;
        dirty_ = true;
        Serial.printf("[llm5] web fail: %s\n", msg.c_str());
    };

    if (webPhase_ == 0) {
        Serial.printf("[llm5] web check ssid=%s\n", webSsid_.c_str());
        webPhase_ = 1;
        webStartMs_ = now ? now : 1;
        if (!(WiFi.status() == WL_CONNECTED && WiFi.SSID() == webSsid_)) {
            WiFi.disconnect(false, false);
            delay(10);
            WiFi.begin(webSsid_.c_str(), webPass_.c_str());
        }
        return;
    }

    if (webPhase_ == 1) {
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println("[llm5] web joined wifi");
            webPhase_ = 2;
            return;
        }
        if ((uint32_t)(now - webStartMs_) >= CONNECT_TIMEOUT_MS) {
            wl_status_t st = WiFi.status();
            WiFi.disconnect(false, false);
            if (st == WL_NO_SSID_AVAIL) {
                fail("Wi-Fi network not found. Check the network name.");
            } else if (st == WL_CONNECT_FAILED) {
                fail("Wi-Fi password may be wrong.");
            } else {
                fail("Could not join the Wi-Fi network. Use a 2.4 GHz network.");
            }
        }
        return;
    }

    if (webPhase_ == 2) {
        webPhase_ = 0;
        LlmConfig test = cfg_;
        test.apiKey = webKey_;
        String detail;
        ApiCheck res = checkApiKey(test, detail);
        Serial.printf("[llm5] web api res=%d detail=%s\n", (int)res, detail.c_str());
        if (res == ApiCheck::BAD_KEY) {
            fail("FreeAI rejected the API key. Check the key at FreeAi.com.");
            return;
        }
        if (res == ApiCheck::UNREACHABLE) {
            fail(String("Could not check the API key: ") + (detail.length() ? detail : String("no response")) +
                 ".");
            return;
        }
        cfg_.wifiSsid = webSsid_;
        cfg_.wifiPass = webPass_;
        cfg_.apiKey = webKey_;
        cfg_.model = webModel_;
        store_.saveConfig(cfg_);
        webCheck_ = 1;
        webCheckErr_ = "";
        webSaved_ = true;
        webSavedAt_ = millis();
        Serial.println("[llm5] web saved ok");
    }
}

void App::startConnect(Origin o) {
    origin_ = o;
    stopAP();
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(true, false);
    WiFi.begin(cfg_.wifiSsid.c_str(), cfg_.wifiPass.c_str());
    connectStartMs_ = millis();
    connectedAtMs_ = 0;
    connectError_ = "";
    scanning_ = false;
    state_ = State::CONNECTING;
    dirty_ = true;
}

void App::updateConnect(uint32_t now) {
    if (WiFi.status() == WL_CONNECTED) {
        if (connectedAtMs_ == 0) {
            connectedAtMs_ = now ? now : 1;
            clockStartSntp();
            WiFi.setSleep(false);
        }
        if (origin_ == Origin::SETUP_WIFI || clockSynced() ||
            (uint32_t)(now - connectedAtMs_) >= SNTP_WAIT_MS) {
            finishConnect();
        }
        return;
    }
    if ((uint32_t)(now - connectStartMs_) >= CONNECT_TIMEOUT_MS) {
        wl_status_t st = WiFi.status();
        if (st == WL_NO_SSID_AVAIL) {
            connectError_ = "Wi-Fi network not found";
        } else if (st == WL_CONNECT_FAILED) {
            connectError_ = "password may be wrong";
        } else {
            connectError_ = "could not join the Wi-Fi network";
        }
        WiFi.disconnect();
        state_ = State::CONNECT_ERROR;
        dirty_ = true;
    }
}

void App::finishConnect() {
    if (origin_ == Origin::SETTINGS) {
        state_ = State::SETTINGS;
        settingsSel_ = 0;
    } else if (origin_ == Origin::SETUP_WIFI) {
        wifiOkStartMs_ = millis() ? millis() : 1;
        state_ = State::WIFI_OK;
    } else {
        wifiOkStartMs_ = millis() ? millis() : 1;
        state_ = State::WIFI_OK;
    }
    dirty_ = true;
}

// Called after the web form passed its checks: leave the setup AP and go on
// with the station link that is already up.
void App::finishWebSetup() {
    webSaved_ = false;
    stopAP();
    WiFi.mode(WIFI_STA);
    if (WiFi.status() == WL_CONNECTED) {
        clockStartSntp();
        WiFi.setSleep(false);
        origin_ = Origin::SETUP;
        wifiOkStartMs_ = millis() ? millis() : 1;
        state_ = State::WIFI_OK;
    } else {
        startConnect(Origin::SETUP);
    }
    dirty_ = true;
}

void App::openWifiList(Flow flow) {
    flow_ = flow;
    wifiSel_ = 0;
    wifiScroll_ = 0;
    netSsid_.clear();
    netRssi_.clear();
    scanning_ = true;
    scanPending_ = true;
    state_ = State::WIFI_LIST;
    dirty_ = true;
}

// Blocking scan. The radio is restarted first, then scanned a few times until
// at least one network shows up. Right after leaving AP mode the ESP32 can
// return 0 networks on the first tries.
void App::startScan() {
    if (apOn_) stopAP();
    WiFi.mode(WIFI_OFF);
    delay(100);
    WiFi.mode(WIFI_STA);
    delay(100);

    int n = 0;
    for (int attempt = 1; attempt <= 4; ++attempt) {
        WiFi.scanDelete();
        n = WiFi.scanNetworks(false, true);
        Serial.printf("[llm5] scan %d result %d\n", attempt, n);
        if (n > 0) break;
        delay(400);
    }

    struct Net {
        String ssid;
        int32_t rssi;
    };
    std::vector<Net> nets;
    for (int i = 0; i < n; ++i) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) continue;
        int32_t r = WiFi.RSSI(i);
        bool merged = false;
        for (auto& e : nets) {
            if (e.ssid == s) {
                if (r > e.rssi) e.rssi = r;
                merged = true;
                break;
            }
        }
        if (!merged) nets.push_back({s, r});
    }
    for (size_t i = 0; i + 1 < nets.size(); ++i) {
        size_t best = i;
        for (size_t j = i + 1; j < nets.size(); ++j) {
            if (nets[j].rssi > nets[best].rssi) best = j;
        }
        if (best != i) {
            Net t = nets[i];
            nets[i] = nets[best];
            nets[best] = t;
        }
    }
    netSsid_.clear();
    netRssi_.clear();
    for (auto& e : nets) {
        netSsid_.push_back(e.ssid);
        netRssi_.push_back(e.rssi);
    }
    WiFi.scanDelete();
    scanning_ = false;
    if (wifiSel_ > (int)netSsid_.size()) wifiSel_ = (int)netSsid_.size();
    dirty_ = true;
}

void App::reloadChats() {
    store_.listChats(chats_);
    if (homeSel_ >= (int)chats_.size()) homeSel_ = (int)chats_.size() - 1;
    if (homeSel_ < -1) homeSel_ = -1;
    int maxScroll = (int)chats_.size() - HOME_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (homeScroll_ > maxScroll) homeScroll_ = maxScroll;
    if (homeScroll_ < 0) homeScroll_ = 0;
}

String App::makeTitle(const String& text) const {
    return ellipsizeTitle(text);
}

String App::maskedKey() const {
    if (cfg_.apiKey.length() <= 4) return "••••";
    return String("••••") + cfg_.apiKey.substring(cfg_.apiKey.length() - 4);
}

void App::openNewChat() {
    curChat_ = ChatMeta();
    curChat_.model = cfg_.model;
    msgs_.clear();
    winRes_ = WindowResult();
    chatHasOlder_ = false;
    scrollFromBottom_ = 0;
    uiBytes_ = 0;
    input_ = "";
    state_ = State::CHAT;
    dirty_ = true;
}

void App::openChat(const ChatMeta& meta) {
    curChat_ = meta;
    msgs_.clear();
    winRes_ = WindowResult();
    store_.loadWindow(curChat_, 1000000000, CHAT_WINDOW_BYTES, CHAT_WINDOW_MAX_MSGS, msgs_,
                      winRes_);
    chatHasOlder_ = winRes_.older;
    uiBytes_ = 0;
    for (auto& m : msgs_) uiBytes_ += m.content.length();
    scrollFromBottom_ = 0;
    input_ = "";
    state_ = State::CHAT;
    dirty_ = true;
}

void App::leaveChat() {
    if (streaming_) {
        cancelStreamAndLeave();
        return;
    }
    reloadChats();
    homeSel_ = -1;
    state_ = State::HOME;
    dirty_ = true;
}

void App::sendMessage() {
    if (streaming_) return;
    String text = input_;
    text.trim();
    if (text.length() == 0) return;
    uint32_t ts = nowEpoch();

    if (curChat_.id.length() == 0) {
        curChat_.model = cfg_.model;
        curChat_.title = makeTitle(text);
        if (!store_.createChat(curChat_)) {
            UiMessage e;
            e.user = false;
            e.isError = true;
            e.content = "error: could not save chat (SD card)";
            e.ts = ts;
            msgs_.push_back(e);
            input_ = "";
            scrollFromBottom_ = 0;
            dirty_ = true;
            return;
        }
    } else {
        curChat_.updated = ts;
        curChat_.model = cfg_.model;
        store_.writeHeader(curChat_);
    }

    if (!store_.appendUserMessage(curChat_.id, ts, text)) {
        UiMessage e;
        e.user = false;
        e.isError = true;
        e.content = "error: could not write to SD card";
        e.ts = ts;
        msgs_.push_back(e);
        input_ = "";
        scrollFromBottom_ = 0;
        dirty_ = true;
        return;
    }

    UiMessage um;
    um.user = true;
    um.ts = ts;
    um.content = text;
    msgs_.push_back(um);
    uiBytes_ += text.length();

    UiMessage am;
    am.user = false;
    am.ts = ts;
    am.streaming = true;
    msgs_.push_back(am);

    input_ = "";
    scrollFromBottom_ = 0;

    if (!store_.beginAssistantAppend(curChat_.id, ts)) {
        msgs_.pop_back();
        handleStreamError("could not write to SD card");
        return;
    }

    streaming_ = true;
    bool ok = ai_.start(
        cfg_, curChat_.id, store_,
        [this](const char* d, size_t n) { onAiText(d, n); },
        [this]() { onAiDone(); },
        [this](const String& e) { onAiError(e); });
    if (!ok) {
        handleStreamError(ai_.lastError().length() ? ai_.lastError() : String("could not start request"));
    }
    dirty_ = true;
}

void App::onAiText(const char* data, size_t len) {
    if (msgs_.empty()) return;
    UiMessage& m = msgs_.back();
    m.content.concat(data, (unsigned int)len);
    m.layoutDirty = true;
    uiBytes_ += len;
    store_.appendAssistantChunk(data, len);
    scrollFromBottom_ = 0;
    dirty_ = true;
}

void App::onAiDone() {
    streaming_ = false;
    store_.endAssistantAppend();
    if (!msgs_.empty()) {
        msgs_.back().streaming = false;
        msgs_.back().layoutDirty = true;
    }
    curChat_.updated = nowEpoch();
    store_.writeHeader(curChat_);
    dirty_ = true;
}

void App::onAiError(const String& msg) {
    handleStreamError(msg);
}

void App::handleStreamError(const String& msg) {
    streaming_ = false;
    store_.endAssistantAppend();
    if (!msgs_.empty() && !msgs_.back().user) {
        if (msgs_.back().content.length() == 0) {
            msgs_.pop_back();
        } else {
            msgs_.back().streaming = false;
            msgs_.back().layoutDirty = true;
        }
    }
    UiMessage e;
    e.user = false;
    e.isError = true;
    e.ts = nowEpoch();
    e.content = "error: " + msg;
    msgs_.push_back(e);
    uiBytes_ += e.content.length();
    curChat_.updated = nowEpoch();
    if (curChat_.id.length() > 0) store_.writeHeader(curChat_);
    scrollFromBottom_ = 0;
    dirty_ = true;
}

void App::cancelStreamAndLeave() {
    streaming_ = false;
    ai_.cancel();
    store_.endAssistantAppend();
    if (!msgs_.empty() && !msgs_.back().user) {
        if (msgs_.back().content.length() == 0) {
            msgs_.pop_back();
        } else {
            msgs_.back().streaming = false;
            msgs_.back().layoutDirty = true;
        }
    }
    if (curChat_.id.length() > 0) {
        curChat_.updated = nowEpoch();
        store_.writeHeader(curChat_);
    }
    reloadChats();
    homeSel_ = -1;
    state_ = State::HOME;
    dirty_ = true;
}

void App::loadOlder() {
    if (!chatHasOlder_ || winRes_.firstLine <= 2) {
        chatHasOlder_ = false;
        return;
    }
    if (uiBytes_ >= CHAT_UI_MAX_BYTES) return;

    std::vector<UiMessage> older;
    WindowResult r2;
    if (!store_.loadWindow(curChat_, winRes_.firstLine, CHAT_WINDOW_BYTES, CHAT_WINDOW_MAX_MSGS,
                           older, r2) ||
        older.empty()) {
        chatHasOlder_ = false;
        return;
    }

    int added = 0;
    for (auto& m : older) {
        layoutMessage(m, BUBBLE_TEXT_MAX_W);
        added += blockHeight(m);
        uiBytes_ += m.content.length();
    }
    msgs_.insert(msgs_.begin(), std::make_move_iterator(older.begin()),
                 std::make_move_iterator(older.end()));
    chatHasOlder_ = r2.older;
    winRes_.firstLine = r2.firstLine;
    scrollFromBottom_ += added;
    dirty_ = true;
}

// ============================================================================
// Input handling
// ============================================================================

void App::handleTextFieldKey(const KeyEvent& ev, String& target, int maxLen, bool allowSpace) {
    for (size_t i = 0; i < ev.text.length(); ++i) {
        char c = ev.text.charAt(i);
        if (c == ' ' && !allowSpace) continue;
        if ((int)target.length() < maxLen) target += c;
    }
    if (ev.del && target.length() > 0) {
        int n = target.length() - 1;
        while (n > 0 && (((uint8_t)target.charAt(n)) & 0xC0) == 0x80) --n;
        target.remove(n);
    }
}

void App::handleKey(const KeyEvent& ev, uint32_t now) {
    switch (state_) {
        case State::BOOT:
            break;

        case State::SD_ERROR:
            if (ev.enter) {
                if (store_.mount()) {
                    store_.loadConfig(cfg_);
                    state_ = State::BOOT;
                    splashStart_ = now;
                }
            }
            break;

        case State::AP_HELP:
            if (ev.enter) {
                state_ = State::AP_SKIP;
            }
            break;

        case State::AP_SKIP:
            if (ev.enter) {
                flow_ = Flow::SETUP;
                openWifiList(Flow::SETUP);
            } else if (ev.back) {
                state_ = State::AP_HELP;
            }
            break;

        case State::WIFI_LIST: {
            int count = (int)netSsid_.size() + 1;
            if (ev.up && wifiSel_ > 0) --wifiSel_;
            if (ev.down && wifiSel_ < count - 1) ++wifiSel_;
            if (wifiSel_ < wifiScroll_) wifiScroll_ = wifiSel_;
            if (wifiSel_ >= wifiScroll_ + WIFI_ROWS) wifiScroll_ = wifiSel_ - WIFI_ROWS + 1;
            if (ev.enter) {
                if (wifiSel_ == 0) {
                    field_ = "";
                    state_ = State::WIFI_SSID;
                } else {
                    pendingSsid_ = netSsid_[wifiSel_ - 1];
                    field_ = "";
                    state_ = State::WIFI_PASS;
                }
            } else if (ev.back) {
                scanning_ = false;
                scanPending_ = false;
                WiFi.scanDelete();
                if (flow_ == Flow::SETTINGS) {
                    state_ = State::SETTINGS;
                } else {
                    startAP();
                    state_ = State::AP_HELP;
                }
            }
            break;
        }

        case State::WIFI_SSID:
            handleTextFieldKey(ev, field_, 64, true);
            if (ev.enter) {
                String s = field_;
                s.trim();
                if (s.length() > 0) {
                    pendingSsid_ = s;
                    field_ = "";
                    state_ = State::WIFI_PASS;
                }
            } else if (ev.back) {
                state_ = State::WIFI_LIST;
            }
            break;

        case State::WIFI_PASS:
            handleTextFieldKey(ev, field_, 63, true);
            if (ev.enter) {
                cfg_.wifiSsid = pendingSsid_;
                cfg_.wifiPass = field_;
                field_ = "";
                if (flow_ == Flow::SETUP) {
                    startConnect(Origin::SETUP_WIFI);
                } else {
                    store_.saveConfig(cfg_);
                    startConnect(Origin::SETTINGS);
                }
            } else if (ev.back) {
                // Back to the network list with the results we already have.
                field_ = "";
                state_ = State::WIFI_LIST;
                if (netSsid_.empty()) {
                    scanning_ = true;
                    scanPending_ = true;
                }
            }
            break;

        case State::API_KEY:
            handleTextFieldKey(ev, field_, 256, false);
            if (ev.enter) {
                String k = field_;
                k.trim();
                if (k.length() > 0) {
                    cfg_.apiKey = k;
                    field_ = "";
                    apiChecked_ = false;
                    apiCheckStartMs_ = now;
                    state_ = State::API_CHECK;
                }
            } else if (ev.back) {
                field_ = "";
                if (flow_ == Flow::SETUP) {
                    state_ = State::WIFI_LIST;
                    if (netSsid_.empty()) {
                        scanning_ = true;
                        scanPending_ = true;
                    }
                } else {
                    state_ = State::SETTINGS;
                }
            }
            break;

        case State::MODEL_SELECT:
            if (ev.up && modelSel_ > 0) --modelSel_;
            if (ev.down && modelSel_ < MODEL_COUNT - 1) ++modelSel_;
            if (ev.enter) {
                cfg_.model = MODELS[modelSel_].id;
                if (flow_ == Flow::SETUP) {
                    store_.saveConfig(cfg_);
                    if (WiFi.status() == WL_CONNECTED) {
                        reloadChats();
                        homeSel_ = -1;
                        homeScroll_ = 0;
                        state_ = State::HOME;
                    } else {
                        startConnect(Origin::SETUP);
                    }
                } else {
                    store_.saveConfig(cfg_);
                    state_ = State::SETTINGS;
                }
            } else if (ev.back) {
                if (flow_ == Flow::SETUP) {
                    field_ = cfg_.apiKey;
                    state_ = State::API_KEY;
                } else {
                    state_ = State::SETTINGS;
                }
            }
            break;

        case State::CONNECTING:
            break;

        case State::CONNECT_ERROR:
            if (ev.enter) {
                startConnect(origin_);
            } else if (ev.back) {
                if (origin_ == Origin::SETTINGS) {
                    state_ = State::SETTINGS;
                } else if (origin_ == Origin::SETUP_WIFI) {
                    flow_ = Flow::SETUP;
                    field_ = "";
                    state_ = State::WIFI_PASS;
                } else {
                    flow_ = Flow::SETUP;
                    startAP();
                    state_ = State::AP_HELP;
                }
            }
            break;

        case State::API_FAIL:
            if (ev.enter) {
                if (apiErrBad_) {
                    field_ = "";
                    state_ = State::API_KEY;
                } else {
                    apiChecked_ = false;
                    apiCheckStartMs_ = now;
                    state_ = State::API_CHECK;
                }
            } else if (ev.back) {
                field_ = "";
                state_ = State::API_KEY;
            }
            break;

        case State::HOME:
            if (ev.up && homeSel_ > -1) --homeSel_;
            if (ev.down && homeSel_ < (int)chats_.size() - 1) ++homeSel_;
            if (homeSel_ >= 0) {
                if (homeSel_ < homeScroll_) homeScroll_ = homeSel_;
                if (homeSel_ >= homeScroll_ + HOME_ROWS) homeScroll_ = homeSel_ - HOME_ROWS + 1;
            }
            if (ev.enter) {
                if (homeSel_ < 0) {
                    openNewChat();
                } else if (homeSel_ < (int)chats_.size()) {
                    openChat(chats_[homeSel_]);
                }
            } else if (ev.del && homeSel_ >= 0 && homeSel_ < (int)chats_.size()) {
                state_ = State::DELETE_CONFIRM;
            } else if (ev.tab) {
                settingsSel_ = 0;
                flow_ = Flow::SETTINGS;
                state_ = State::SETTINGS;
            }
            break;

        case State::CHAT:
            if (ev.text.length() > 0 && !streaming_) {
                if ((int)input_.length() < INPUT_MAX_LEN) {
                    input_ += ev.text;
                    if (input_.length() > INPUT_MAX_LEN) input_.remove(INPUT_MAX_LEN);
                }
            }
            if (ev.del && input_.length() > 0 && !streaming_) {
                int n = input_.length() - 1;
                while (n > 0 && (((uint8_t)input_.charAt(n)) & 0xC0) == 0x80) --n;
                input_.remove(n);
            }
            if (ev.up) {
                int maxS = maxChatScroll();
                if (scrollFromBottom_ >= maxS) {
                    if (chatHasOlder_ && uiBytes_ < CHAT_UI_MAX_BYTES) {
                        loadOlder();
                    }
                } else {
                    scrollFromBottom_ += BUBBLE_FONT_H;
                    if (scrollFromBottom_ > maxS) scrollFromBottom_ = maxS;
                }
            }
            if (ev.down) {
                scrollFromBottom_ -= BUBBLE_FONT_H;
                if (scrollFromBottom_ < 0) scrollFromBottom_ = 0;
            }
            if (ev.enter) {
                sendMessage();
            }
            if (ev.back) {
                if (streaming_) {
                    cancelStreamAndLeave();
                } else {
                    leaveChat();
                }
            }
            break;

        case State::SETTINGS:
            if (ev.up && settingsSel_ > 0) --settingsSel_;
            if (ev.down && settingsSel_ < 4) ++settingsSel_;
            if (ev.enter) {
                if (settingsSel_ == 0) {
                    modelSel_ = modelIndex(cfg_.model);
                    flow_ = Flow::SETTINGS;
                    state_ = State::MODEL_SELECT;
                } else if (settingsSel_ == 1) {
                    openWifiList(Flow::SETTINGS);
                } else if (settingsSel_ == 2) {
                    field_ = cfg_.apiKey;
                    flow_ = Flow::SETTINGS;
                    state_ = State::API_KEY;
                } else if (settingsSel_ == 3) {
                    state_ = State::RESET_CONFIRM;
                } else {
                    state_ = State::CREDITS;
                }
            } else if (ev.back) {
                reloadChats();
                homeSel_ = -1;
                state_ = State::HOME;
            }
            break;

        case State::RESET_CONFIRM:
            if (ev.enter) {
                cfg_ = LlmConfig();
                cfg_.model = defaultModel();
                store_.saveConfig(cfg_);
                WiFi.disconnect(true, true);
                WiFi.mode(WIFI_STA);
                settingsSel_ = 0;
                flow_ = Flow::SETUP;
                origin_ = Origin::SETUP;
                startAP();
                state_ = State::AP_HELP;
            } else if (ev.back) {
                state_ = State::SETTINGS;
            }
            break;

        case State::CREDITS:
            if (ev.back) {
                state_ = State::SETTINGS;
            }
            break;

        case State::DELETE_CONFIRM:
            if (ev.enter) {
                deletedTitle_ = "";
                if (homeSel_ >= 0 && homeSel_ < (int)chats_.size()) {
                    deletedTitle_ = chats_[homeSel_].title;
                    store_.deleteChat(chats_[homeSel_].id);
                }
                reloadChats();
                deleteDoneMs_ = now;
                state_ = State::DELETE_DONE;
            } else if (ev.back) {
                state_ = State::HOME;
            }
            break;
    }
}

// ============================================================================
// Chat layout
// ============================================================================

void App::layoutMessage(UiMessage& m, int maxW) {
    m.lines.clear();
    m.widths.clear();
    const char* s = m.content.c_str();
    int len = (int)m.content.length();
    int pos = 0, start = 0, w = 0;
    while (pos < len) {
        uint32_t cp = 0;
        int k = Display::utf8Next(s + pos, cp);
        if (cp == '\n') {
            m.lines.push_back(mkLine(start, pos - start));
            m.widths.push_back((uint16_t)w);
            pos += k;
            start = pos;
            w = 0;
            continue;
        }
        if (cp == '\r') {
            pos += k;
            if (start == pos - k) start = pos;
            continue;
        }
        int cw = disp_.advance(font_chat, cp);
        if (w + cw > maxW && pos > start) {
            m.lines.push_back(mkLine(start, pos - start));
            m.widths.push_back((uint16_t)w);
            start = pos;
            w = 0;
        }
        w += cw;
        pos += k;
    }
    if (start < len) {
        m.lines.push_back(mkLine(start, len - start));
        m.widths.push_back((uint16_t)w);
    }
    m.layoutDirty = false;
}

int App::blockHeight(const UiMessage& m) const {
    int n = (int)m.lines.size();
    if (n < 1) n = 1;
    return n * BUBBLE_FONT_H + 2 * BUBBLE_PAD_Y + 2 + 12 + BUBBLE_GAP;
}

int App::totalContentHeight() {
    int total = 0;
    for (auto& m : msgs_) {
        if (m.layoutDirty) layoutMessage(m, BUBBLE_TEXT_MAX_W);
        total += blockHeight(m);
    }
    return total;
}

int App::maxChatScroll() {
    int maxS = totalContentHeight() - CHAT_VIEW_H;
    return maxS > 0 ? maxS : 0;
}

// ============================================================================
// Rendering
// ============================================================================

void App::render(uint32_t now) {
    switch (state_) {
        case State::BOOT: renderSplash(now); break;
        case State::SD_ERROR: renderSdError(); break;
        case State::AP_HELP: renderApHelp(); break;
        case State::AP_SKIP: renderApSkip(); break;
        case State::WIFI_LIST: renderWifiList(now); break;
        case State::WIFI_SSID: renderWifiSsid(); break;
        case State::WIFI_PASS: renderWifiPass(); break;
        case State::API_KEY: renderApiKey(); break;
        case State::API_CHECK: renderApiCheck(now); break;
        case State::API_OK: renderApiOk(); break;
        case State::API_FAIL: renderApiFail(); break;
        case State::MODEL_SELECT: renderModelSelect(); break;
        case State::CONNECTING: renderConnecting(now); break;
        case State::WIFI_OK: renderWifiOk(); break;
        case State::CONNECT_ERROR: renderConnectError(); break;
        case State::HOME: renderHome(now); break;
        case State::CHAT: renderChat(now); break;
        case State::SETTINGS: renderSettings(); break;
        case State::RESET_CONFIRM: renderResetConfirm(); break;
        case State::CREDITS: renderCredits(); break;
        case State::DELETE_CONFIRM: renderDeleteConfirm(); break;
        case State::DELETE_DONE: renderDeleteDone(); break;
    }
}

void App::textCenter(int y, const String& s, const Font& f, uint16_t color) {
    int w = disp_.textWidth(s.c_str(), f);
    int x = (SCREEN_W - w) / 2;
    if (x < 0) x = 0;
    disp_.drawTextEllipsis(x, y, SCREEN_W - 2 * x, s.c_str(), f, color);
}

// Centered pair of key chips: green for enter, red for del.
void App::drawKeyChips(int y, const char* enterText, const char* delText) {
    const int pad = 8;
    const int gap = 8;
    const int chipH = 24;
    int wa = disp_.textWidth(enterText, font_body);
    int wb = disp_.textWidth(delText, font_body);
    int x = (SCREEN_W - (wa + wb + 2 * pad + gap)) / 2;
    disp_.fillRoundRect(x, y, wa + 2 * pad, chipH, 8, C_GREEN);
    disp_.drawText(x + pad, y + 5, enterText, font_body, C_DARK);
    int x2 = x + wa + 2 * pad + gap;
    disp_.fillRoundRect(x2, y, wb + 2 * pad, chipH, 8, C_RED);
    disp_.drawText(x2 + pad, y + 5, delText, font_body, C_DARK);
}

void App::drawValueRight(int xRight, int y, int maxW, const String& s, const Font& f,
                         uint16_t color) {
    int w = disp_.textWidth(s.c_str(), f);
    if (w <= maxW) {
        disp_.drawText(xRight - w, y, s.c_str(), f, color);
    } else {
        disp_.drawTextEllipsis(xRight - maxW, y, maxW, s.c_str(), f, color);
    }
}

void App::drawBar(int x, int y, int w, int h, float frac) {
    disp_.fillRoundRect(x, y, w, h, h / 2, C_PANEL);
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    int fw = (int)(w * frac + 0.5f);
    if (fw < h) fw = h;
    if (fw > w) fw = w;
    disp_.fillRoundRect(x, y, fw, h, h / 2, C_ORANGE);
}

void App::drawStatusBar(const char* tail) {
    disp_.fillRect(0, 0, SCREEN_W, 17, C_PANEL);

    bool conn = WiFi.status() == WL_CONNECTED;
    uint16_t wc = conn ? C_GREEN : C_MUTED;
    for (int i = 0; i < 3; ++i) {
        int h = 4 + i * 3;
        disp_.fillRoundRect(6 + i * 4, 14 - h, 3, h, 1, wc);
    }

    disp_.drawText(24, 1, "LLM", font_label, C_TEXT);
    int lw = disp_.textWidth("LLM", font_label);
    disp_.drawText(24 + lw, 1, "5", font_label, C_ORANGE);
    if (tail && tail[0]) {
        disp_.drawText(24 + lw + disp_.textWidth("5", font_label), 1, tail, font_label, C_TEXT);
    }

    int32_t bat = M5Cardputer.Power.getBatteryLevel();
    if (bat < 0) bat = 0;
    if (bat > 100) bat = 100;
    String pct = String((int)bat) + "%";
    disp_.drawTextRight(198, 1, pct.c_str(), font_small, C_MUTED);

    disp_.fillRoundRect(204, 3, 26, 11, 2, C_MUTED);
    disp_.fillRect(206, 5, 22, 7, C_PANEL);
    int fw = (int)(22 * bat / 100);
    if (fw > 0) disp_.fillRect(206, 5, fw, 7, bat < 20 ? C_ORANGE : C_GREEN);
    disp_.fillRect(230, 6, 2, 5, C_MUTED);
}

void App::drawProgressDots(int step) {
    for (int i = 0; i < 3; ++i) {
        int cx = 180 + i * 10;
        int cy = 12;
        disp_.fillCircle(cx, cy, 3, (i == step - 1) ? C_ORANGE : C_BUBBLE);
    }
}

void App::drawSetupHeader(int step, const char* title) {
    disp_.drawText(8, 5, title, font_label, C_TEXT);
    String s = String(step) + "/3";
    disp_.drawTextRight(232, 5, s.c_str(), font_label, C_ORANGE);
    disp_.fillRect(8, 24, 224, 1, C_PANEL);
    drawProgressDots(step);
}

void App::drawPlainHeader(const char* title) {
    disp_.drawText(8, 19, title, font_label, C_TEXT);
    disp_.fillRect(8, 36, 224, 1, C_PANEL);
}

void App::drawSignal(int x, int y, int32_t rssi) {
    int level = rssi >= -60 ? 4 : rssi >= -70 ? 3 : rssi >= -80 ? 2 : 1;
    for (int i = 0; i < 4; ++i) {
        int h = 3 + i * 2;
        uint16_t c = (i < level) ? (level >= 3 ? C_GREEN : C_ORANGE) : C_BUBBLE;
        disp_.fillRoundRect(x + i * 4, y + 10 - h, 3, h, 1, c);
    }
}

void App::renderSplash(uint32_t now) {
    disp_.clear(C_BG);

    // Full LLM5 logo bitmap (balloon + wordmark + tagline)
    drawIndexedRle(disp_, LOGO_PAL, LOGO_RLE, (SCREEN_W - LOGO_W) / 2, 18, LOGO_W);

    // Loader: fills left to right once in 2 s
    float frac = (float)(now - splashStart_) / 2000.0f;
    if (frac > 1.0f) frac = 1.0f;
    drawBar(40, 106, 160, 6, frac);
}

void App::renderSdError() {
    disp_.clear(C_BG);
    textCenter(22, "SD card not found", font_big, C_ORANGE);
    textCenter(56, "The microSD card must be inserted", font_body, C_TEXT);
    textCenter(72, "and formatted as FAT32.", font_body, C_TEXT);
    textCenter(106, "insert the card, then press enter", font_body, C_MUTED);
}

void App::renderApHelp() {
    disp_.clear(C_BG);

    // Small favicon balloon + title
    drawIndexedRle(disp_, FAV_PAL, FAV_RLE, 9, 4, FAV_W);
    disp_.drawText(35, 6, "LLM5 Setup", font_label, C_TEXT);

    disp_.drawText(10, 30, "Join this Wi-Fi from phone/computer:", font_body, C_MUTED);
    disp_.fillRoundRect(8, 47, 224, 26, 8, C_PANEL);
    disp_.drawText(16, 51, AP_SSID, font_title, C_ORANGE);

    // "open" badge with Wi-Fi icon
    disp_.fillRoundRect(170, 50, 55, 19, 6, C_BUBBLE);
    drawWifiIcon(disp_, 182, 63, C_MUTED, (int)((millis() % 1200) / 300), C_ORANGE);
    disp_.drawText(193, 51, "open", font_body, C_MUTED);

    if (webCheck_ == 3) {
        // The web form is being checked: join Wi-Fi, then test the API key
        disp_.drawText(10, 80, "Checking network and API key:", font_body, C_MUTED);
        disp_.fillRoundRect(8, 98, 224, 25, 8, C_PANEL);
        int dots = (int)((millis() / 300) % 4);
        String s = "checking";
        for (int i = 0; i < dots; ++i) s += ".";
        int sw = disp_.textWidth(s.c_str(), font_title);
        disp_.drawText((SCREEN_W - sw) / 2, 101, s.c_str(), font_title, C_ORANGE);
    } else if (webCheck_ == 2) {
        disp_.drawText(10, 80, "Web setup failed, check the page.", font_body, C_MUTED);
        disp_.fillRoundRect(8, 98, 224, 25, 8, C_PANEL);
        const char* msg = "not connected";
        int ew = disp_.textWidth(msg, font_title);
        disp_.drawText((SCREEN_W - ew) / 2, 101, msg, font_title, C_RED);
    } else {
        disp_.drawText(10, 80, "Open this address for easy setup:", font_body, C_MUTED);
        disp_.fillRoundRect(8, 98, 224, 25, 8, C_PANEL);
        String url = "http://192.168.4.1";
        int uw = disp_.textWidth(url.c_str(), font_title);
        disp_.drawText((SCREEN_W - uw) / 2, 101, url.c_str(), font_title, C_GREEN);
    }
}

void App::renderApSkip() {
    disp_.clear(C_BG);
    textCenter(14, "Skip device setup?", font_big, C_ORANGE);
    textCenter(48, "You will type your API key", font_label, C_TEXT);
    textCenter(66, "on the Cardputer.", font_label, C_TEXT);

    drawKeyChips(96, "enter: continue", "del: back");
}

void App::renderWifiList(uint32_t now) {
    disp_.clear(C_BG);
    bool inSetup = flow_ == Flow::SETUP;
    if (inSetup) {
        drawSetupHeader(1, "Choose your network");
    } else {
        drawStatusBar(" Wi-Fi");
    }

    if (scanning_ && netSsid_.empty()) {
        int dots = (int)((now / 300) % 4);
        String s = "scanning for networks";
        for (int i = 0; i < dots; ++i) s += ".";
        textCenter(72, s, font_body, C_TEXT);
        return;
    }

    int total = (int)netSsid_.size() + 1;
    if (total > 1 + 64) total = 1 + 64;
    int top = inSetup ? 28 : 22;
    int pitch = 16;
    for (int r = 0; r < WIFI_ROWS; ++r) {
        int idx = wifiScroll_ + r;
        if (idx >= total) break;
        int y = top + r * pitch;
        bool sel = idx == wifiSel_;
        if (sel) {
            disp_.fillRoundRect(5, y - 1, 230, 15, 5, C_PANEL);
            disp_.fillRect(6, y + 2, 2, 9, C_ORANGE);
        }
        if (idx == 0) {
            disp_.drawTextEllipsis(13, y, 200, "enter manually (type SSID)", font_body,
                                   sel ? C_ORANGE : C_TEXT);
        } else {
            int wi = idx - 1;
            disp_.drawTextEllipsis(13, y, 194, netSsid_[wi].c_str(), font_body,
                                   sel ? C_ORANGE : C_TEXT);
            drawSignal(214, y, netRssi_[wi]);
        }
    }

    if (scanning_) {
        disp_.drawTextRight(232, inSetup ? 116 : 119, "scanning...", font_body, C_MUTED);
    } else {
        textCenter(inSetup ? 116 : 119, "↑↓ select · enter open · del: back", font_body, C_MUTED);
    }
}

void App::renderWifiSsid() {
    disp_.clear(C_BG);
    bool inSetup = flow_ == Flow::SETUP;
    if (inSetup) {
        drawSetupHeader(1, "Enter network name");
    } else {
        drawStatusBar(" Wi-Fi");
    }
    int yBox = inSetup ? 52 : 50;
    int textY = inSetup ? 64 : 62;
    disp_.drawText(10, inSetup ? 32 : 28, "Wi-Fi network name (SSID)", font_body, C_MUTED);
    disp_.fillRoundRect(8, yBox, 224, 36, 9, C_PANEL);
    if (field_.length() == 0) {
        disp_.drawText(16, textY, "type the network name", font_body, C_MUTED);
    } else {
        disp_.drawTextEllipsis(16, textY, 206, field_.c_str(), font_body, C_TEXT);
    }
    int cx = 16 + disp_.textWidth(field_.c_str(), font_body);
    if (cx > 222) cx = 222;
    disp_.fillRect(cx + 1, textY - 1, 2, 13, C_GREEN);
    textCenter(116, "enter: next · del: back", font_body, C_MUTED);
}

void App::renderWifiPass() {
    disp_.clear(C_BG);
    bool inSetup = flow_ == Flow::SETUP;
    if (inSetup) {
        drawSetupHeader(1, "Enter Wi-Fi password");
    } else {
        drawStatusBar(" Wi-Fi");
    }
    int yBox = inSetup ? 52 : 50;
    int textY = inSetup ? 64 : 62;
    disp_.drawTextEllipsis(10, inSetup ? 32 : 28, 222, pendingSsid_.c_str(), font_body, C_MUTED);
    disp_.fillRoundRect(8, yBox, 224, 36, 9, C_PANEL);

    if (field_.length() == 0) {
        disp_.drawText(16, textY, "password (optional)", font_body, C_MUTED);
    } else {
        disp_.drawTextEllipsis(16, textY, 206, field_.c_str(), font_body, C_TEXT);
    }
    int cx = 16 + disp_.textWidth(field_.c_str(), font_body);
    if (cx > 222) cx = 222;
    disp_.fillRect(cx + 1, textY - 1, 2, 13, C_GREEN);
    textCenter(116, "enter: connect · del: back", font_body, C_MUTED);
}

void App::renderApiKey() {
    disp_.clear(C_BG);
    bool inSetup = flow_ == Flow::SETUP;
    if (inSetup) {
        drawSetupHeader(2, "Enter FreeAi Api key");
    } else {
        drawStatusBar(" API key");
    }
    int yBox = inSetup ? 52 : 50;
    int textY = inSetup ? 64 : 62;
    disp_.drawText(10, inSetup ? 32 : 28, "FreeAi.com Api Key", font_body, C_MUTED);
    disp_.fillRoundRect(8, yBox, 224, 36, 9, C_PANEL);

    if (field_.length() == 0) {
        disp_.drawText(16, textY, "fai_...", font_body, C_MUTED);
    } else {
        disp_.drawTextEllipsis(16, textY, 206, field_.c_str(), font_body, C_TEXT);
    }
    int cx = 16 + disp_.textWidth(field_.c_str(), font_body);
    if (cx > 222) cx = 222;
    disp_.fillRect(cx + 1, textY - 1, 2, 13, C_GREEN);

    textCenter(116, "enter: check · del: back", font_body, C_MUTED);
}

void App::renderModelSelect() {
    disp_.clear(C_BG);
    bool inSetup = flow_ == Flow::SETUP;
    if (inSetup) {
        drawSetupHeader(3, "Choose your model");
        for (int i = 0; i < MODEL_COUNT; ++i) {
            bool sel = i == modelSel_;
            int y = 26 + i * 30;
            disp_.fillRoundRect(8, y, 224, 28, 8, sel ? C_BUBBLE : C_PANEL);
            if (sel) disp_.fillRect(10, y + 6, 3, 16, C_ORANGE);
            disp_.drawText(20, y + 1, MODELS[i].name, font_bold, sel ? C_ORANGE : C_TEXT);
            disp_.drawTextEllipsis(20, y + 13, 204, MODELS[i].desc, font_body, C_MUTED);
        }
        textCenter(119, "↑↓ select · enter: save · del: back", font_body, C_MUTED);
        return;
    }

    // Settings page: same cards as setup, under the status bar
    drawStatusBar(" Model");
    for (int i = 0; i < MODEL_COUNT; ++i) {
        bool sel = i == modelSel_;
        int y = 21 + i * 33;
        disp_.fillRoundRect(8, y, 224, 31, 8, sel ? C_BUBBLE : C_PANEL);
        if (sel) disp_.fillRect(10, y + 7, 3, 17, C_ORANGE);
        disp_.drawText(20, y + 2, MODELS[i].name, font_title, sel ? C_ORANGE : C_TEXT);
        disp_.drawTextEllipsis(20, y + 16, 204, MODELS[i].desc, font_body, C_MUTED);
    }
    textCenter(120, "↑↓ select · enter: save · del: back", font_body, C_MUTED);
}

void App::renderConnecting(uint32_t now) {
    disp_.clear(C_BG);
    // "connecting" blinks orange while the link is being made
    if (((millis() / 450) % 2) == 0) textCenter(18, "connecting", font_big, C_ORANGE);
    textCenter(50, cfg_.wifiSsid, font_title, C_MUTED);
    float frac = 0.08f + 0.92f * (float)(now % 1500) / 1500.0f;
    drawBar(50, 78, 140, 5, frac);
    textCenter(94, "this may take a few seconds", font_label, C_MUTED);
}

void App::renderWifiOk() {
    disp_.clear(C_BG);
    textCenter(28, origin_ == Origin::SETUP ? "setup complete" : "connected to", font_big, C_GREEN);
    textCenter(62, cfg_.wifiSsid, font_title, C_MUTED);
}

void App::renderConnectError() {
    disp_.clear(C_BG);
    textCenter(10, "connection failed", font_big, C_RED);
    textCenter(40, cfg_.wifiSsid, font_title, C_TEXT);
    textCenter(64, connectError_, font_label, C_MUTED);
    drawKeyChips(98, "enter: retry", "del: back");
}

void App::renderApiCheck(uint32_t now) {
    disp_.clear(C_BG);
    // "checking API key" blinks orange while the request runs
    if (((millis() / 450) % 2) == 0) textCenter(18, "checking API key", font_big, C_ORANGE);
    textCenter(50, "FreeAi.com", font_title, C_MUTED);
    float frac = 0.08f + 0.92f * (float)(now % 1200) / 1200.0f;
    drawBar(50, 78, 140, 5, frac);
    textCenter(94, "this takes a moment", font_label, C_MUTED);
}

void App::renderApiFail() {
    disp_.clear(C_BG);
    textCenter(10, apiErrBad_ ? "API key rejected" : "check failed", font_big, C_RED);
    textCenter(40, maskedKey(), font_title, C_TEXT);
    textCenter(64, apiErrBad_ ? "check the key at FreeAi.com" : apiErrMsg_, font_label, C_MUTED);
    drawKeyChips(98, apiErrBad_ ? "enter: edit key" : "enter: retry", "del: back");
}

void App::renderApiOk() {
    disp_.clear(C_BG);
    textCenter(28, "API key accepted", font_big, C_GREEN);
    textCenter(62, "endpoint reached", font_label, C_MUTED);
}

void App::renderHome(uint32_t now) {
    disp_.clear(C_BG);
    drawStatusBar();

    // New chat button with the current model on the right
    disp_.fillRoundRect(8, 20, 224, 25, 8, C_ORANGE);
    disp_.drawText(16, 24, "> new chat", font_title, C_DARK);
    String modelLabel = String("model: ") + MODELS[modelIndex(cfg_.model)].name;
    disp_.drawTextRight(224, 26, modelLabel.c_str(), font_bold, C_DARK);

    disp_.drawText(10, 47, "recent chats", font_label, C_MUTED);

    if (chats_.empty()) {
        textCenter(84, "no chats yet", font_body, C_MUTED);
    } else {
        uint32_t nowT = nowEpoch();
        int top = 64;
        int pitch = 18;
        for (int r = 0; r < HOME_ROWS; ++r) {
            int idx = homeScroll_ + r;
            if (idx >= (int)chats_.size()) break;
            const ChatMeta& m = chats_[idx];
            int y = top + r * pitch;
            bool sel = idx == homeSel_;
            if (sel) {
                disp_.fillRoundRect(6, y - 2, 228, 18, 5, C_PANEL);
                disp_.fillRect(7, y + 2, 2, 13, C_ORANGE);
            }
            disp_.drawTextEllipsis(14, y, 160, m.title.c_str(), font_chat,
                                   sel ? C_ORANGE : C_TEXT);
            String when = fmtChatTime(m.updated, nowT);
            disp_.drawTextRight(231, y + 3, when.c_str(), font_small, C_MUTED);
        }
    }

    // Bottom bar
    disp_.fillRect(0, 120, SCREEN_W, 15, C_PANEL);
    const char* hint = homeSel_ >= 0 ? "↑↓ · enter open · del: delete"
                                      : "↑↓ · enter: new chat";
    disp_.drawText(6, 122, hint, font_small, C_MUTED);
    int wA = disp_.textWidth("settings", font_small);
    disp_.drawTextRight(234, 122, "settings", font_small, C_ORANGE);
    String tabHint = "tab ";
    disp_.drawText(234 - wA - disp_.textWidth(tabHint.c_str(), font_small), 122, tabHint.c_str(),
                   font_small, C_MUTED);
}

void App::renderChat(uint32_t now) {
    disp_.clear(C_BG);
    (void)now;

    // Layout + total height
    int total = 0;
    for (auto& m : msgs_) {
        if (m.layoutDirty) layoutMessage(m, BUBBLE_TEXT_MAX_W);
        total += blockHeight(m);
    }
    int maxS = total - CHAT_VIEW_H;
    if (maxS < 0) maxS = 0;
    if (scrollFromBottom_ > maxS) scrollFromBottom_ = maxS;
    if (scrollFromBottom_ < 0) scrollFromBottom_ = 0;

    // Bubbles (clipped to view)
    disp_.setClip(0, CHAT_VIEW_TOP, 236, CHAT_VIEW_H);
    int y = CHAT_VIEW_BOTTOM - total + scrollFromBottom_;
    bool blinkOn = ((millis() / 500) % 2) == 0;

    for (auto& m : msgs_) {
        int n = (int)m.lines.size();
        if (n < 1) n = 1;
        int bubbleH = n * BUBBLE_FONT_H + 2 * BUBBLE_PAD_Y;
        int bh = blockHeight(m);

        if (y + bh >= CHAT_VIEW_TOP && y < CHAT_VIEW_BOTTOM) {
            int maxLineW = 0;
            for (uint16_t w : m.widths) {
                if (w > maxLineW) maxLineW = w;
            }
            int bubbleW = maxLineW + 2 * BUBBLE_PAD_X;
            const char* thinking = "thinking";
            int thinkW = disp_.textWidth("thinking...", font_chat);
            bool isThinking = m.streaming && m.content.length() == 0;
            if (isThinking) bubbleW = thinkW + 2 * BUBBLE_PAD_X;
            if (bubbleW < 28) bubbleW = 28;
            if (bubbleW > 204) bubbleW = 204;

            int bx;
            uint16_t bg;
            uint16_t tc;
            if (m.user) {
                bx = 234 - bubbleW;
                bg = C_ORANGE;
                tc = C_DARK;
            } else {
                bx = 6;
                bg = C_BUBBLE;
                tc = m.isError ? C_ORANGE : C_TEXT;
            }
            disp_.fillRoundRect(bx, y, bubbleW, bubbleH, 8, bg);

            const char* base = m.content.c_str();
            for (int i = 0; i < (int)m.lines.size(); ++i) {
                const TextLine& ln = m.lines[i];
                disp_.drawTextN(bx + BUBBLE_PAD_X, y + BUBBLE_PAD_Y + i * BUBBLE_FONT_H,
                                base + ln.start, (int)ln.len, font_chat, tc);
            }

            if (isThinking) {
                // "thinking" followed by 1-3 dots that step in turn
                disp_.drawText(bx + BUBBLE_PAD_X, y + BUBBLE_PAD_Y, thinking, font_chat, C_MUTED);
                int tw = disp_.textWidth(thinking, font_chat);
                int dots = (int)((millis() / 400) % 3) + 1;
                for (int d = 0; d < dots; ++d) {
                    disp_.drawText(bx + BUBBLE_PAD_X + tw + d * disp_.textWidth(".", font_chat),
                                   y + BUBBLE_PAD_Y, ".", font_chat, C_ORANGE);
                }
            }

            // Blinking streaming cursor at the end of the last line
            if (m.streaming && blinkOn && !isThinking) {
                int lastW = 0;
                if (!m.lines.empty() && m.lines.back().len > 0) {
                    lastW = disp_.textWidthN(base + m.lines.back().start, (int)m.lines.back().len,
                                             font_chat);
                }
                int cx = bx + BUBBLE_PAD_X + lastW + 1;
                int cy = y + BUBBLE_PAD_Y + (n - 1) * BUBBLE_FONT_H + 2;
                if (cx > bx + bubbleW - 3) cx = bx + bubbleW - 3;
                disp_.fillRect(cx, cy, 2, 13, C_ORANGE);
            }

            // Timestamp
            String ts = fmtHm(m.ts);
            int tsY = y + bubbleH + 2;
            if (m.user) {
                disp_.drawTextRight(bx + bubbleW, tsY, ts.c_str(), font_small, C_MUTED);
            } else {
                disp_.drawText(bx, tsY, ts.c_str(), font_small, C_MUTED);
            }
        }
        y += bh;
    }
    disp_.resetClip();

    // Scroll bar
    if (total > CHAT_VIEW_H) {
        int trackX = 236;
        disp_.fillRect(trackX, CHAT_VIEW_TOP, 2, CHAT_VIEW_H, C_PANEL);
        int thumbH = CHAT_VIEW_H * CHAT_VIEW_H / total;
        if (thumbH < 12) thumbH = 12;
        int offsetFromTop = maxS - scrollFromBottom_;
        int thumbY = CHAT_VIEW_TOP + (CHAT_VIEW_H - thumbH) * offsetFromTop / maxS;
        disp_.fillRoundRect(trackX, thumbY, 2, thumbH, 1, C_MUTED);
    }

    // Input panel
    disp_.fillRect(0, CHAT_VIEW_BOTTOM, SCREEN_W, SCREEN_H - CHAT_VIEW_BOTTOM, C_PANEL);
    disp_.fillRect(0, CHAT_VIEW_BOTTOM, SCREEN_W, 1, C_BUBBLE);

    // Single-line input in the larger chat font; long text shows its last part.
    const int inputY = 100;
    if (input_.length() == 0) {
        disp_.fillRect(8, inputY + 2, 2, 14, C_GREEN);
        disp_.drawText(13, inputY, "type a message...", font_chat, C_MUTED);
    } else {
        const char* s = input_.c_str();
        int len = (int)input_.length();
        const int maxW = 194;
        int start = len, w = 0;
        while (start > 0) {
            int j = start - 1;
            while (j > 0 && (((uint8_t)s[j]) & 0xC0) == 0x80) --j;
            uint32_t cp = 0;
            Display::utf8Next(s + j, cp);
            int cw = disp_.advance(font_chat, cp);
            if (w + cw > maxW && start < len) break;
            w += cw;
            start = j;
        }
        disp_.drawTextN(8, inputY, s + start, len - start, font_chat, C_TEXT);
        int cx = 8 + w + 1;
        if (cx > 202) cx = 202;
        disp_.fillRect(cx, inputY + 2, 2, 14, C_GREEN);
    }

    // Key hints (scroll / exit / send)
    const char* hint = streaming_ ? "fn + ↑↓ scroll · del: stop"
                                  : "fn + ↑↓ scroll · del: exit · enter: send";
    disp_.drawText(8, 121, hint, font_small, C_MUTED);

    // Send button
    if (streaming_) {
        disp_.fillRoundRect(208, 103, 24, 24, 7, C_BUBBLE);
        disp_.fillRoundRect(215, 110, 10, 10, 2, C_MUTED);
    } else {
        disp_.fillRoundRect(208, 103, 24, 24, 7, C_ORANGE);
        disp_.fillTriangle(216, 109, 216, 121, 226, 115, C_DARK);
    }
}

void App::renderSettings() {
    disp_.clear(C_BG);
    drawStatusBar(" Settings");

    String rowsLabel[5] = {"Model", "Wi-Fi", "API key", "Reset setup", "Credits"};
    String rowsValue[5];
    rowsValue[0] = MODELS[modelIndex(cfg_.model)].name;
    rowsValue[1] = cfg_.wifiSsid.length() ? cfg_.wifiSsid : String("-");
    rowsValue[2] = cfg_.apiKey.length() ? maskedKey() : String("-");
    rowsValue[3] = "";
    rowsValue[4] = "";

    for (int i = 0; i < 5; ++i) {
        int y = 19 + i * 19;
        bool sel = i == settingsSel_;
        if (sel) {
            disp_.fillRoundRect(6, y, 228, 19, 6, C_PANEL);
            disp_.fillRect(8, y + 3, 3, 13, C_ORANGE);
        }
        uint16_t lc = sel ? C_ORANGE : (i == 3 ? C_RED : C_TEXT);
        disp_.drawText(16, y + 1, rowsLabel[i].c_str(), font_title, lc);
        drawValueRight(228, y + 1, 118, rowsValue[i], font_title, C_MUTED);
    }

    // Wi-Fi status line
    disp_.fillRect(0, 120, SCREEN_W, 15, C_PANEL);
    if (WiFi.status() == WL_CONNECTED) {
        disp_.fillCircle(8, 127, 2, C_GREEN);
        String ip = WiFi.localIP().toString();
        disp_.drawText(14, 120, "connected · ", font_body, C_MUTED);
        int w1 = disp_.textWidth("connected · ", font_body);
        disp_.drawText(14 + w1, 120, ip.c_str(), font_body, C_GREEN);
    } else {
        disp_.fillCircle(8, 127, 2, C_ORANGE);
        disp_.drawText(14, 120, "not connected", font_body, C_ORANGE);
    }
    disp_.drawTextRight(234, 120, "del: back", font_body, C_MUTED);
}

void App::renderResetConfirm() {
    disp_.clear(C_BG);
    textCenter(14, "Reset setup?", font_big, C_ORANGE);
    textCenter(48, "Wi-Fi, API key and model", font_label, C_TEXT);
    textCenter(66, "will be erased.", font_label, C_TEXT);

    drawKeyChips(96, "enter: reset", "del: back");
}

void App::renderCredits() {
    disp_.clear(C_BG);
    drawStatusBar(" Credits");

    // Studio name: "Red" is red, the rest is white
    const char* a = "Dead ";
    const char* b = "Red";
    const char* c = " Pixel Studio";
    int wa = disp_.textWidth(a, font_title);
    int wb = disp_.textWidth(b, font_title);
    int wc = disp_.textWidth(c, font_title);
    int x = (SCREEN_W - (wa + wb + wc)) / 2;
    int y = 32;
    disp_.drawText(x, y, a, font_title, C_TEXT);
    disp_.drawText(x + wa, y, b, font_title, C_RED);
    disp_.drawText(x + wa + wb, y, c, font_title, C_TEXT);

    textCenter(58, "deadredpixelstudio.com", font_label, C_TEXT);
    textCenter(76, "github.com/thedeadlypixel/LLM5", font_label, C_MUTED);

    // Footer chip: del to go back
    const char* back = "del: back";
    int pad = 8;
    int bw = disp_.textWidth(back, font_body);
    int bx = (SCREEN_W - (bw + 2 * pad)) / 2;
    disp_.fillRoundRect(bx, 100, bw + 2 * pad, 24, 8, C_RED);
    disp_.drawText(bx + pad, 105, back, font_body, C_DARK);
}

void App::renderDeleteConfirm() {
    disp_.clear(C_BG);
    textCenter(14, "Delete chat?", font_big, C_RED);
    String title = (homeSel_ >= 0 && homeSel_ < (int)chats_.size()) ? chats_[homeSel_].title : String("");
    if (title.length() > 0) title = "(" + title + ")";
    textCenter(48, title, font_label, C_TEXT);
    textCenter(66, "This chat will be erased.", font_label, C_TEXT);

    drawKeyChips(96, "enter: delete", "del: back");
}

void App::renderDeleteDone() {
    disp_.clear(C_BG);
    textCenter(14, "Chat deleted", font_big, C_GREEN);
    String title = deletedTitle_.length() > 0 ? "(" + deletedTitle_ + ")" : String("");
    textCenter(48, title, font_label, C_TEXT);
}

}  // namespace llm5
