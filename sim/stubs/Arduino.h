// Host simulator stub: minimal Arduino core for the LLM5 desktop preview.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#define PROGMEM
#define PSTR(x) (x)
#define F(x) (x)

typedef uint8_t byte;

class String {
public:
    String() {}
    String(const char* s) : s_(s ? s : "") {}
    String(const String& o) : s_(o.s_) {}
    explicit String(int v) {
        char b[24];
        snprintf(b, sizeof(b), "%d", v);
        s_ = b;
    }
    explicit String(unsigned v) {
        char b[24];
        snprintf(b, sizeof(b), "%u", v);
        s_ = b;
    }
    String& operator=(const char* s) {
        s_ = s ? s : "";
        return *this;
    }
    String& operator=(const String& o) {
        s_ = o.s_;
        return *this;
    }
    size_t length() const { return s_.size(); }
    const char* c_str() const { return s_.c_str(); }
    char charAt(size_t i) const { return i < s_.size() ? s_[i] : 0; }
    char operator[](size_t i) const { return charAt(i); }
    String substring(size_t from) const {
        if (from > s_.size()) from = s_.size();
        return String(s_.substr(from).c_str());
    }
    String substring(size_t from, size_t to) const {
        if (from > s_.size()) from = s_.size();
        if (to > s_.size()) to = s_.size();
        if (to < from) to = from;
        return String(s_.substr(from, to - from).c_str());
    }
    void trim() {
        size_t a = 0, b = s_.size();
        while (a < b && isspace((unsigned char)s_[a])) ++a;
        while (b > a && isspace((unsigned char)s_[b - 1])) --b;
        s_ = s_.substr(a, b - a);
    }
    void remove(size_t index) {
        if (index < s_.size()) s_.erase(index);
    }
    void remove(size_t index, size_t count) {
        if (index < s_.size()) s_.erase(index, count);
    }
    int indexOf(char c, size_t from = 0) const {
        size_t p = s_.find(c, from);
        return p == std::string::npos ? -1 : (int)p;
    }
    int indexOf(const char* t, size_t from = 0) const {
        size_t p = s_.find(t, from);
        return p == std::string::npos ? -1 : (int)p;
    }
    void reserve(size_t n) { s_.reserve(n); }
    void clear() { s_.clear(); }
    void concat(const char* d, size_t n) { s_.append(d, n); }
    bool operator==(const String& o) const { return s_ == o.s_; }
    bool operator==(const char* o) const { return s_ == (o ? o : ""); }
    bool operator!=(const String& o) const { return s_ != o.s_; }
    bool operator!=(const char* o) const { return s_ != (o ? o : ""); }
    String& operator+=(char c) {
        s_ += c;
        return *this;
    }
    String& operator+=(const char* t) {
        s_ += (t ? t : "");
        return *this;
    }
    String& operator+=(const String& o) {
        s_ += o.s_;
        return *this;
    }

private:
    std::string s_;
};

inline String operator+(const String& a, const String& b) {
    String r(a);
    r += b;
    return r;
}
inline String operator+(const String& a, const char* b) {
    String r(a);
    r += b;
    return r;
}
inline String operator+(const char* a, const String& b) {
    String r(a);
    r += b;
    return r;
}

class SerialStub {
public:
    void begin(unsigned long) {}
    void print(const char*) {}
    void print(const String&) {}
    void println(const char* = "") {}
    void println(const String&) {}
    template <typename... A>
    void printf(const char*, A...) {}
};
inline SerialStub Serial;

unsigned long millis();
void delay(unsigned long ms);
void yield();
