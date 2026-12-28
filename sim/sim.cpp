// LLM5 - host simulator (macOS/Linux): runs the real app.cpp + display.cpp with
// stub hardware, shows the 240x135 screen in an SDL window, and can run scripted
// input to save PNG screenshots without a device.
//
// Build: ./sim/build.sh
// Run (interactive window, first-boot setup flow):
//   ./sim/llm5-sim
// Run configured (skips setup, seeds demo chats):
//   ./sim/llm5-sim --configured --demo
// Scripted screenshot:
//   ./sim/llm5-sim --configured --demo --script "wait:2500,shot:/tmp/home.png,enter,wait:200,text:merhaba,enter,wait:2500,shot:/tmp/chat.png"
//
// Interactive keys: arrows = up/down/left/right, Enter, Esc = back, Backspace =
// delete, Tab, letters/digits. F12 saves /tmp/llm5-shot.png.

#include <SDL.h>

#include <Arduino.h>
#include <DNSServer.h>
#include <M5Cardputer.h>
#include <SD.h>
#include <WebServer.h>
#include <WiFi.h>
#include <zlib.h>

#include <ctime>
#include <deque>
#include <string>
#include <vector>

#include "app.h"
#include "core/clock.h"
#include "core/store.h"
#include "input.h"
#include "net/apicheck.h"
#include "net/freeai.h"

using namespace llm5;

M5CardputerClass M5Cardputer;
WiFiClass WiFi;
SDClass SD;

// ============================================================================
// Simulated time
// ============================================================================
static bool g_headless = false;
static uint32_t g_virtualMs = 0;
static uint32_t g_sdlStart = 0;

unsigned long millis() {
    if (g_headless) return g_virtualMs;
    return SDL_GetTicks() - g_sdlStart;
}

void delay(unsigned long ms) {
    if (g_headless) {
        g_virtualMs += (uint32_t)ms;
    } else {
        SDL_Delay((Uint32)ms);
    }
}

void yield() {}

// ============================================================================
// Simulated WiFi
// ============================================================================
static wifi_mode_t g_mode = WIFI_STA;
static bool g_apOn = false;
static bool g_staConnected = false;
static bool g_connecting = false;
static bool g_connectFail = false;
static uint32_t g_connectStart = 0;
static uint32_t g_scanStart = 0;
static bool g_scanning = false;

static const char* SCAN_SSIDS[] = {"EvWifi", "EvWifi-5G", "TURKTELEKOM_9F2A", "Kafe_Misafir",
                                   "Neighbour_2.4"};
static const int32_t SCAN_RSSI[] = {-48, -58, -67, -74, -83};

void WiFiClass::mode(wifi_mode_t m) {
    g_mode = m;
    if (m != WIFI_STA && m != WIFI_AP_STA) {
        g_connecting = false;
        g_staConnected = false;
    }
}

bool WiFiClass::softAP(const char*, const char*, int) {
    g_apOn = true;
    return true;
}

wl_status_t WiFiClass::status() {
    if (g_staConnected) return WL_CONNECTED;
    if (!g_connectFail && g_connecting && (uint32_t)(millis() - g_connectStart) >= 700) {
        g_staConnected = true;
        return WL_CONNECTED;
    }
    return WL_DISCONNECTED;
}

bool WiFiClass::disconnect(bool, bool) {
    g_connecting = false;
    g_staConnected = false;
    g_connectFail = false;
    return true;
}

bool WiFiClass::begin(const char*, const char* pass) {
    g_mode = WIFI_STA;
    // Password "fail" simulates a wrong password (connect always times out).
    g_connectFail = (pass && strcmp(pass, "fail") == 0);
    g_connecting = true;
    g_connectStart = millis();
    g_staConnected = false;
    return true;
}

void WiFiClass::scanDelete() {
    g_scanning = false;
}

int WiFiClass::scanNetworks(bool async, bool) {
    g_scanStart = millis();
    if (!async) {
        g_scanning = false;
        return (int)(sizeof(SCAN_SSIDS) / sizeof(SCAN_SSIDS[0]));
    }
    g_scanning = true;
    return 0;
}

int WiFiClass::scanComplete() {
    if (!g_scanning) return -1;
    if ((uint32_t)(millis() - g_scanStart) < 500) return -1;
    g_scanning = false;
    return (int)(sizeof(SCAN_SSIDS) / sizeof(SCAN_SSIDS[0]));
}

