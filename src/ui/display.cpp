// LLM5 - software framebuffer implementation
#include "display.h"

#include <M5Cardputer.h>
#include <math.h>
#include <string.h>

namespace llm5 {

using namespace llm5;

bool Display::begin() {
    auto& d = M5Cardputer.Display;
    // Cardputer Adv reports 240x135 at rotation 0, but keep this robust.
    if (d.width() != SCREEN_W || d.height() != SCREEN_H) {
        for (int r = 0; r < 4; ++r) {
            d.setRotation(r);
            if (d.width() == SCREEN_W && d.height() == SCREEN_H) break;
        }
    }
    // pushImage() treats plain uint16_t data as swap565 (byte-swapped) by default; our
    // framebuffer holds native RGB565 values, so ask M5GFX to swap the bytes on push.
    d.setSwapBytes(true);
    d.setBrightness(180);
    d.fillScreen(C_BG);
    clear();
    push();
    return d.width() == SCREEN_W && d.height() == SCREEN_H;
}

void Display::push() {
    M5Cardputer.Display.pushImage(0, 0, SCREEN_W, SCREEN_H, fb_);
}

void Display::clear(uint16_t color) {
    for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) fb_[i] = color;
}

void Display::setClip(int x, int y, int w, int h) {
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    clipX_ = x;
    clipY_ = y;
    clipW_ = w;
    clipH_ = h;
}

void Display::resetClip() {
    clipX_ = 0;
    clipY_ = 0;
    clipW_ = SCREEN_W;
    clipH_ = SCREEN_H;
}

void Display::pixel(int x, int y, uint16_t color) {
    if (!inClip(x, y)) return;
    fb_[y * SCREEN_W + x] = color;
}

void Display::fillRect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    int x0 = x < clipX_ ? clipX_ : x;
    int y0 = y < clipY_ ? clipY_ : y;
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > clipX_ + clipW_) x1 = clipX_ + clipW_;
    if (y1 > clipY_ + clipH_) y1 = clipY_ + clipH_;
    if (x0 >= x1 || y0 >= y1) return;
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t* row = &fb_[yy * SCREEN_W];
        for (int xx = x0; xx < x1; ++xx) row[xx] = color;
    }
}

static int cornerInset(int i, int h, int r) {
    if (r <= 0) return 0;
    if (r > h / 2) r = h / 2;
    float dy;
    if (i < r) {
        dy = (float)(r - i) - 0.5f;
    } else if (i >= h - r) {
        dy = (float)(i - (h - r)) + 0.5f;
    } else {
        return 0;
    }
    float inner = (float)(r * r) - dy * dy;
    if (inner < 0) inner = 0;
    int inset = (int)lroundf((float)r - sqrtf(inner));
    if (inset < 0) inset = 0;
    return inset;
}

void Display::fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    if (r <= 0) {
        fillRect(x, y, w, h, color);
        return;
    }
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    for (int i = 0; i < h; ++i) {
        int inset = cornerInset(i, h, r);
        int ww = w - 2 * inset;
        if (ww > 0) fillRect(x + inset, y + i, ww, 1, color);
    }
}

void Display::fillCircle(int cx, int cy, int r, uint16_t color) {
    if (r < 0) return;
    if (r == 0) {
        pixel(cx, cy, color);
        return;
    }
    for (int dy = -r; dy <= r; ++dy) {
        int dx = (int)floorf(sqrtf((float)(r * r - dy * dy)));
        fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, color);
    }
}

void Display::fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
    // Sort by y ascending
    if (y1 < y0) { int t; t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y2 < y0) { int t; t = x0; x0 = x2; x2 = t; t = y0; y0 = y2; y2 = t; }
    if (y1 > y2) { int t; t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }

    int yStart = y0 < clipY_ ? clipY_ : y0;
    int yEnd = y2 > clipY_ + clipH_ - 1 ? clipY_ + clipH_ - 1 : y2;
    if (yStart > yEnd) return;

    if (y0 == y2) {
        int xa = x0 < x2 ? x0 : x2;
        int xb = x0 < x2 ? x2 : x0;
        fillRect(xa, y0, xb - xa + 1, 1, color);
        return;
    }
    for (int y = yStart; y <= yEnd; ++y) {
        float t1 = (float)(y - y0) / (float)(y2 - y0);
        int xa = x0 + (int)lroundf((float)(x2 - x0) * t1);
        int xb;
        if (y <= y1) {
            if (y1 == y0) {
                xb = x1;
            } else {
                float t2 = (float)(y - y0) / (float)(y1 - y0);
                xb = x0 + (int)lroundf((float)(x1 - x0) * t2);
            }
        } else {
            if (y2 == y1) {
                xb = x1;
            } else {
                float t3 = (float)(y - y1) / (float)(y2 - y1);
                xb = x1 + (int)lroundf((float)(x2 - x1) * t3);
            }
        }
        int xl = xa < xb ? xa : xb;
        int xr = xa < xb ? xb : xa;
        fillRect(xl, y, xr - xl + 1, 1, color);
    }
}

