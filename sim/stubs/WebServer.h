// Host simulator stub: WebServer / DNSServer (setup portal is not exercised on host).
#pragma once
#include <Arduino.h>
#include <functional>

enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };

class WebServer {
public:
    explicit WebServer(int port = 80) : port_(port) {}
    void on(const char* uri, HTTPMethod method, std::function<void()> fn) {
        (void)uri;
        (void)method;
        (void)fn;
    }
    void onNotFound(std::function<void()> fn) { (void)fn; }
    void begin() {}
    void handleClient() {}
    void stop() {}
    String arg(const char* name) {
        (void)name;
        return String();
    }
    HTTPMethod method() { return HTTP_GET; }
    void send(int code, const char* content_type, const char* content) {
        (void)code;
        (void)content_type;
        (void)content;
    }
    void send(int code, const char* content_type, const String& content) {
        send(code, content_type, content.c_str());
    }
    void send_P(int code, const char* content_type, const char* content) {
        send(code, content_type, content);
    }
    void sendHeader(const char* name, const char* value, bool first = false) {
        (void)name;
        (void)value;
        (void)first;
    }

private:
    int port_;
};