String WiFiClass::SSID(int i) {
    if (i < 0 || i >= (int)(sizeof(SCAN_SSIDS) / sizeof(SCAN_SSIDS[0]))) return String();
    return String(SCAN_SSIDS[i]);
}

int32_t WiFiClass::RSSI(int i) {
    if (i < 0 || i >= (int)(sizeof(SCAN_RSSI) / sizeof(SCAN_RSSI[0]))) return -90;
    return SCAN_RSSI[i];
}

// ============================================================================
// Simulated clock (+03:00, fixed base date 25 Dec 2026 14:32)
// ============================================================================
static const uint32_t BASE_EPOCH = 1798205520u;  // 2026-12-25 14:32:00 +03:00

static void localTm(uint32_t epoch, struct tm& out) {
    time_t t = (time_t)(epoch + 3 * 3600);
    gmtime_r(&t, &out);
}

namespace llm5 {
void clockInit() {}
void clockStartSntp() {}
bool clockSynced() { return true; }
uint32_t nowEpoch() { return BASE_EPOCH + millis() / 1000; }

String fmtHm(uint32_t epoch) {
    struct tm t;
    localTm(epoch, t);
    char buf[12];
    snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    return String(buf);
}

String fmtChatTime(uint32_t epoch, uint32_t now) {
    struct tm a, b;
    localTm(epoch, a);
    localTm(now, b);
    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) return fmtHm(epoch);
    char buf[20];
    snprintf(buf, sizeof(buf), "%02d.%02d", a.tm_mday, a.tm_mon + 1);
    return String(buf);
}
}  // namespace llm5

// ============================================================================
// Simulated input
// ============================================================================
static std::deque<KeyEvent> g_events;

KeyEvent KeyInput::poll(bool) {
    if (g_events.empty()) return KeyEvent();
    KeyEvent ev = g_events.front();
    g_events.pop_front();
    return ev;
}

static void pushKey(KeyEvent ev) { g_events.push_back(ev); }

// ============================================================================
// Simulated in-memory store
// ============================================================================
namespace llm5 {
const ModelInfo MODELS[MODEL_COUNT] = {
    {"auto/chat:free", "fast", "quick questions"},
    {"auto/coding:free", "coding", "code, tests, debugging"},
    {"auto/reasoning:free", "reasoning", "hard questions, step by step"},
};
}  // namespace llm5

struct FakeMsg {
    bool user;
    uint32_t ts;
    String text;
};

struct FakeChat {
    ChatMeta meta;
    std::vector<FakeMsg> msgs;
};

static LlmConfig g_cfg;
static bool g_configured = false;
static std::vector<FakeChat> g_chats;
static int g_appendChat = -1;
static int g_idCounter = 0;

static int findChat(const String& id) {
    for (size_t i = 0; i < g_chats.size(); ++i) {
        if (g_chats[i].meta.id == id) return (int)i;
    }
    return -1;
}

static void seedDemo() {
    uint32_t now = BASE_EPOCH + 120;
    FakeChat a;
    a.meta.id = "20261225-133000-demo";
    a.meta.created = now - 3600;
    a.meta.updated = now - 3300;
    a.meta.model = "auto/chat:free";
    a.meta.title = "ESP32 Wi-Fi drop issue";
    a.msgs.push_back({true, now - 3400,
                      String("My Cardputer Adv keeps losing the Wi-Fi connection. What should I do?")});
    a.msgs.push_back(
        {false, now - 3350,
         String("First, make sure you are on a 2.4 GHz network. If the RSSI is below -75 dBm, "
                "move closer to the router. If the problem stays, restart the device.")});
    a.msgs.push_back({true, now - 3310, String("Thanks, I will try that.")});
    a.msgs.push_back({false, now - 3300, String("You are welcome. Tell me the result and I can help more.")});
    g_chats.push_back(a);

    FakeChat b;
    b.meta.id = "20261225-120000-demo";
    b.meta.created = now - 9000;
    b.meta.updated = now - 8900;
    b.meta.model = "auto/coding:free";
    b.meta.title = "Short poem about the sea";
    b.msgs.push_back({true, now - 8950,
                      String("Write a short poem about the sea. Mind the line breaks.")});
    b.msgs.push_back(
        {false, now - 8900,
         String("Waves whisper to the shore,\nSand tells an old tale.\nA gull "
                "carries the sunset,\nThe sea starts again from the top.")});
    g_chats.push_back(b);
}

