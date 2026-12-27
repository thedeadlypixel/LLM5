// LLM5 - Cardputer keyboard event layer (including Fn-layer arrows and Esc)
#pragma once
#include <Arduino.h>
#include <vector>

namespace llm5 {

struct KeyEvent {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool enter = false;
    bool back = false;   // Fn+` / Escape, or Backspace on menus
    bool del = false;    // Backspace in text fields
    bool tab = false;
    bool fn = false;
    String text;         // printable ASCII typed this poll

    bool any() const {
        return up || down || left || right || enter || back || del || tab || text.length() > 0;
    }
};

class KeyInput {
public:
    // Call after M5Cardputer.update(). textMode=true: printable keys go to text;
    // Fn-layer arrows still scroll and Fn+` still goes back.
    KeyEvent poll(bool textMode);

private:
    struct Snapshot {
        bool valid = false;
        bool fn = false;
        bool enter = false;
        bool del = false;
        bool tab = false;
        std::vector<char> word;
    } prev_;

    uint8_t lastRepeatKey_ = 0;
    uint32_t repeatStartMs_ = 0;
    uint32_t nextRepeatMs_ = 0;
};

}  // namespace llm5
