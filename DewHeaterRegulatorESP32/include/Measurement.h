#pragma once

#include <cstdint>

struct Measurement
{
    uint32_t timestamp;
    float temperature;
    float humidity;
};

static_assert(sizeof(Measurement) == 12);