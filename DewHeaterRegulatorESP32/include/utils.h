#pragma once

#include <string>
#include <vector>
#include <Adafruit_SSD1306.h>
#include <RTClib.h>

#define N_OUTPUTS 3
#define BUFFER_SIZE 600
#define MEASUREMENT_CHANNELS 5 // temperature, humidity, voltage, current, charge

#define OLED_WIDTH 128
#define OLED_HEIGHT 64

#define OLED_ADDR   0x3C


std::string get_time_string(int time_milis);

void print_messages_to_display(Adafruit_SSD1306 *display, const std::vector<std::string> &message, int text_size);

std::vector<std::string> split_string(const std::string &str, const std::string &delimiter);

DateTime get_boot_time(RTC_DS3231 *rtc);