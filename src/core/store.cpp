// LLM5 - SD card storage implementation
#include "store.h"

#include <ArduinoJson.h>
#include <SPI.h>
#include <algorithm>
#include <deque>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clock.h"

namespace llm5 {

const ModelInfo MODELS[MODEL_COUNT] = {
    {"auto/chat:free", "fast", "quick questions"},
    {"auto/coding:free", "coding", "code, tests, debugging"},
    {"auto/reasoning:free", "reasoning", "hard questions, step by step"},
};

namespace {

constexpr int SD_SCK = 40;
constexpr int SD_MISO = 39;
constexpr int SD_MOSI = 14;
constexpr int SD_CS = 12;
constexpr size_t HEADER_ID_LEN = 20;
constexpr size_t HEADER_MODEL_LEN = 20;
constexpr size_t HEADER_TITLE_LEN = 64;

String fitUtf8(const String& s, size_t maxBytes) {
    if (s.length() <= maxBytes) return s;
    size_t n = maxBytes;
    while (n > 0 && (((uint8_t)s.charAt(n)) & 0xC0) == 0x80) --n;
    return s.substring(0, n);
}

String padFixed(const char* s, size_t len, size_t width) {
    String out;
    size_t n = strlen(s);
    if (n > len) n = len;
    out.concat(s, n);
    while (out.length() < width) out += ' ';
    return out;
}

String sanitizeTitle(const String& raw) {
    String out;
    out.reserve(raw.length());
    for (size_t i = 0; i < raw.length(); ++i) {
        uint8_t c = (uint8_t)raw.charAt(i);
        if (c == '\t' || c == '\n' || c == '\r' || c < 0x20) {
            out += ' ';
        } else {
            out += (char)c;
        }
    }
    return fitUtf8(out, HEADER_TITLE_LEN);
}

bool ensureDir(const char* path) {
    if (SD.exists(path)) return true;
    return SD.mkdir(path);
}

void appendUtf8(String& out, uint32_t cp) {
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool decodeJsonString(const String& in, String& out) {
    out = "";
    size_t n = in.length();
    size_t i = 0;
    if (i < n && in.charAt(i) == '"') ++i;
    out.reserve(n);
    while (i < n) {
        char c = in.charAt(i++);
        if (c == '"') break;
        if (c != '\\') {
            out += c;
            continue;
        }
        if (i >= n) break;
        char e = in.charAt(i++);
        switch (e) {
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                if (i + 4 > n) return true;
                uint32_t cp = 0;
                for (int k = 0; k < 4; ++k) {
                    int v = hexVal(in.charAt(i + k));
                    if (v < 0) return true;
                    cp = (cp << 4) | (uint32_t)v;
                }
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= n && in.charAt(i) == '\\' &&
                    in.charAt(i + 1) == 'u') {
                    uint32_t lo = 0;
                    bool ok = true;
                    for (int k = 0; k < 4; ++k) {
                        int v = hexVal(in.charAt(i + 2 + k));
                        if (v < 0) { ok = false; break; }
                        lo = (lo << 4) | (uint32_t)v;
                    }
                    if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 6;
                    }
                }
                appendUtf8(out, cp);
                break;
            }
            default:
                out += e;
                break;
        }
    }
    return true;
}

}  // namespace

bool parseMessageLine(const String& line, bool& user, uint32_t& ts, String& content) {
    if (!isMessageLine(line)) return false;
    user = line.charAt(0) == 'u';
    int t2 = line.indexOf('\t', 2);
    if (t2 < 0) return false;
    String tsStr = line.substring(2, t2);
    ts = (uint32_t)strtoul(tsStr.c_str(), nullptr, 10);
    String jsonStr = line.substring(t2 + 1);
    decodeJsonString(jsonStr, content);
    return true;
}

void appendJsonEscaped(String& out, const char* data, size_t len) {
    static const char* hex = "0123456789abcdef";
    for (size_t i = 0; i < len; ++i) {
        uint8_t c = (uint8_t)data[i];
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out += hex[(c >> 4) & 0x0F];
                    out += hex[c & 0x0F];
                } else {
                    out += (char)c;
                }
                break;
        }
    }
}

bool Store::mount() {
    static bool spiStarted = false;
    if (spiStarted) {
        SD.end();
    } else {
        spiStarted = true;
    }
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    if (!SD.begin(SD_CS, SPI, 25000000)) return false;
    if (SD.cardType() == CARD_NONE) return false;
    if (!ensureDir(PATH_ROOT)) return false;
    if (!ensureDir(PATH_CHATS)) return false;
    return true;
}

bool Store::loadConfig(LlmConfig& cfg) {
    File f = SD.open(PATH_CONFIG, FILE_READ);
    if (!f) return false;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err) return false;
    cfg.wifiSsid = doc["wifi_ssid"] | "";
    cfg.wifiPass = doc["wifi_pass"] | "";
    cfg.apiKey = doc["api_key"] | "";
    cfg.model = doc["model"] | defaultModel();
    if (!isValidModel(cfg.model)) cfg.model = defaultModel();
    return true;
}