bool Store::mount() {
    if (getenv("LLM5_NOSD")) return false;
    if (g_configured) {
        g_cfg.wifiSsid = "EvWifi";
        g_cfg.wifiPass = "12345678";
        g_cfg.apiKey = "fai_sim_1234567890abcdef";
        g_cfg.model = "auto/chat:free";
    }
    return true;
}

bool Store::loadConfig(LlmConfig& cfg) {
    cfg = g_cfg;
    return true;
}

bool Store::saveConfig(const LlmConfig& cfg) {
    g_cfg = cfg;
    return true;
}

String Store::chatPath(const String& id) const { return String("/llm5/chats/") + id + ".llm5"; }

String Store::newId() {
    char buf[40];
    snprintf(buf, sizeof(buf), "20261225-1432%02d-sim%04d", (int)(millis() / 1000) % 60, ++g_idCounter);
    return String(buf);
}

bool Store::createChat(ChatMeta& meta) {
    meta.created = nowEpoch();
    meta.updated = meta.created;
    if (meta.model.length() == 0) meta.model = g_cfg.model;
    FakeChat c;
    c.meta = meta;
    g_chats.push_back(c);
    return true;
}

bool Store::writeHeader(const ChatMeta& meta) {
    int idx = findChat(meta.id);
    if (idx < 0) return false;
    g_chats[idx].meta = meta;
    return true;
}

bool Store::readHeaderForId(const String& id, ChatMeta& meta) {
    int idx = findChat(id);
    if (idx < 0) return false;
    meta = g_chats[idx].meta;
    return true;
}

bool Store::listChats(std::vector<ChatMeta>& chats) {
    chats.clear();
    for (auto& c : g_chats) chats.push_back(c.meta);
    for (size_t i = 0; i + 1 < chats.size(); ++i) {
        size_t best = i;
        for (size_t j = i + 1; j < chats.size(); ++j) {
            if (chats[j].updated > chats[best].updated) best = j;
        }
        if (best != i) {
            ChatMeta t = chats[i];
            chats[i] = chats[best];
            chats[best] = t;
        }
    }
    return true;
}

bool Store::deleteChat(const String& id) {
    int idx = findChat(id);
    if (idx < 0) return false;
    g_chats.erase(g_chats.begin() + idx);
    return true;
}

bool Store::appendUserMessage(const String& id, uint32_t ts, const String& content) {
    int idx = findChat(id);
    if (idx < 0) return false;
    g_chats[idx].msgs.push_back({true, ts, content});
    return true;
}

bool Store::beginAssistantAppend(const String& id, uint32_t ts) {
    int idx = findChat(id);
    if (idx < 0) return false;
    g_chats[idx].msgs.push_back({false, ts, String()});
    g_appendChat = idx;
    return true;
}

void Store::appendAssistantChunk(const char* data, size_t len) {
    if (g_appendChat < 0) return;
    FakeChat& c = g_chats[g_appendChat];
    if (c.msgs.empty()) return;
    c.msgs.back().text.concat(data, len);
}

bool Store::endAssistantAppend() {
    g_appendChat = -1;
    return true;
}

bool Store::loadWindow(const ChatMeta& meta, int, size_t, size_t maxMessages,
                       std::vector<UiMessage>& out, WindowResult& res) {
    int idx = findChat(meta.id);
    out.clear();
    res = WindowResult();
    if (idx < 0) return false;
    const auto& msgs = g_chats[idx].msgs;
    size_t start = 0;
    if (maxMessages > 0 && msgs.size() > maxMessages) start = msgs.size() - maxMessages;
    for (size_t i = start; i < msgs.size(); ++i) {
        UiMessage m;
        m.user = msgs[i].user;
        m.ts = msgs[i].ts;
        m.content = msgs[i].text;
        out.push_back(m);
    }
    res.ok = true;
    res.firstLine = 2;
    res.older = false;
    return true;
}

size_t Store::contextStartOffset(const String&, size_t) { return 0; }

// ============================================================================
// Simulated FreeAI stream
// ============================================================================
static const char* kAnswer =
    "Hi! I am LLM5, a chat assistant that runs on the Cardputer. This reply is written in small "
    "pieces to test streaming; so you can check how line wraps look, how the cursor and the "
    "scroll bar look. Non-ASCII characters should also render: çğıöşü ÇĞİÖŞÜ.";

