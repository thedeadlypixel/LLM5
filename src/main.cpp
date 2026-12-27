#include <M5Cardputer.h>

#include "app.h"

static llm5::App g_app;

void setup() {
    Serial.begin(115200);  // keep the USB serial port visible while LLM5 runs
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    g_app.begin();
}

void loop() {
    M5Cardputer.update();
    g_app.update();
    delay(1);
}