bool Store::saveConfig(const LlmConfig& cfg) {
    const char* tmpPath = "/llm5/config.tmp";
    File f = SD.open(tmpPath, FILE_WRITE);
    if (!f) return false;
    JsonDocument doc;
    doc["wifi_ssid"] = cfg.wifiSsid;
    doc["wifi_pass"] = cfg.wifiPass;
    doc["api_key"] = cfg.apiKey;
    doc["model"] = cfg.model;
    size_t written = serializeJsonPretty(doc, f);
    f.close();
    if (written == 0) {
        SD.remove(tmpPath);
        return false;
    }
    if (SD.exists(PATH_CONFIG)) SD.remove(PATH_CONFIG);
    return SD.rename(tmpPath, PATH_CONFIG);
}

String Store::chatPath(const String& id) const {
    return String(PATH_CHATS) + "/" + id + CHAT_EXT;
}

String Store::newId() {
    uint32_t t = nowEpoch();
    uint32_t ms = millis() & 0xFFFFFFul;
    uint32_t rnd = esp_random() & 0xFFFFu;
    char buf[32];
    snprintf(buf, sizeof(buf), "%08lx-%06lx-%04x", (unsigned long)t, (unsigned long)ms,
             (unsigned)rnd);
    return String(buf);
}

String Store::makeHeader(const ChatMeta& meta) const {
    String h;
    h.reserve(140);
    h += "LLM5\t";
    h += padFixed(meta.id.c_str(), HEADER_ID_LEN, HEADER_ID_LEN);
    h += '\t';
    char buf[16];
    snprintf(buf, sizeof(buf), "%010lu", (unsigned long)meta.created);
    h += buf;
    h += '\t';
    snprintf(buf, sizeof(buf), "%010lu", (unsigned long)meta.updated);
    h += buf;
    h += '\t';
    h += padFixed(meta.model.c_str(), HEADER_MODEL_LEN, HEADER_MODEL_LEN);
    h += '\t';
    h += padFixed(sanitizeTitle(meta.title).c_str(), HEADER_TITLE_LEN, HEADER_TITLE_LEN);
    h += '\n';
    return h;
}

bool Store::parseHeader(const String& raw, ChatMeta& meta) const {
    String line = raw;
    while (line.length() && (line.charAt(line.length() - 1) == '\n' ||
                             line.charAt(line.length() - 1) == '\r')) {
        line.remove(line.length() - 1);
    }
    String fields[6];
    int start = 0;
    for (int i = 0; i < 6; ++i) {
        int pos = (i == 5) ? line.length() : line.indexOf('\t', start);
        if (pos < 0) return false;
        fields[i] = line.substring(start, pos);
        start = pos + 1;
    }
    if (fields[0] != "LLM5") return false;
    meta.id = fields[1];
    meta.id.trim();
    meta.created = (uint32_t)strtoul(fields[2].c_str(), nullptr, 10);
    meta.updated = (uint32_t)strtoul(fields[3].c_str(), nullptr, 10);
    meta.model = fields[4];
    meta.model.trim();
    meta.title = fields[5];
    meta.title.trim();
    return meta.id.length() > 0;
}

bool Store::writeHeaderFile(const String& id, const ChatMeta& meta, bool create) {
    String path = chatPath(id);
    if (create) {
        File f = SD.open(path.c_str(), FILE_WRITE);
        if (!f) return false;
        String h = makeHeader(meta);
        size_t n = f.write((const uint8_t*)h.c_str(), h.length());
        f.close();
        return n == h.length();
    }
    File f = SD.open(path.c_str(), "r+");
    if (!f) return false;
    f.seek(0, SeekSet);
    String h = makeHeader(meta);
    size_t n = f.write((const uint8_t*)h.c_str(), h.length());
    f.close();
    return n == h.length();
}

bool Store::createChat(ChatMeta& meta) {
    meta.id = newId();
    uint32_t t = nowEpoch();
    meta.created = t;
    meta.updated = t;
    if (!isValidModel(meta.model)) meta.model = defaultModel();
    if (meta.title.length() == 0) meta.title = "new chat";
    return writeHeaderFile(meta.id, meta, true);
}

bool Store::writeHeader(const ChatMeta& meta) {
    return writeHeaderFile(meta.id, meta, false);
}

bool Store::readHeaderForId(const String& id, ChatMeta& meta) {
    File f = SD.open(chatPath(id).c_str(), FILE_READ);
    if (!f) return false;
    String line = f.readStringUntil('\n');
    f.close();
    return parseHeader(line, meta);
}

