
#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <Adafruit_AHTX0.h>

#include "CircularBuffer.h"
#include "Measurement.h"

#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <memory>

CircularBuffer<Measurement, 3600> measurement_buffer;

AsyncWebServer server(80);
AsyncEventSource events("/events");

Adafruit_AHTX0 aht;

IPAddress local_IP(192, 168, 10, 1);
IPAddress gateway(192, 168, 10, 1);
IPAddress subnet(255, 255, 255, 0);

// Replace with your network credentials
const char* ssid     = "ESP32-Access-Point";
const char* password = "123456789";

void measurementTask(void *parameters)
{
    TickType_t lastWakeTime = xTaskGetTickCount();

    const TickType_t period = pdMS_TO_TICKS(100);

    while (true) {

        Measurement measurement;

        measurement.timestamp = millis();
        sensors_event_t humidity, temp;
        aht.getEvent(&humidity, &temp);

        // Simulated sensor readings
        measurement.temperature = temp.temperature;

        measurement.humidity = humidity.relative_humidity;

        // Thread-safe insertion
        measurement_buffer.push(measurement);

        // Send the new measurement to connected browsers
        char json[128];

        snprintf(
            json,
            sizeof(json),
            "{\"time\":%.3f,\"temperature\":%.3f,\"humidity\":%.3f}",
            measurement.timestamp / 1000.0,
            measurement.temperature,
            measurement.humidity
        );

        events.send(json, "measurement");
        Serial.println(json);

        vTaskDelayUntil(&lastWakeTime, period);
    }
}

void setup()
{
    Serial.begin(115200);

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

            Measurement measurement;

            if (!measurement_buffer.latest(&measurement)) {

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
                measurement.timestamp / 1000.0,
                measurement.temperature,
                measurement.humidity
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

    //server.serveStatic("/", LittleFS, "/")
    //      .setDefaultFile("index.html");

    server.on("/", HTTP_GET,
        [](AsyncWebServerRequest *request) {
            const std::vector<Measurement> measurements = measurement_buffer.get_latest_n();
            std::string time_string = "[";
            std::string temperature_string = "[";
            std::string humidity_string = "[";

            for (size_t i = 0; i < measurements.size(); ++i) {
                if (i > 0) {
                    time_string += ",";
                    temperature_string += ",";
                    humidity_string += ",";
                }
                time_string += std::to_string(measurements[i].timestamp / 1000.0);
                temperature_string += std::to_string(measurements[i].temperature);
                humidity_string += std::to_string(measurements[i].humidity);
            }

            time_string += "]";
            temperature_string += "]";
            humidity_string += "]";

            Serial.print("Size of time string: ");
            Serial.println(time_string.size());

            Serial.print("Size of temperature string: ");
            Serial.println(temperature_string.size());

            Serial.print("Size of humidity string: ");
            Serial.println(humidity_string.size());

            std::shared_ptr<std::map<String, std::string>> variables = std::make_shared<std::map<String, std::string>>();
            (*variables)["TIME"] = std::move(time_string);
            (*variables)["TEMPERATURE"] = std::move(temperature_string);
            (*variables)["HUMIDITY"] = std::move(humidity_string);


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
                [variables](const String &key) -> String {

                    auto it = variables->find(key);

                    if (it != variables->end()) {
                        Serial.print("Found variable: ");
                        Serial.println(it->first);
                        Serial.print("Size: ");
                        Serial.println(it->second.length());
                        return String(it->second.c_str());
                    }

                    Serial.print("Unknown variable: ");
                    Serial.println(key);

                    Serial.println("Available variables:");
                    for (const auto &pair : *variables) {
                        Serial.println(pair.first);
                    }
                    return String();
                }
            );
        }
    );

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
