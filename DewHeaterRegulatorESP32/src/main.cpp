
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_SSD1306.h>
#include <RTClib.h>
#include "SD.h"
#include "SPI.h"
#include "ADS1X15.h"

#include "TimeSeriesBuffer.h"
#include "Measurement.h"
#include "WifiConnectionsManager.h"
#include "WebServerCode.h"
#include "ExternalStorageInfo.h"
#include "VoltageCurrentMeasurement.h"

#include "utils.h"

#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <limits>
#include <mutex>


TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> measurement_buffer(BUFFER_SIZE);

AsyncWebServer server(80);
AsyncEventSource events("/events");
WebServer web_server(&server);

Adafruit_AHTX0 aht;

const int g_measurement_interval_ms = 1000;
RTC_DS3231 rtc;
DateTime boot_time;

std::unique_ptr<File> g_log_file = nullptr;


const std::array<unsigned char, N_OUTPUTS> g_output_pin_numbers = {25, 26, 27};
std::array<unsigned char, N_OUTPUTS> g_output_pin_states = {0, 0, 0};
const int32_t g_output_voltage_pins_size = g_output_pin_numbers.size();


const int32_t g_button_output_switch_index     = 4;
const int32_t g_button_voltage_increase_index  = 2;
const int32_t g_button_voltage_decrease_index  = 15;

const std::array<unsigned char, N_OUTPUTS> g_output_leds_indices = {14, 12, 13};
int32_t g_current_output_pin = 0;   // 3 = show current, voltage and total charge
int32_t g_last_change_time = 0;
const int32_t g_max_output = 100;

bool little_fs_initialized = false;
ExternalStorageInfo g_external_storage_info;

Adafruit_SSD1306 g_display(OLED_WIDTH, OLED_HEIGHT);
std::unique_ptr<WifiConnectionsManager> g_network_manager = nullptr;



const int32_t g_voltage_pin = 3;    // on ADS1115
const int32_t g_current_pin = 1;    // on ADS1115
const float g_voltage_const = 11;   // voltage divider ratio 1k and 10k resistors
const float g_current_const = -44;  // we measure voltage on 0.25R resistor with the divider 1k and 10k resistors
const float g_resistance_for_current_measurement = 0.25;

ADS1115 g_ads1115 = ADS1115(0x48);
VoltageCurrentMeasurement g_voltage_current_measurement(&g_ads1115, g_voltage_pin, g_current_pin, g_voltage_const, g_current_const, g_resistance_for_current_measurement);
std::mutex g_voltage_current_measurement_mutex;

void switch_output_pin() {
    g_current_output_pin = (g_current_output_pin + 1) % (g_output_voltage_pins_size+2);

    Serial.print("New output pin: ");
    Serial.println(g_current_output_pin);
}

void update_output_pins() {
    for (size_t i = 0; i < g_output_pin_numbers.size(); i++) {
        analogWrite(g_output_pin_numbers[i], (int(g_output_pin_states[i])*255)/100);
    }
}

void decrease_output_voltage() {
    if (g_current_output_pin == g_output_voltage_pins_size) {
        return;
    }
    g_output_pin_states[g_current_output_pin] = (g_output_pin_states[g_current_output_pin] + g_max_output) % (g_max_output+1);
    update_output_pins();
}


void increase_output_voltage() {
    if (g_current_output_pin == g_output_voltage_pins_size) {
        return;
    }
    g_output_pin_states[g_current_output_pin] = (g_output_pin_states[g_current_output_pin] + 1) % (g_max_output+1);
    update_output_pins();
}

void turn_off_all_leds() {
    for (const int32_t i_led : g_output_leds_indices) {
        digitalWrite(i_led, LOW);
    }
    g_display.clearDisplay();
    g_display.display();
}

void update_leds() {
    for (int32_t i_led = 0; i_led < g_output_leds_indices.size(); i_led++) {
        if (i_led == g_current_output_pin)  {
            digitalWrite(g_output_leds_indices[i_led], HIGH);
        }
        else {
            digitalWrite(g_output_leds_indices[i_led], LOW);
        }
    }
    if (g_current_output_pin < g_output_voltage_pins_size) {
        const std::string output_value = std::to_string(g_output_pin_states[g_current_output_pin]) + " %";
        const std::string output_label = "Out. #" + std::to_string(g_current_output_pin + 1);
        print_messages_to_display(&g_display, {output_label, output_value}, 3);
    }
    else if (g_current_output_pin == g_output_voltage_pins_size) {
        std::array<float, MEASUREMENT_CHANNELS> measurement;
        uint32_t time;

        if (!measurement_buffer.latest(&measurement, &time)) {
            return;
        }

        std::scoped_lock lock(g_voltage_current_measurement_mutex);
        std::vector<std::string> messages   =   {
                VoltageCurrentMeasurement::get_message(g_voltage_current_measurement.get_voltage(), "V"),
                VoltageCurrentMeasurement::get_message(g_voltage_current_measurement.get_current(), "A"),
                VoltageCurrentMeasurement::get_message(g_voltage_current_measurement.get_total_charge(), "Ah"),
                get_time_string(millis())
        };
        print_messages_to_display(&g_display, messages, 2);
    }
    else if (g_current_output_pin == g_output_voltage_pins_size + 1) {
        std::string current_ssid, current_ip_address;
        g_network_manager->get_connection_info(&current_ssid, &current_ip_address);
        std::vector<std::string> messages   =   {
                current_ssid,
                std::string("IP: ") + current_ip_address
        };
        print_messages_to_display(&g_display, messages, 2);
    }
}


