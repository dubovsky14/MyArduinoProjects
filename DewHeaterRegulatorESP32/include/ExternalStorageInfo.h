#pragma once

#include <Arduino.h>

#include <string>
#include <cstdint>
#include <memory>

struct ExternalStorageInfo {
    bool connected = false;
    uint64_t card_size = 0;
    std::string current_log_address;
    std::unique_ptr<File> *log_file = nullptr;
};