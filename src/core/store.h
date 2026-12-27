// LLM5 - SD card storage: config, chat metadata, chat history windows
#pragma once
#include <Arduino.h>
#include <SD.h>
#include <vector>

#include "config.h"

namespace llm5 {

constexpr const char* PATH_ROOT = "/llm5";
constexpr const char* PATH_CHATS = "/llm5/chats";
constexpr const char* PATH_CONFIG = "/llm5/config.json";
constexpr const char* CHAT_EXT = ".llm5";

struct TextLine {
    uint32_t start = 0;
    uint32_t len = 0;
};

struct ChatMeta {
    String id;
    uint32_t created = 0;
    uint32_t updated = 0;
    String model;
    String title;
};

struct UiMessage {
    bool user = false;
    uint32_t ts = 0;
    String content;
    std::vector<TextLine> lines;
    std::vector<uint16_t> widths;
    bool layoutDirty = true;
    bool streaming = false;
    bool isError = false;
    int lineIndex = 0;
};

struct WindowResult {
    bool ok = false;
    int firstLine = 2;
    bool older = false;
};

inline bool isMessageLine(const String& line) {
    if (line.length() < 8) return false;
    char c = line.charAt(0);
    if (c != 'u' && c != 'a') return false;
    if (line.charAt(1) != '\t') return false;
    return line.indexOf('\t', 2) > 1;
}

inline const char* roleForMessageLine(const String& line) {
    return line.charAt(0) == 'u' ? "user" : "assistant";
}

bool parseMessageLine(const String& line, bool& user, uint32_t& ts, String& content);
void appendJsonEscaped(String& out, const char* data, size_t len);

class Store {
public:
    bool mount();
    bool loadConfig(LlmConfig& cfg);
    bool saveConfig(const LlmConfig& cfg);

    String chatPath(const String& id) const;
    String newId();
    bool createChat(ChatMeta& meta);
    bool writeHeader(const ChatMeta& meta);
    bool readHeaderForId(const String& id, ChatMeta& meta);
    bool listChats(std::vector<ChatMeta>& chats);
    bool deleteChat(const String& id);

    bool appendUserMessage(const String& id, uint32_t ts, const String& content);
    bool beginAssistantAppend(const String& id, uint32_t ts);
    void appendAssistantChunk(const char* data, size_t len);
    bool endAssistantAppend();

    bool loadWindow(const ChatMeta& meta, int beforeLine, size_t budgetBytes, size_t maxMessages,
                    std::vector<UiMessage>& out, WindowResult& res);

    size_t contextStartOffset(const String& id, size_t maxBytes);

    template <typename Fn>
    int forEachMessageLine(const String& id, size_t startOffset, Fn fn) {
        File f = SD.open(chatPath(id), FILE_READ);
        if (!f) return 0;
        if (startOffset > 0) f.seek(startOffset);
        int count = 0;
        while (f.available()) {
            String line = f.readStringUntil('\n');
            line.trim();
            if (!isMessageLine(line)) continue;
            fn(line);
            ++count;
            if ((count & 3) == 0) yield();
        }
        f.close();
        return count;
    }

private:
    File appendFile_;
    bool appendOpen_ = false;

    bool writeHeaderFile(const String& id, const ChatMeta& meta, bool create);
    bool parseHeader(const String& line, ChatMeta& meta) const;
    String makeHeader(const ChatMeta& meta) const;
    void appendFieldEscaped(const char* data, size_t len);
};

}  // namespace llm5
