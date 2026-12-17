#include "utils.h"


std::string get_time_string(int time_milis) {
    int time_seconds = time_milis/1000;
    int time_minutes = time_seconds/60;
    int time_hours = time_minutes/60;

    time_seconds %= 60;
    time_minutes %= 60;

    return  ((time_hours >= 10) ? "" : "0") + std::to_string(time_hours) + ":" +
            ((time_minutes >= 10) ? "" : "0") + std::to_string(time_minutes) + ":" +
            ((time_seconds >= 10) ? "" : "0") + std::to_string(time_seconds);
}

void print_messages_to_display(Adafruit_SSD1306 *display, const std::vector<std::string> &message, int text_size) {
    display->clearDisplay();

    display->setTextSize(text_size);
    display->setTextColor(WHITE);
    display->setCursor(0, 0);
    for (const std::string &msg : message) {
        display->println(msg.c_str());
    }
    display->display();
}

std::vector<std::string> split_string(const std::string &str, const std::string &delimiter) {
    std::vector<std::string> result;
    size_t start = 0;
    size_t end = str.find(delimiter);
    while (end != std::string::npos) {
        result.push_back(str.substr(start, end - start));
        start = end + delimiter.length();
        end = str.find(delimiter, start);
    }
    result.push_back(str.substr(start));
    return result;
}

DateTime get_boot_time(RTC_DS3231 *rtc) {
    DateTime now = rtc->now();
    uint32_t uptime_seconds = millis() / 1000;
    DateTime boot_time = now - TimeSpan(uptime_seconds);
    return boot_time;
}