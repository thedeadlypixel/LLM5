// LLM5 - Cardputer keyboard event layer
#include "input.h"

#include <M5Cardputer.h>

namespace llm5 {

namespace {

uint8_t mappedNav(char c) {
    switch (c) {
        case ';': return 1;  // up
        case '.': return 2;  // down
        case ',': return 3;  // left
        case '/': return 4;  // right
        case '`': return 5;  // back / esc
        default: return 0;
    }
}

void applyNav(KeyEvent& ev, uint8_t nav) {
    switch (nav) {
        case 1: ev.up = true; break;
        case 2: ev.down = true; break;
        case 3: ev.left = true; break;
        case 4: ev.right = true; break;
        case 5: ev.back = true; break;
        default: break;
    }
}

}  // namespace

KeyEvent KeyInput::poll(bool textMode) {
    KeyEvent ev;
    Keyboard_Class::KeysState& st = M5Cardputer.Keyboard.keysState();

    // Multiset difference: chars held now that were not held in the previous snapshot.
    std::vector<char> newChars;
    std::vector<char> old = prev_.word;
    for (char c : st.word) {
        bool found = false;
        for (size_t i = 0; i < old.size(); ++i) {
            if (old[i] == c) {
                old.erase(old.begin() + i);
                found = true;
                break;
            }
        }
        if (!found) newChars.push_back(c);
    }

    bool fn = st.fn;
    ev.fn = fn;

    for (char c : newChars) {
        if (fn) {
            uint8_t nav = mappedNav(c);
            if (nav) applyNav(ev, nav);
            // other Fn-layer keys (F1..F12) are ignored for now
        } else if (textMode) {
            if ((uint8_t)c >= 0x20 && (uint8_t)c <= 0x7E) ev.text += c;
        } else {
            uint8_t nav = mappedNav(c);
            if (nav) {
                applyNav(ev, nav);
            } else if (c == ' ') {
                ev.enter = true;
            } else if ((uint8_t)c >= 0x20 && (uint8_t)c <= 0x7E) {
                ev.text += c;
            }
        }
    }

    // Rising edges for special keys
    if (st.enter && !prev_.enter) ev.enter = true;
    if (st.del && !prev_.del) ev.del = true;
    if (st.tab && !prev_.tab) ev.tab = true;

    // Auto-repeat for Fn-layer arrows and Backspace in text fields.
    uint8_t held = 0;
    if (fn) {
        for (char c : st.word) {
            uint8_t nav = mappedNav(c);
            if (nav >= 1 && nav <= 4) { held = nav; break; }
        }
    } else if (!textMode) {
        for (char c : st.word) {
            uint8_t nav = mappedNav(c);
            if (nav >= 1 && nav <= 4) { held = nav; break; }
        }
    }
    if (textMode && st.del) held = 6;  // backspace repeat

    uint32_t now = millis();
    if (held) {
        if (held != lastRepeatKey_) {
            lastRepeatKey_ = held;
            repeatStartMs_ = now;
            nextRepeatMs_ = now + 450;
        } else if ((int32_t)(now - nextRepeatMs_) >= 0) {
            if (held == 6) ev.del = true;
            else applyNav(ev, held);
            nextRepeatMs_ = now + 80;
        }
    } else {
        lastRepeatKey_ = 0;
    }

    prev_.valid = true;
    prev_.fn = st.fn;
    prev_.enter = st.enter;
    prev_.del = st.del;
    prev_.tab = st.tab;
    prev_.word = st.word;

    return ev;
}

}  // namespace llm5
