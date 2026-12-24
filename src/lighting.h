#pragma once
#include "predict.h"
#include "color.h"

enum rp_mode { RP_DARK, RP_ON, RP_OFF, RP_PREDICTION };
struct rp_frame {
    enum rp_mode mode;
    struct rp_hint hint;
    bool tab;
};

int rp_led(char key);
void rp_paint(struct rrgb *pixels, uint16_t count, uint8_t value, struct rp_frame frame);
