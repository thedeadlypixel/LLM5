// Host simulator stub: SD / File (in-memory storage is used instead).
#pragma once
#include <Arduino.h>

#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"

class File {
public:
    operator bool() const { return false; }
    int available() { return 0; }
    String readStringUntil(char) { return String(); }
    bool seek(uint32_t) { return false; }
    void close() {}
};

class SDClass {
public:
    File open(const char*, const char* = FILE_READ) { return File(); }
    File open(const String&, const char* = FILE_READ) { return File(); }
    bool begin() { return true; }
};

extern SDClass SD;