bool Store::listChats(std::vector<ChatMeta>& chats) {
    chats.clear();
    File dir = SD.open(PATH_CHATS);
    if (!dir || !dir.isDirectory()) return false;
    File entry = dir.openNextFile();
    while (entry && chats.size() < 120) {
        if (!entry.isDirectory()) {
            String name = entry.name();
            if (name.endsWith(CHAT_EXT)) {
                String path = entry.path();
                if (!path.startsWith("/")) path = String(PATH_CHATS) + "/" + name;
                File f = SD.open(path.c_str(), FILE_READ);
                if (f) {
                    String line = f.readStringUntil('\n');
                    f.close();
                    ChatMeta meta;
                    if (parseHeader(line, meta)) chats.push_back(meta);
                }
            }
        }
        entry = dir.openNextFile();
    }
    dir.close();
    std::sort(chats.begin(), chats.end(), [](const ChatMeta& a, const ChatMeta& b) {
        return a.updated > b.updated;
    });
    if (chats.size() > 60) chats.resize(60);
    return true;
}

bool Store::deleteChat(const String& id) {
    if (id.length() == 0) return false;
    String path = chatPath(id);
    if (!SD.exists(path.c_str())) return false;
    return SD.remove(path.c_str());
}

bool Store::appendUserMessage(const String& id, uint32_t ts, const String& content) {
    File f = SD.open(chatPath(id).c_str(), FILE_APPEND);
    if (!f) return false;
    String line;
    line.reserve(content.length() + 32);
    line += "u\t";
    line += String((unsigned long)ts);
    line += "\t\"";
    appendJsonEscaped(line, content.c_str(), content.length());
    line += "\"\n";
    size_t n = f.write((const uint8_t*)line.c_str(), line.length());
    f.close();
    return n == line.length();
}

bool Store::beginAssistantAppend(const String& id, uint32_t ts) {
    if (appendOpen_) endAssistantAppend();
    appendFile_ = SD.open(chatPath(id).c_str(), FILE_APPEND);
    if (!appendFile_) return false;
    String prefix;
    prefix.reserve(24);
    prefix += "a\t";
    prefix += String((unsigned long)ts);
    prefix += "\t\"";
    size_t n = appendFile_.write((const uint8_t*)prefix.c_str(), prefix.length());
    appendOpen_ = (n == prefix.length());
    if (!appendOpen_) appendFile_.close();
    return appendOpen_;
}

void Store::appendAssistantChunk(const char* data, size_t len) {
    if (!appendOpen_ || len == 0) return;
    String esc;
    esc.reserve(len + 16);
    appendJsonEscaped(esc, data, len);
    appendFile_.write((const uint8_t*)esc.c_str(), esc.length());
}

bool Store::endAssistantAppend() {
    if (!appendOpen_) return false;
    static const char tail[] = "\"\n";
    size_t n = appendFile_.write((const uint8_t*)tail, 2);
    appendFile_.close();
    appendOpen_ = false;
    return n == 2;
}

bool Store::loadWindow(const ChatMeta& meta, int beforeLine, size_t budgetBytes,
                       size_t maxMessages, std::vector<UiMessage>& out, WindowResult& res) {
    out.clear();
    res = WindowResult();
    res.firstLine = 2;
    res.older = false;
    File f = SD.open(chatPath(meta.id).c_str(), FILE_READ);
    if (!f) return false;
    f.readStringUntil('\n');  // fixed header

    std::deque<UiMessage> win;
    size_t totalBytes = 0;
    int lineCount = 2;
    while (f.available() && lineCount < beforeLine) {
        String line = f.readStringUntil('\n');
        line.trim();
        if (isMessageLine(line)) {
            UiMessage m;
            bool user = false;
            uint32_t ts = 0;
            if (parseMessageLine(line, user, ts, m.content)) {
                m.user = user;
                m.ts = ts;
                m.lineIndex = lineCount;
                totalBytes += m.content.length();
                win.push_back(std::move(m));
                while (win.size() > 1 &&
                       (win.size() > maxMessages || totalBytes > budgetBytes)) {
                    totalBytes -= win.front().content.length();
                    win.pop_front();
                }
            }
        }
        ++lineCount;
    }
    f.close();

    if (!win.empty()) {
        res.firstLine = win.front().lineIndex;
        res.older = res.firstLine > 2;
        out.reserve(win.size());
        for (auto& m : win) out.push_back(std::move(m));
    }
    res.ok = true;
    return true;
}

size_t Store::contextStartOffset(const String& id, size_t maxBytes) {
    File f = SD.open(chatPath(id).c_str(), FILE_READ);
    if (!f) return 0;
    size_t sz = f.size();
    if (sz <= maxBytes) {
        f.close();
        return 0;
    }
    f.seek(sz - maxBytes);
    while (f.available()) {
        int c = f.read();
        if (c == '\n') break;
    }
    size_t off = f.position();
    f.close();
    if (off >= sz) return 0;
    return off;
}

}  // namespace llm5
