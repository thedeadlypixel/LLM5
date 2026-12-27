// LLM5 - FreeAI API key check implementation
#include "apicheck.h"

#include <WiFi.h>
#include <WiFiClientSecure.h>

#include <string.h>

#include "ca_cert.h"

namespace llm5 {

ApiCheck checkApiKey(const LlmConfig& cfg, String& detail) {
    detail = "";
    if (WiFi.status() != WL_CONNECTED) {
        detail = "Wi-Fi not connected";
        return ApiCheck::UNREACHABLE;
    }

    const char* body =
        "{\"model\":\"auto/chat:free\",\"stream\":false,\"max_tokens\":1,"
        "\"messages\":[{\"role\":\"user\",\"content\":\"ping\"}]}";
    size_t bodyLen = strlen(body);

    WiFiClientSecure client;
    client.setCACert(ROOT_CA_PEM);
    client.setTimeout(15000);
    client.setHandshakeTimeout(15);
    if (!client.connect(API_HOST, 443)) {
        detail = "could not reach FreeAi.com";
        return ApiCheck::UNREACHABLE;
    }

    String head;
    head.reserve(300 + cfg.apiKey.length());
    head += "POST ";
    head += API_PATH;
    head += " HTTP/1.1\r\nHost: ";
    head += API_HOST;
    head += "\r\nAuthorization: Bearer ";
    head += cfg.apiKey;
    head += "\r\nContent-Type: application/json\r\nAccept: application/json\r\n"
            "Connection: close\r\nContent-Length: ";
    head += String((unsigned long)bodyLen);
    head += "\r\n\r\n";
    client.print(head);
    client.write((const uint8_t*)body, bodyLen);

    // Read the response header only; the status code is enough to judge the key.
    int status = 0;
    String line;
    bool headersDone = false;
    uint32_t start = millis();
    while (!headersDone && (uint32_t)(millis() - start) < 20000) {
        while (client.available()) {
            int c = client.read();
            if (c < 0) break;
            if (c == '\r') continue;
            if (c == '\n') {
                if (line.length() == 0) {
                    headersDone = true;
                    break;
                }
                if (line.startsWith("HTTP/")) {
                    int sp = line.indexOf(' ');
                    if (sp > 0) status = line.substring(sp + 1, sp + 4).toInt();
                }
                line = "";
            } else if (line.length() < 200) {
                line += (char)c;
            }
        }
        if (!headersDone) {
            if (!client.connected() && !client.available()) break;
            delay(5);
        }
    }
    client.stop();

    if (status == 0) {
        detail = "no response from FreeAi.com";
        return ApiCheck::UNREACHABLE;
    }
    if (status >= 200 && status < 300) return ApiCheck::OK;
    if (status == 401 || status == 403) {
        detail = "the key was rejected";
        return ApiCheck::BAD_KEY;
    }
    detail = String("server returned HTTP ") + status;
    return ApiCheck::UNREACHABLE;
}

}  // namespace llm5