void Display::drawLine(int x0, int y0, int x1, int y1, uint16_t color) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int Display::utf8Next(const char* s, uint32_t& cp) {
    const uint8_t* p = (const uint8_t*)s;
    uint8_t c = p[0];
    if (c < 0x80) {
        cp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0 && p[1]) {
        cp = ((uint32_t)(c & 0x1F) << 6) | (p[1] & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && p[1] && p[2]) {
        cp = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
        cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) |
             ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        return 4;
    }
    cp = '?';
    return 1;
}

int Display::utf8Length(const char* s) {
    int n = 0;
    while (*s) {
        uint32_t cp;
        int k = utf8Next(s, cp);
        s += k;
        ++n;
    }
    return n;
}

const Glyph* Display::findGlyph(const Font& font, uint32_t cp) const {
    uint16_t lo = 0, hi = font.count;
    while (lo < hi) {
        uint16_t mid = (lo + hi) / 2;
        uint16_t mcp = font.glyphs[mid].cp;
        if (mcp == cp) return &font.glyphs[mid];
        if (mcp < cp) lo = mid + 1;
        else hi = mid;
    }
    // Fallback to '?'
    return findGlyph(font, '?');
}

int Display::advance(const Font& font, uint32_t cp) const {
    const Glyph* g = findGlyph(font, cp);
    return g ? g->adv : 0;
}

int Display::textWidthN(const char* s, int n, const Font& font) const {
    int w = 0;
    int pos = 0;
    while (s[pos] && (n < 0 || pos < n)) {
        uint32_t cp;
        int k = utf8Next(s + pos, cp);
        pos += k;
        w += advance(font, cp);
    }
    return w;
}

int Display::textWidth(const char* s, const Font& font) const {
    return textWidthN(s, -1, font);
}

void Display::blendPixel(int x, int y, uint16_t fg, uint8_t a) {
    if (!inClip(x, y) || a == 0) return;
    uint16_t& dst = fb_[y * SCREEN_W + x];
    if (a >= 15) {
        dst = fg;
        return;
    }
    int br = (dst >> 11) & 0x1F;
    int bg = (dst >> 5) & 0x3F;
    int bb = dst & 0x1F;
    int fr = (fg >> 11) & 0x1F;
    int fgc = (fg >> 5) & 0x3F;
    int fb = fg & 0x1F;
    int r = br + ((fr - br) * a) / 15;
    int g = bg + ((fgc - bg) * a) / 15;
    int b = bb + ((fb - bb) * a) / 15;
    dst = (uint16_t)((r << 11) | (g << 5) | b);
}

int Display::drawTextN(int x, int y, const char* s, int n, const Font& font, uint16_t color) {
    int cursor = x;
    int pos = 0;
    while (s[pos] && (n < 0 || pos < n)) {
        uint32_t cp;
        int k = utf8Next(s + pos, cp);
        pos += k;
        const Glyph* g = findGlyph(font, cp);
        if (!g) continue;
        if (g->w > 0 && g->h > 0) {
            int gx = cursor + g->xoff;
            int gy = y + g->yoff;
            for (int row = 0; row < g->h; ++row) {
                int py = gy + row;
                if (py < clipY_ || py >= clipY_ + clipH_) continue;
                for (int col = 0; col < g->w; ++col) {
                    int px = gx + col;
                    if (px < clipX_ || px >= clipX_ + clipW_) continue;
                    uint32_t idx = (uint32_t)g->offset + (uint32_t)row * g->w + col;
                    uint8_t byte = font.data[idx >> 1];
                    uint8_t a = (idx & 1) ? (byte & 0x0F) : (byte >> 4);
                    if (a) blendPixel(px, py, color, a);
                }
            }
        }
        cursor += g->adv;
    }
    return cursor;
}

int Display::drawTextEllipsis(int x, int y, int maxWidth, const char* s, const Font& font,
                              uint16_t color) {
    if (maxWidth <= 0) return x;
    if (textWidth(s, font) <= maxWidth) return drawTextN(x, y, s, -1, font, color);

    static const char ELL[] = "\xE2\x80\xA6";  // …
    int ellW = textWidth(ELL, font);
    int limit = maxWidth - ellW;
    if (limit < 0) limit = 0;

    int used = 0, pos = 0, lastGood = 0;
    while (s[pos]) {
        uint32_t cp;
        int k = utf8Next(s + pos, cp);
        int w = advance(font, cp);
        if (used + w > limit) break;
        used += w;
        pos += k;
        lastGood = pos;
    }
    int endX = drawTextN(x, y, s, lastGood, font, color);
    if (ellW > 0 && lastGood < (int)strlen(s)) endX = drawTextN(endX, y, ELL, -1, font, color);
    return endX;
}

int Display::drawTextRight(int xRight, int y, const char* s, const Font& font, uint16_t color) {
    int w = textWidth(s, font);
    return drawTextN(xRight - w, y, s, -1, font, color);
}

}  // namespace llm5
