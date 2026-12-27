// Host simulator stub: M5Cardputer display + power.
#pragma once
#include <Arduino.h>

class SimDisplay {
public:
    static constexpr int W = 240;
    static constexpr int H = 135;

    uint16_t fb[W * H] = {0};
    bool frameNew = false;
    int rotation = 0;
    int brightness = 180;

    int width() const { return W; }
    int height() const { return H; }
    void setRotation(int r) { rotation = r; }
    void setBrightness(int b) { brightness = b; }
    void setSwapBytes(bool) {}
    void fillScreen(uint16_t c) {
        for (int i = 0; i < W * H; ++i) fb[i] = c;
    }
    void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data) {
        for (int row = 0; row < h; ++row) {
            for (int col = 0; col < w; ++col) {
                int dx = x + col, dy = y + row;
                if (dx >= 0 && dx < W && dy >= 0 && dy < H) fb[dy * W + dx] = data[row * w + col];
            }
        }
        frameNew = true;
    }
};

class SimPower {
public:
    int getBatteryLevel() { return 82; }
};

class M5CardputerClass {
public:
    SimDisplay Display;
    SimPower Power;
};

extern M5CardputerClass M5Cardputer;
