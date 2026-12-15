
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

#include "utils.h"

#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <limits>
#include <mutex>

#define BUFFER_SIZE 1000
#define MEASUREMENT_CHANNELS 2

#define OLED_WIDTH 128
#define OLED_HEIGHT 64

#define OLED_ADDR   0x3C

TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> measurement_buffer(BUFFER_SIZE); // 2 channels: temperature and humidity

AsyncWebServer server(80);
AsyncEventSource events("/events");

Adafruit_AHTX0 aht;

IPAddress local_IP(192, 168, 10, 1);
IPAddress gateway(192, 168, 10, 1);
IPAddress subnet(255, 255, 255, 0);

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

String get_header() {
    String header;
    File file = LittleFS.open("/www/html/header.html", "r");
    if (file) {
        while (file.available()) {
            header += char(file.read());
        }
        file.close();
    }
    return header;
}

String get_footer() {
    String footer;
    File file = LittleFS.open("/www/html/footer.html", "r");
    if (file) {
        while (file.available()) {
            footer += char(file.read());
        }
        file.close();
    }
    return footer;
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

    server.serveStatic("/www/", LittleFS, "/www/");
    server.serveStatic("/network_config.txt", LittleFS, "/network_config.txt");

    server.on("/", HTTP_GET,
        [](AsyncWebServerRequest *request) {
            std::shared_ptr<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>> frozen_buffer = std::make_shared<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>>(measurement_buffer.get_frozen());

            request->send(
                LittleFS,
                "/www/html/index.html",
                "text/html",
                false,
                [frozen_buffer](const String &key) -> String {
                    if (key == "HEADER") {
                        return get_header();
                    }
                    if (key == "FOOTER") {
                        return get_footer();
                    }

                    const TimeSeriesBuffer<float, MEASUREMENT_CHANNELS>& buffer = frozen_buffer->get_buffer();
                    const int current_size = buffer.size();
                    if (key == "TIME") {
                        String time_string = "[";
                        for (size_t i = 0; i < current_size; ++i) {
                            if (i > 0) {
                                time_string += ",";
                            }
                            time_string += String(buffer.get_time_at_index(i) / 1000.0);
                        }
                        time_string += "]";
                        return time_string;
                    }
                    if (key == "TEMPERATURE") {
                        String temperature_string = "[";
                        for (size_t i = 0; i < current_size; ++i) {
                            if (i > 0) {
                                temperature_string += ",";
                            }
                            temperature_string += String(buffer.get_data_at_index(i)[0]);
                        }
                        temperature_string += "]";
                        return temperature_string;
                    }
                    if (key == "HUMIDITY") {
                        String humidity_string = "[";
                        for (size_t i = 0; i < current_size; ++i) {
                            if (i > 0) {
                                humidity_string += ",";
                            }
                            humidity_string += String(buffer.get_data_at_index(i)[1]);
                        }
                        humidity_string += "]";
                        return humidity_string;
                    }
                    return String();
                }
            );
        }
    );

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
                        return get_header();
                    }
                    if (key == "FOOTER") {
                        return get_footer();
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

    server.on("/add_network_info_post", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
            String ssid = request->getParam("ssid", true)->value();
            String password = request->getParam("password", true)->value();
            if (g_network_manager) {
                g_network_manager->add_network(ssid.c_str(), password.c_str(), true);
                g_network_manager->update_storage();
            }
        }
        request->send(200, "text/plain", "Network added");
    });

    server.on("/change_password_post", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
            String ssid = request->getParam("ssid", true)->value();
            String password = request->getParam("password", true)->value();
            if (g_network_manager) {
                g_network_manager->change_password(ssid.c_str(), password.c_str());
                g_network_manager->update_storage();
            }
        }
        request->send(200, "text/plain", "Password changed");
    });

    server.on("/reorder_networks", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (g_network_manager) {
            std::vector<std::string> ssids;
            std::vector<bool> should_connect;
            if (request->hasParam("ssids", true)) {
                ssids = split_string(request->getParam("ssids", true)->value().c_str(), ",");
            }
            if (request->hasParam("should_connect", true)) {
                std::vector<std::string> should_connect_strs = split_string(request->getParam("should_connect", true)->value().c_str(), ",");
                for (const auto &str : should_connect_strs) {
                    should_connect.push_back(str == "true");
                }
            }
            g_network_manager->reorder_networks(ssids, should_connect);
            g_network_manager->update_storage();
        }
        request->send(200, "text/plain", "Networks reordered");
    });

    auto add_simple_page = [](const std::string &path) {
        server.on(path.c_str(), HTTP_GET, [path](AsyncWebServerRequest *request) {
            request->send(LittleFS, ("/www/html" + path + ".html").c_str(), "text/html", false, [](const String &key) -> String {
                if (key == "HEADER") {
                    return get_header();
                }
                if (key == "FOOTER") {
                    return get_footer();
                }
                return String();
            });
        });
    };


    server.on("/saved_networks", HTTP_GET, [](AsyncWebServerRequest *request) {
        const std::vector<SavedNetwork> saved_networks = g_network_manager ? g_network_manager->get_saved_networks() : std::vector<SavedNetwork>();
        request->send(LittleFS, "/www/html/saved_networks.html", "text/html", false, [saved_networks](const String &key) -> String {
            if (key == "HEADER") {
                return get_header();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "NETWORKS_NAMES") {
                String networks_names_str;
                for (const auto &network : saved_networks) {
                    if (!networks_names_str.isEmpty()) {
                        networks_names_str += ",";
                    }
                    networks_names_str += "\"" + String(network.ssid.c_str()) + "\"";
                }
                return networks_names_str;
            }
            if (key == "NETWORKS_SHOULD_CONNECT") {
                String networks_should_connect_str;
                for (const auto &network : saved_networks) {
                    if (!networks_should_connect_str.isEmpty()) {
                        networks_should_connect_str += ",";
                    }
                    networks_should_connect_str += network.should_connect ? "true" : "false";
                }
                return networks_should_connect_str;
            }
            return String();
        });
    });



    add_simple_page("/add_network");

    server.on("/output_control", HTTP_GET, output_control_lambda);

    server.onNotFound(
        [](AsyncWebServerRequest *request) {
            request->send(404, "text/plain", "Not found");
        }
    );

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
