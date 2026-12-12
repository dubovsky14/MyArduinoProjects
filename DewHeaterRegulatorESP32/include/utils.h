#pragma once

#include <string>
#include <vector>
#include <Adafruit_SSD1306.h>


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