static bool g_aiActive = false;
static size_t g_aiPos = 0;
static uint32_t g_aiLast = 0;
static FreeAiClient::TextCallback g_aiText;
static FreeAiClient::DoneCallback g_aiDone;
static FreeAiClient::ErrorCallback g_aiError;

FreeAiClient::FreeAiClient() {}

bool FreeAiClient::start(const LlmConfig&, const String&, Store&, TextCallback onText,
                         DoneCallback onDone, ErrorCallback onError) {
    g_aiText = onText;
    g_aiDone = onDone;
    g_aiError = onError;
    g_aiPos = 0;
    g_aiActive = true;
    g_aiLast = millis();
    return true;
}

void FreeAiClient::poll() {
    if (!g_aiActive) return;
    uint32_t now = millis();
    size_t n = strlen(kAnswer);
    while (g_aiActive && (uint32_t)(now - g_aiLast) >= 30) {
        g_aiLast += 30;
        if (g_aiPos >= n) {
            g_aiActive = false;
            if (g_aiDone) g_aiDone();
            return;
        }
        size_t step = 3;
        if (g_aiPos + step > n) step = n - g_aiPos;
        if (g_aiText) g_aiText(kAnswer + g_aiPos, step);
        g_aiPos += step;
    }
}

void FreeAiClient::cancel() { g_aiActive = false; }
void FreeAiClient::reset() { g_aiActive = false; }

// Simulated API key check: keys starting with "bad" are rejected.
namespace llm5 {
ApiCheck checkApiKey(const LlmConfig& cfg, String& detail) {
    delay(600);  // simulated network time
    detail = "";
    if (cfg.apiKey.indexOf("bad") == 0) {
        detail = "the key was rejected";
        return ApiCheck::BAD_KEY;
    }
    if (cfg.apiKey.indexOf("err") == 0) {
        detail = "could not reach FreeAi.com";
        return ApiCheck::UNREACHABLE;
    }
    return ApiCheck::OK;
}
}  // namespace llm5

// ============================================================================
// PNG output (RGB565 framebuffer -> PNG)
// ============================================================================
static void put32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24));
    v.push_back((uint8_t)(x >> 16));
    v.push_back((uint8_t)(x >> 8));
    v.push_back((uint8_t)x);
}

static void pngChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data,
                     size_t len) {
    put32(out, (uint32_t)len);
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data, data + len);
    uLong c = crc32(0L, Z_NULL, 0);
    c = crc32(c, (const Bytef*)type, 4);
    if (len) c = crc32(c, data, (uInt)len);
    put32(out, (uint32_t)c);
}

static bool savePng(const char* path, const uint16_t* fb, int w, int h) {
    std::vector<uint8_t> raw;
    raw.reserve((size_t)(w * 3 + 1) * h);
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        for (int x = 0; x < w; ++x) {
            uint16_t c = fb[y * w + x];
            raw.push_back((uint8_t)(((c >> 11) & 31) * 255 / 31));
            raw.push_back((uint8_t)(((c >> 5) & 63) * 255 / 63));
            raw.push_back((uint8_t)((c & 31) * 255 / 31));
        }
    }
    uLongf clen = compressBound((uLong)raw.size());
    std::vector<uint8_t> comp(clen);
    if (compress2(comp.data(), &clen, raw.data(), (uLong)raw.size(), 9) != Z_OK) return false;
    comp.resize(clen);

    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    uint8_t ihdr[13] = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w,
                        (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h,
                        8, 2, 0, 0, 0};
    pngChunk(out, "IHDR", ihdr, sizeof(ihdr));
    pngChunk(out, "IDAT", comp.data(), comp.size());
    pngChunk(out, "IEND", nullptr, 0);

    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return true;
}

// ============================================================================
// Scripted / interactive driving
// ============================================================================
static llm5::App g_app;

static void advance(uint32_t ms) {
    uint32_t end = g_virtualMs + ms;
    while (g_virtualMs < end) {
        uint32_t step = 10;
        if (end - g_virtualMs < step) step = end - g_virtualMs;
        g_virtualMs += step;
        g_app.update();
    }
}

static void advanceApp(uint32_t ms, int slice = 10) {
    for (uint32_t t = 0; t < ms; t += slice) delay(slice);
}

