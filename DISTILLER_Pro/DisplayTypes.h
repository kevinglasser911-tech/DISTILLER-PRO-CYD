#pragma once
#include <stdint.h>

// Тип должен быть известен до автогенерируемых Arduino IDE прототипов .ino.
// Если оставить struct CardBox внутри .ino, сборщик может вставить прототипы
// drawChannelFrame(CardBox, ...) выше объявления struct и прервать компиляцию.
struct CardBox {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

// Declared here so automatically generated Arduino prototypes know the enum.
enum DeferredPagePaint : uint8_t { PAINT_NONE, PAINT_MENU, PAINT_SUBMENU, PAINT_DISPLAY,
                                   PAINT_BATTERY, PAINT_CHANNEL, PAINT_DISPLAY_GROUP, PAINT_DISPLAY_CHOICE };
