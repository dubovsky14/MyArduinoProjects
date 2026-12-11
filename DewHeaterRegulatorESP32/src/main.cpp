
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Adafruit_AHTX0.h>

#include "TimeSeriesBuffer.h"
#include "Measurement.h"

#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <limits>

#define BUFFER_SIZE 1000
#define MEASUREMENT_CHANNELS 2

TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> measurement_buffer(BUFFER_SIZE); // 2 channels: temperature and humidity

AsyncWebServer server(80);
AsyncEventSource events("/events");

Adafruit_AHTX0 aht;

IPAddress local_IP(192, 168, 10, 1);
IPAddress gateway(192, 168, 10, 1);
IPAddress subnet(255, 255, 255, 0);

// Replace with your network credentials
const char* ssid     = "ESP32-Access-Point";
const char* password = "123456789";

const int g_measurement_interval_ms = 100;

std::array<unsigned char, 3> g_output_pin_numbers = {25, 26, 27};
std::array<unsigned char, 3> g_output_pin_states = {0, 0, 0};

void update_output_pins() {
    for (size_t i = 0; i < g_output_pin_numbers.size(); i++) {
        analogWrite(g_output_pin_numbers[i], (int(g_output_pin_states[i])*255)/100);
    }
}

void measurementTask(void *parameters)
{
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

    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(local_IP, gateway, subnet);
    WiFi.softAP(ssid, password);

    IPAddress IP = WiFi.softAPIP();
    Serial.print("AP IP address: ");
    Serial.println(IP);

    if (!LittleFS.begin()) {
        Serial.println("LittleFS initialization failed");
        //return;
    }
    else {
        Serial.println("LittleFS initialized successfully");
    }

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

    server.serveStatic("/", LittleFS, "/");

    server.on("/", HTTP_GET,
        [](AsyncWebServerRequest *request) {
            std::shared_ptr<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>> frozen_buffer = std::make_shared<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>>(measurement_buffer.get_frozen());

            Serial.print("Current memory available: ");
            Serial.println(ESP.getFreeHeap());
            Serial.print("Minimum memory available: ");
            Serial.println(ESP.getMinFreeHeap());
            Serial.print("Maximum heap memory allocated: ");
            Serial.println(ESP.getMaxAllocHeap());

            request->send(
                LittleFS,
                "/index.html",
                "text/html",
                false,
                [frozen_buffer](const String &key) -> String {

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
                "/output_control.html",
                "text/html",
                false,
                [output_states](const String &key) -> String {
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

    server.begin();

    if (!aht.begin()) {
        Serial.println("Could not find a valid AHT sensor, check wiring!");

        delay(1000);
    }
    else {
        Serial.println("AHT sensor initialized successfully");
    }

    if (xTaskCreate(
            measurementTask,
            "Measurement",
            4096,
            nullptr,
            1,
            nullptr
        ) != pdPASS) {

        Serial.println("Failed to create measurement task");
    }
}

void loop()
{
    delay(1000);
    Serial.println("Looping...");
}
