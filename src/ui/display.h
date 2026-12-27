// LLM5 - software framebuffer with anti-aliased text rendering
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "fonts.h"

namespace llm5 {

constexpr int SCREEN_W = 240;
constexpr int SCREEN_H = 135;

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// LLM5 dark palette
constexpr uint16_t C_BG     = rgb565(0x00, 0x00, 0x00);
constexpr uint16_t C_PANEL  = rgb565(0x15, 0x19, 0x23);
constexpr uint16_t C_BUBBLE = rgb565(0x1e, 0x24, 0x30);
constexpr uint16_t C_TEXT   = rgb565(0xe8, 0xec, 0xf5);
constexpr uint16_t C_MUTED  = rgb565(0x8a, 0x94, 0xab);
constexpr uint16_t C_ORANGE = rgb565(0xf0, 0x8a, 0x2c);
constexpr uint16_t C_GREEN  = rgb565(0x7f, 0xd1, 0xa8);
constexpr uint16_t C_RED    = rgb565(0xe0, 0x5c, 0x50);
constexpr uint16_t C_DARK   = rgb565(0x0d, 0x0f, 0x14);

class Display {
public:
    bool begin();
    void push();
    void clear(uint16_t color = C_BG);

    void setClip(int x, int y, int w, int h);
    void resetClip();

    void pixel(int x, int y, uint16_t color);
    void fillRect(int x, int y, int w, int h, uint16_t color);
    void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color);
    void fillCircle(int cx, int cy, int r, uint16_t color);
    void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);
    void drawLine(int x0, int y0, int x1, int y1, uint16_t color);

    // UTF-8 helpers
    static int utf8Next(const char* s, uint32_t& cp);
    static int utf8Length(const char* s);

    const Glyph* findGlyph(const Font& font, uint32_t cp) const;
    int advance(const Font& font, uint32_t cp) const;
    int textWidth(const char* s, const Font& font) const;
    int textWidthN(const char* s, int n, const Font& font) const;

    // Draws a UTF-8 string; (x, y) is the top-left of the line box.
    // Returns the x position after the drawn text.
    int drawTextN(int x, int y, const char* s, int n, const Font& font, uint16_t color);
    int drawText(int x, int y, const char* s, const Font& font, uint16_t color) {
        return drawTextN(x, y, s, -1, font, color);
    }
    // Truncates with an ellipsis to fit maxWidth. Returns x after drawn text.
    int drawTextEllipsis(int x, int y, int maxWidth, const char* s, const Font& font,
                         uint16_t color);
    int drawTextRight(int xRight, int y, const char* s, const Font& font, uint16_t color);

private:
    uint16_t fb_[SCREEN_W * SCREEN_H];
    int clipX_ = 0, clipY_ = 0, clipW_ = SCREEN_W, clipH_ = SCREEN_H;

    inline bool inClip(int x, int y) const {
        return x >= clipX_ && y >= clipY_ && x < clipX_ + clipW_ && y < clipY_ + clipH_;
    }
    void blendPixel(int x, int y, uint16_t fg, uint8_t alpha);
};

}  // namespace llm5
