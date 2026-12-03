#include <Arduino.h>
#include "ui/menu.h"

extern void hal_esp32_init(void);
extern void hal_esp32_poll_inputs(void);

void setup() {
    Serial.begin(115200);
    hal_esp32_init();
    os_init();
}

void loop() {
    hal_esp32_poll_inputs();
    os_tick((uint32_t)millis());
    delay(16);
}
