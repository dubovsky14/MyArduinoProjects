
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_SSD1306.h>

#include "TimeSeriesBuffer.h"
#include "Measurement.h"
#include "WifiConnectionsManager.h"
#include "WebServerCode.h"


#include "utils.h"

#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <limits>
#include <mutex>


TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> measurement_buffer(BUFFER_SIZE); // 2 channels: temperature and humidity

AsyncWebServer server(80);
AsyncEventSource events("/events");
WebServer web_server(&server);

Adafruit_AHTX0 aht;

// Replace with your network credentials
const std::string ssid     = "ESP32-Access-Point";
const std::string password = "123456789";

const int g_measurement_interval_ms = 100;

std::array<unsigned char, 3> g_output_pin_numbers = {25, 26, 27};
std::array<unsigned char, 3> g_output_pin_states = {0, 0, 0};
const int32_t g_output_voltage_pins_size = g_output_pin_numbers.size();


const int32_t g_button_output_switch_index     = 4;
const int32_t g_button_voltage_increase_index  = 2;
const int32_t g_button_voltage_decrease_index  = 15;

std::array<unsigned char, 3> g_output_leds_indices = {14, 12, 13};
int32_t g_current_output_pin = 0;   // 3 = show current, voltage and total charge
int32_t g_last_change_time = 0;
const int32_t g_max_output = 100;

bool little_fs_initialized = false;

Adafruit_SSD1306 g_display(OLED_WIDTH, OLED_HEIGHT);
std::unique_ptr<WifiConnectionsManager> g_network_manager = nullptr;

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

        std::vector<std::string> messages   =   {
                std::to_string(measurement[0]).substr(0,5) + " C",
                std::to_string(measurement[1]).substr(0,5) + " %",
                get_time_string(millis()),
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

        // Thread-safe insertion
        measurement_buffer.push(measurement, millis());

        // Send the new measurement to connected browsers
        char json[128];

        snprintf(
            json,
            sizeof(json),
            "{\"time\":%.3f,\"temperature\":%.3f,\"humidity\":%.3f}",
            millis() / 1000.0,
            measurement[0],
            measurement[1]
        );

        events.send(json, "measurement");
        Serial.println(json);

        vTaskDelayUntil(&lastWakeTime, period);
    }
}

void setup()
{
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

    g_network_manager = std::make_unique<WifiConnectionsManager>(
        "/network_config.txt",
        ssid,
        password
    );

    g_network_manager->initialize_connection();
    web_server.set_network_manager(g_network_manager.get());
    web_server.set_measurements_buffer(&measurement_buffer);

    std::string current_ssid, current_ip_address;
    g_network_manager->get_connection_info(&current_ssid, &current_ip_address);
    Serial.print("Current SSID: ");
    Serial.println(current_ssid.c_str());
    Serial.print("Current IP address: ");
    Serial.println(current_ip_address.c_str());


    server.on(
        "/api/measurement",
        HTTP_GET,
        [](AsyncWebServerRequest *request) {

            std::array<float, MEASUREMENT_CHANNELS> measurement;
            uint32_t time;

            if (!measurement_buffer.latest(&measurement, &time)) {

                request->send(
                    503,
                    "text/plain",
                    "No measurements available"
                );

                return;
            }

            char json[128];

            snprintf(
                json,
                sizeof(json),
                "{\"time\":%.3f,\"temperature\":%.3f,\"humidity\":%.3f}",
                time / 1000.0,
                measurement[0],
                measurement[1]
            );

            request->send(
                200,
                "application/json",
                json
            );
        }
    );

    server.addHandler(&events);


    auto output_control_lambda = [](AsyncWebServerRequest *request) {
        String output_states = "";
        for (size_t i = 0; i < g_output_pin_states.size(); ++i) {
            output_states += "Output " + String(i) + ": " + String(g_output_pin_states[i]) + "<br>";
        }
        request->send(
                LittleFS,
                "/www/html/output_control.html",
                "text/html",
                false,
                [output_states](const String &key) -> String {
                    if (key == "HEADER") {
                        return WebServer::get_header();
                    }
                    if (key == "FOOTER") {
                        return WebServer::get_footer();
                    }
                    if (key == "OUTPUT_0") {
                        return String(g_output_pin_states[0]);
                    }
                    if (key == "OUTPUT_1") {
                        return String(g_output_pin_states[1]);
                    }
                    if (key == "OUTPUT_2") {
                        return String(g_output_pin_states[2]);
                    }
                    return String();
                }
        );
    };

    server.on("/set_output_voltage_post", HTTP_POST, [output_control_lambda](AsyncWebServerRequest *request) {
        for (unsigned int i_output = 0; i_output < g_output_pin_states.size(); i_output++)  {
            if (request->hasParam("output_" + String(i_output), true)) {
                int output_value = request->getParam("output_" + String(i_output), true)->value().toInt();
                if (output_value < 0)   output_value = 0;
                if (output_value > 100) output_value = 100;
                g_output_pin_states[i_output] = output_value;
            }
        }
        update_output_pins();
        output_control_lambda(request);
        //request->send(400, "text/plain", "Invalid parameters");
    });

    server.on("/output_control", HTTP_GET, output_control_lambda);

    server.onNotFound(
        [](AsyncWebServerRequest *request) {
            request->send(404, "text/plain", "Not found");
        }
    );

    web_server.initialize();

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

    // put your setup code here, to run once:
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

    delay(200);
}