void measurement_task(void *parameters)  {
    TickType_t lastWakeTime = xTaskGetTickCount();

    const TickType_t period = pdMS_TO_TICKS(g_measurement_interval_ms);
    while (true) {
        sensors_event_t humidity, temp;
        aht.getEvent(&humidity, &temp);

        // Simulated sensor readings
        std::array<float, MEASUREMENT_CHANNELS> measurement;
        measurement[0] = temp.temperature;
        measurement[1] = humidity.relative_humidity;
        {
            std::scoped_lock lock(g_voltage_current_measurement_mutex);
            measurement[2] = g_voltage_current_measurement.get_voltage();
            measurement[3] = g_voltage_current_measurement.get_current();
            measurement[4] = g_voltage_current_measurement.get_total_charge();
        }

        // Thread-safe insertion
        measurement_buffer.push(measurement, millis());

        // Send the new measurement to connected browsers
        char json[128];
        const auto current_time_ms = millis();

        snprintf(
            json,
            sizeof(json),
            "{\"time\":%.3f,\"temperature\":%.3f,\"humidity\":%.3f,\"voltage\":%.3f,\"current\":%.3f,\"charge\":%.3f}",
            current_time_ms / 1000.0,
            measurement[0],
            measurement[1],
            measurement[2],
            measurement[3],
            measurement[4]
        );

        events.send(json, "measurement");
        Serial.println(json);
        Serial.print("RTC lost power: ");
        Serial.println(rtc.lostPower());

        vTaskDelayUntil(&lastWakeTime, period);

        if (g_external_storage_info.connected) {
            File log_file = SD.open(g_external_storage_info.current_log_address.c_str(), FILE_APPEND);
            if (log_file) {
                log_file.printf("%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", current_time_ms / 1000.0, measurement[0], measurement[1], measurement[2], measurement[3], measurement[4]);
                log_file.flush();
                log_file.close();
                Serial.println("Logged measurement to file");
            }
        }
    }
}

