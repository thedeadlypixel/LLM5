// LLM5 - application state machine and all screens
#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <vector>

#include "core/config.h"
#include "core/store.h"
#include "input.h"
#include "net/freeai.h"
#include "ui/display.h"

namespace llm5 {

class App {
public:
    void begin();
    void update();

private:
    enum class State : uint8_t {
        BOOT,
        SD_ERROR,
        AP_HELP,
        AP_SKIP,
        WIFI_LIST,
        WIFI_SSID,
        WIFI_PASS,
        API_KEY,
        API_CHECK,
        API_OK,
        API_FAIL,
        MODEL_SELECT,
        CONNECTING,
        WIFI_OK,
        CONNECT_ERROR,
        HOME,
        CHAT,
        SETTINGS,
        RESET_CONFIRM,
        CREDITS,
        DELETE_CONFIRM,
        DELETE_DONE,
    };
    enum class Flow : uint8_t { SETUP, SETTINGS };
    enum class Origin : uint8_t { BOOT, SETUP, SETUP_WIFI, SETTINGS };

    // Core objects
    Display disp_;
    KeyInput keys_;
    Store store_;
    FreeAiClient ai_;
    LlmConfig cfg_;

    State state_ = State::BOOT;
    Flow flow_ = Flow::SETUP;
    Origin origin_ = Origin::BOOT;
    uint32_t splashStart_ = 0;
    uint32_t lastRenderMs_ = 0;
    bool dirty_ = true;

    // Captive portal web setup
    WebServer server_{80};
    DNSServer dns_;
    bool apOn_ = false;
    bool webSaved_ = false;
    uint32_t webSavedAt_ = 0;
    int8_t webCheck_ = 0;  // 0 idle, 1 ok, 2 fail, 3 pending
    String webCheckErr_;
    String webSsid_, webPass_, webKey_, webModel_;
    uint8_t webPhase_ = 0;  // 0 idle, 1 joining Wi-Fi, 2 checking API key
    uint32_t webStartMs_ = 0;

    // Wi-Fi scan list
    std::vector<String> netSsid_;
    std::vector<int32_t> netRssi_;
    bool scanning_ = false;
    bool scanPending_ = false;
    int wifiSel_ = 0;
    int wifiScroll_ = 0;

    // Text entry
    String field_;
    String pendingSsid_;
    int modelSel_ = 0;

    // Connection
    uint32_t connectStartMs_ = 0;
    uint32_t connectedAtMs_ = 0;
    uint32_t wifiOkStartMs_ = 0;
    String connectError_;

    // API key check
    bool apiChecked_ = false;
    uint32_t apiCheckStartMs_ = 0;
    uint32_t apiOkStartMs_ = 0;
    bool apiErrBad_ = false;
    String apiErrMsg_;

    // Home
    std::vector<ChatMeta> chats_;
    int homeSel_ = -1;
    int homeScroll_ = 0;

    // Chat
    ChatMeta curChat_;
    std::vector<UiMessage> msgs_;
    WindowResult winRes_;
    bool chatHasOlder_ = false;
    int scrollFromBottom_ = 0;
    String input_;
    size_t uiBytes_ = 0;
    bool streaming_ = false;

    // Settings
    int settingsSel_ = 0;

    // Delete feedback
    String deletedTitle_;
    uint32_t deleteDoneMs_ = 0;

    // ---- flow helpers ----
    void finishBoot();
    void startAP();
    void stopAP();
    void startConnect(Origin o);
    void finishConnect();
    void finishWebSetup();
    void updateWebCheck(uint32_t now);
    void updateConnect(uint32_t now);
    void openWifiList(Flow flow);
    void startScan();
    void reloadChats();
    void openNewChat();
    void openChat(const ChatMeta& meta);
    void leaveChat();
    void sendMessage();
    void handleStreamError(const String& msg);
    void cancelStreamAndLeave();
    void loadOlder();
    String makeTitle(const String& text) const;
    String maskedKey() const;

    // ---- input ----
    bool textModeFor(State s) const;
    void handleKey(const KeyEvent& ev, uint32_t now);
    void handleTextFieldKey(const KeyEvent& ev, String& target, int maxLen, bool allowSpace);

    // ---- web handlers ----
    void handleWebCheck();

    // ---- AI callbacks ----
    void onAiText(const char* data, size_t len);
    void onAiDone();
    void onAiError(const String& msg);

    // ---- chat layout ----
    void layoutMessage(UiMessage& m, int maxW);
    int blockHeight(const UiMessage& m) const;
    int totalContentHeight();
    int maxChatScroll();

    // ---- rendering ----
    void render(uint32_t now);
    void drawStatusBar(const char* tail = nullptr);
    void drawSetupHeader(int step, const char* title);
    void drawPlainHeader(const char* title);
    void drawProgressDots(int step);
    void drawBar(int x, int y, int w, int h, float frac);
    void textCenter(int y, const String& s, const Font& f, uint16_t color);
    void drawKeyChips(int y, const char* enterText, const char* delText);
    void renderApiOk();
    void drawValueRight(int xRight, int y, int maxW, const String& s, const Font& f, uint16_t color);
    void drawSignal(int x, int y, int32_t rssi);
    void renderSplash(uint32_t now);
    void renderSdError();
    void renderApHelp();
    void renderApSkip();
    void renderWifiList(uint32_t now);
    void renderWifiSsid();
    void renderWifiPass();
    void renderApiKey();
    void renderModelSelect();
    void renderConnecting(uint32_t now);
    void renderWifiOk();
    void renderConnectError();
    void renderApiCheck(uint32_t now);
    void renderApiFail();
    void renderHome(uint32_t now);
    void renderChat(uint32_t now);
    void renderSettings();
    void renderResetConfirm();
    void renderCredits();
    void renderDeleteConfirm();
    void renderDeleteDone();
};

}  // namespace llm5