static bool runScriptToken(const std::string& tok) {
    if (tok.empty()) return true;
    if (tok.rfind("wait:", 0) == 0) {
        advance((uint32_t)atoi(tok.c_str() + 5));
    } else if (tok.rfind("shot:", 0) == 0) {
        advance(20);
        bool ok = savePng(tok.c_str() + 5, M5Cardputer.Display.fb, 240, 135);
        printf("%s %s\n", ok ? "saved" : "FAILED", tok.c_str() + 5);
    } else if (tok.rfind("text:", 0) == 0) {
        KeyEvent ev;
        ev.text = String(tok.c_str() + 5);
        pushKey(ev);
        advance(40);
    } else if (tok == "up" || tok == "down" || tok == "left" || tok == "right" || tok == "enter" ||
               tok == "back" || tok == "del" || tok == "tab") {
        KeyEvent ev;
        if (tok == "up") ev.up = true;
        if (tok == "down") ev.down = true;
        if (tok == "left") ev.left = true;
        if (tok == "right") ev.right = true;
        if (tok == "enter") ev.enter = true;
        if (tok == "back") ev.back = true;
        if (tok == "del") ev.del = true;
        if (tok == "tab") ev.tab = true;
        pushKey(ev);
        advance(60);
    } else {
        fprintf(stderr, "unknown script token: %s\n", tok.c_str());
        return false;
    }
    return true;
}

static int runHeadless(const std::string& script) {
    g_app.begin();
    advance(30);
    std::string cur;
    size_t pos = 0;
    while (pos <= script.size()) {
        size_t comma = script.find(',', pos);
        if (comma == std::string::npos) comma = script.size();
        cur = script.substr(pos, comma - pos);
        if (!runScriptToken(cur)) return 2;
        pos = comma + 1;
    }
    advance(60);
    return 0;
}

static void pushTextKey(SDL_Keycode k, bool& done) {
    KeyEvent ev;
    switch (k) {
        case SDLK_UP: ev.up = true; break;
        case SDLK_DOWN: ev.down = true; break;
        case SDLK_LEFT: ev.left = true; break;
        case SDLK_RIGHT: ev.right = true; break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: ev.enter = true; break;
        case SDLK_ESCAPE: ev.back = true; break;
        case SDLK_BACKSPACE: ev.del = true; break;
        case SDLK_TAB: ev.tab = true; break;
        case SDLK_F12: {
            savePng("/tmp/llm5-shot.png", M5Cardputer.Display.fb, 240, 135);
            printf("saved /tmp/llm5-shot.png\n");
            fflush(stdout);
            return;
        }
        default: return;
    }
    pushKey(ev);
    (void)done;
}

static int runInteractive() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    g_sdlStart = SDL_GetTicks();
    SDL_Window* win = SDL_CreateWindow("LLM5 sim - 240x135", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, 720, 405, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 240, 135);
    SDL_RenderSetLogicalSize(ren, 240, 135);
    SDL_StartTextInput();
    printf("LLM5 sim: arrows move, Enter sends, Esc back, Backspace delete, Tab toggle, F12 saves PNG\n");
    fflush(stdout);

    g_app.begin();
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                running = false;
            } else if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.sym == SDLK_F12 && e.key.repeat) continue;
                bool done = false;
                pushTextKey(e.key.keysym.sym, done);
                if (done) running = false;
            } else if (e.type == SDL_TEXTINPUT) {
                for (const char* p = e.text.text; *p; ++p) {
                    if ((unsigned char)*p < 0x80 && *p >= 0x20) {
                        KeyEvent ev;
                        ev.text = String(*p);
                        pushKey(ev);
                    }
                }
            }
        }
        g_app.update();
        if (M5Cardputer.Display.frameNew) {
            M5Cardputer.Display.frameNew = false;
            SDL_UpdateTexture(tex, nullptr, M5Cardputer.Display.fb, 240 * sizeof(uint16_t));
        }
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
        SDL_Delay(2);
    }
    SDL_StopTextInput();
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

int main(int argc, char** argv) {
    std::string script;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--configured") {
            g_configured = true;
        } else if (a == "--demo") {
            seedDemo();
        } else if (a == "--script" && i + 1 < argc) {
            script = argv[++i];
        } else if (a.rfind("--script=", 0) == 0) {
            script = a.substr(9);
        } else if (a == "--help" || a == "-h") {
            printf("usage: llm5-sim [--configured] [--demo] [--script \"wait:1500,shot:/tmp/a.png,...\"]\n");
            return 0;
        }
    }
    g_headless = !script.empty();
    if (g_headless) return runHeadless(script);
    return runInteractive();
}