void check_network_and_reconnect_if_needed(void *parameters)  {
    TickType_t lastWakeTime = xTaskGetTickCount();

    const TickType_t period = pdMS_TO_TICKS(10'000);

    while (true) {
        vTaskDelayUntil(&lastWakeTime, period);

        if (g_network_manager == nullptr)       continue;
        if (g_network_manager->is_connected())  continue;

        g_network_manager->initialize_connection();
    }
}



ExternalStorageInfo initialize_sd_card() {
    ExternalStorageInfo storage_info;

    if(!SD.begin()){
        Serial.println("Card Mount Failed");
        return storage_info;
    }
    uint8_t cardType = SD.cardType();

    if (cardType == CARD_NONE){
        Serial.println("No SD card attached");
        return storage_info;
    }

    Serial.print("SD Card Type: ");
    if(cardType == CARD_MMC){
        Serial.println("MMC");
    } else if(cardType == CARD_SD){
        Serial.println("SDSC");
    } else if(cardType == CARD_SDHC){
        Serial.println("SDHC");
    } else {
        Serial.println("UNKNOWN");
    }

    uint64_t cardSize = SD.cardSize() / (1024 * 1024);
    Serial.printf("SD Card Size: %lluMB\n", cardSize);

    if (!SD.exists("/logs")) {
        SD.mkdir("/logs");
        Serial.println("Created /logs directory");
    }

    // The problem is that if a file is opened for write, we cannot open it again for read (when serving "download_logs"), so the current log must be stored in a temporary location first
    if (!SD.exists("/temp_logs")) {
        SD.mkdir("/temp_logs");
        Serial.println("Created /temp_logs directory");
    }

    // firstly let's move all current temp logs into the /logs directory
    File temp_logs_dir = SD.open("/temp_logs");
    if (temp_logs_dir) {
        std::vector<String> temp_log_files;
        File temp_log_file = temp_logs_dir.openNextFile();
        while (temp_log_file) {
            String temp_log_name = temp_log_file.name();
            temp_log_files.push_back(temp_log_name);
            temp_log_file = temp_logs_dir.openNextFile();
        }
        for (const String &temp_log_name : temp_log_files) {
            String old_address = "/temp_logs/" + temp_log_name;
            String new_address = "/logs/" + temp_log_name;
            const bool rename_result = SD.rename(old_address.c_str(), new_address.c_str());
            if (!rename_result) {
                Serial.println("Failed to rename " + old_address + " to " + new_address);
            }
            else {
                Serial.println("Renamed " + old_address + " to " + new_address);
            }
        }
    }
    temp_logs_dir.close();

    uint32_t current_time = rtc.now().unixtime();
    const std::string log_file_name = "/temp_logs/log_" + std::to_string(current_time) + ".csv";
    if (!SD.exists(log_file_name.c_str())) {

        File log_file = SD.open(log_file_name.c_str(), FILE_WRITE);
        if (log_file) {
            Serial.println(("Log file created: " + log_file_name).c_str());
        }
        else {
            Serial.println("Failed to create log file");
        }
        if (log_file) {
            log_file.print("#Boot_time: ");
            log_file.println(boot_time.timestamp());
            log_file.println("time_s,temperature,humidity,voltage,current,charge");
        }
    }

    storage_info.connected = true;
    storage_info.card_size = cardSize;
    storage_info.current_log_address = log_file_name;

    return storage_info;
}


void setup()    {
    Serial.begin(115200);

    for (unsigned char pin : g_output_pin_numbers) {
        pinMode(pin, OUTPUT);
        update_output_pins();
    }

    little_fs_initialized = LittleFS.begin();
    if (!little_fs_initialized) {
        Serial.println("LittleFS initialization failed");
    }
    else {
        Serial.println("LittleFS initialized successfully");
    }

    if (! rtc.begin()) {
        Serial.println("Couldn't find RTC");
        Serial.flush();
        while (1) delay(10);
    }

    g_ads1115.begin();
    g_voltage_current_measurement.set_noise_level(0.005, 0.005);
    g_voltage_current_measurement.set_average_time(1'000);

    for (int i = 0; i < 5; ++i) {
        g_voltage_current_measurement.measure();
        delay(210);
    }

    // for some reason rtc.lostPower() keeps returning true even when the RTC has valid time, so we ignore it.
    // I suspect it accounts for the lost of the main power supply, even if battery is still present.

    boot_time = get_boot_time(&rtc);

    g_network_manager = std::make_unique<WifiConnectionsManager>(
        "/wifi/saved_networks.txt",
        "/wifi/ap_config.txt"
    );

    g_network_manager->initialize_connection();
    web_server.set_network_manager(g_network_manager.get());
    web_server.set_measurements_buffer(&measurement_buffer);
    web_server.set_output_pin_states_and_update_function(&g_output_pin_states, update_output_pins);
    web_server.set_rtc(&rtc);
    web_server.set_boot_time_ptr(&boot_time);

    std::string current_ssid, current_ip_address;
    g_network_manager->get_connection_info(&current_ssid, &current_ip_address);
    Serial.print("Current SSID: ");
    Serial.println(current_ssid.c_str());
    Serial.print("Current IP address: ");
    Serial.println(current_ip_address.c_str());

    g_external_storage_info = initialize_sd_card();
    web_server.set_external_storage_info(g_external_storage_info);
    web_server.set_access_point_setting_callback(
        [](const std::string &ssid, const std::string &password) {
            g_network_manager->set_access_point_ssid_and_password(ssid, password);
        }
    );

    web_server.initialize();

    server.addHandler(&events);
    server.begin();

    if (!aht.begin()) {
        Serial.println("Could not find a valid AHT sensor, check wiring!");

        delay(1000);
    }
    else {
        Serial.println("AHT sensor initialized successfully");
    }

    if (xTaskCreate(
            measurement_task,
            "Measurement",
            4096,
            nullptr,
            1,
            nullptr
        ) != pdPASS) {

        Serial.println("Failed to create measurement task");
    }

    if (xTaskCreate(
            check_network_and_reconnect_if_needed,
            "Connection monitoring",
            4096,
            nullptr,
            1,
            nullptr
        ) != pdPASS) {

        Serial.println("Failed to create connection monitoring task");
    }


    pinMode(g_button_output_switch_index, INPUT);
    pinMode(g_button_voltage_increase_index, INPUT);
    pinMode(g_button_voltage_decrease_index, INPUT);

    for (const int32_t i_led : g_output_leds_indices) {
        pinMode(i_led, OUTPUT);
        digitalWrite(i_led, HIGH);
    }

    g_display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
    print_messages_to_display(&g_display, {"Hello"}, 3);

    delay(1000);
}

void loop()     {

    if (millis() - g_last_change_time > 15000 && g_current_output_pin < g_output_voltage_pins_size) {
        turn_off_all_leds();
    }
    else {
        update_leds();
    }

    auto process_button_signal = [](int32_t button_index, void (*action)()) {
        bool button_pressed = false;
        if (digitalRead(button_index) == HIGH) {
            button_pressed = true;
            delay(50);
        }
        if (button_pressed && digitalRead(button_index) == HIGH) {  // breadboard is too small, I can't fit a capacitor there :D
            action();
            update_leds();
            g_last_change_time = millis();
        }
    };

    process_button_signal(g_button_output_switch_index, switch_output_pin);
    process_button_signal(g_button_voltage_increase_index, increase_output_voltage);
    process_button_signal(g_button_voltage_decrease_index, decrease_output_voltage);

    {
        std::scoped_lock lock(g_voltage_current_measurement_mutex);
        g_voltage_current_measurement.measure();
    }

    delay(100);
}
