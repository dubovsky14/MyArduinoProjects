#include <Arduino.h>
#include <LittleFS.h>
#include <SD.h>

#include <algorithm>

#include "WebServerCode.h"

void WebServer::initialize() {
    if (m_server == nullptr) {
        Serial.println("Server is not initialized");
        return;
    }
    if (m_network_manager == nullptr) {
        Serial.println("Network manager is not initialized");
        return;
    }
    if (m_output_pin_states == nullptr) {
        Serial.println("Output pin states are not initialized");
        return;
    }
    if (m_update_output_pins_function == nullptr) {
        Serial.println("Update output pins function is not initialized");
        return;
    }
    if (m_boot_time == nullptr) {
        Serial.println("Boot time is not set");
        return;
    }

    m_server->serveStatic("/favicon.ico", LittleFS, "/www/images/favicon.ico");
    m_server->serveStatic("/www/", LittleFS, "/www/");
    m_server->serveStatic("/network_config.txt", LittleFS, "/network_config.txt");


    add_index_page();

    add_output_control_page();
    add_saved_networks_page();
    add_networks_managements();
    add_measurements_api();
    add_settings_page();
    add_download_logs_page();

    add_simple_page("/add_network");
    add_simple_page("/settings");
    add_access_point_page();
    add_diagnostics_page();

    add_not_found_page();

    if (m_external_storage_info.connected) {
        m_server->serveStatic("/logs/", SD, "/logs/");
    }
}


String WebServer::get_template_content(const String &template_path) {
    String content;
    File file = LittleFS.open(template_path, "r");
    if (file) {
        while (file.available()) {
            content += char(file.read());
        }
        file.close();
    }
    return content;
}

String WebServer::get_header() {
    return get_template_content("/www/html/header.html");
}

String WebServer::get_footer() {
    return get_template_content("/www/html/footer.html");
}

String WebServer::get_header_settings() {
    return get_template_content("/www/html/header_settings.html");
}


void WebServer::add_index_page() {
    m_server->on("/", HTTP_GET,
        [this](AsyncWebServerRequest *request) {
            std::shared_ptr<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>> frozen_buffer = std::make_shared<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>>(m_measurements_buffer->get_frozen());
            request->send(
                LittleFS,
                "/www/html/index.html",
                "text/html",
                false,
                [frozen_buffer, this](const String &key) -> String {
                    if (key == "HEADER") {
                        return WebServer::get_header();
                    }
                    if (key == "HEADER_SETTINGS") {
                        return WebServer::get_header_settings();
                    }
                    if (key == "FOOTER") {
                        return WebServer::get_footer();
                    }
                    if (key == "BOOT_TIME_UNIX") {
                        return String(m_boot_time->unixtime());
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
                    if (key == "VOLTAGE") {
                        String voltage_string = "[";
                        for (size_t i = 0; i < current_size; ++i) {
                            if (i > 0) {
                                voltage_string += ",";
                            }
                            voltage_string += String(buffer.get_data_at_index(i)[2]);
                        }
                        voltage_string += "]";
                        return voltage_string;
                    }
                    if (key == "CURRENT") {
                        String current_string = "[";
                        for (size_t i = 0; i < current_size; ++i) {
                            if (i > 0) {
                                current_string += ",";
                            }
                            current_string += String(buffer.get_data_at_index(i)[3]);
                        }
                        current_string += "]";
                        return current_string;
                    }
                    if (key == "CHARGE") {
                        String charge_string = "[";
                        for (size_t i = 0; i < current_size; ++i) {
                            if (i > 0) {
                                charge_string += ",";
                            }
                            charge_string += String(buffer.get_data_at_index(i)[4]);
                        }
                        charge_string += "]";
                        return charge_string;
                    }
                    return String();
                }
            );
        }
    );
}

void WebServer::add_measurements_api() {
    m_server->on(
        "/api/measurement",
        HTTP_GET,
        [this](AsyncWebServerRequest *request) {

            std::array<float, MEASUREMENT_CHANNELS> measurement;
            uint32_t time;

            if (!m_measurements_buffer->latest(&measurement, &time)) {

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
}

void WebServer::add_output_control_page() {
    auto output_control_lambda = [this](AsyncWebServerRequest *request) {
        String output_states = "";
        for (size_t i = 0; i < m_output_pin_states->size(); ++i) {
            output_states += "Output " + String(i) + ": " + String(m_output_pin_states->at(i)) + "<br>";
        }
        request->send(
                LittleFS,
                "/www/html/output_control.html",
                "text/html",
                false,
                [output_states, this](const String &key) -> String {
                    if (key == "HEADER") {
                        return WebServer::get_header();
                    }
                    if (key == "FOOTER") {
                        return WebServer::get_footer();
                    }
                    if (key == "HEADER_SETTINGS") {
                        return WebServer::get_header_settings();
                    }
                    for (size_t i = 0; i < m_output_pin_states->size(); ++i) {
                        if (key == "OUTPUT_" + String(i)) {
                            return String(m_output_pin_states->at(i));
                        }
                    }
                    return String();
                }
        );
    };

    m_server->on("/set_output_voltage_post", HTTP_POST, [output_control_lambda, this](AsyncWebServerRequest *request) {
        for (unsigned int i_output = 0; i_output < m_output_pin_states->size(); i_output++)  {
            if (request->hasParam("output_" + String(i_output), true)) {
                int output_value = request->getParam("output_" + String(i_output), true)->value().toInt();
                if (output_value < 0)   output_value = 0;
                if (output_value > 100) output_value = 100;
                m_output_pin_states->at(i_output) = output_value;
            }
        }
        m_update_output_pins_function();
        output_control_lambda(request);
        request->redirect("/output_control");
    });

    m_server->on("/output_control", HTTP_GET, output_control_lambda);


};

void WebServer::add_saved_networks_page() {
    WifiConnectionsManager *network_manager = m_network_manager;
    m_server->on("/saved_networks", HTTP_GET, [network_manager](AsyncWebServerRequest *request) {
        const std::vector<SavedNetwork> saved_networks = network_manager ? network_manager->get_saved_networks() : std::vector<SavedNetwork>();
        request->send(LittleFS, "/www/html/saved_networks.html", "text/html", false, [saved_networks](const String &key) -> String {
            if (key == "HEADER") {
                return get_header_settings();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "HEADER_SETTINGS") {
                return WebServer::get_header_settings();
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
};

void WebServer::add_networks_managements()  {

    m_server->on("/add_network_info_post", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
            String ssid = request->getParam("ssid", true)->value();
            String password = request->getParam("password", true)->value();
            m_network_manager->add_network(ssid.c_str(), password.c_str(), true);
            m_network_manager->update_storage_saved_networks();
        }
        request->redirect("/saved_networks");
    });

    m_server->on("/change_password_post", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
            String ssid = request->getParam("ssid", true)->value();
            String password = request->getParam("password", true)->value();
            m_network_manager->change_password(ssid.c_str(), password.c_str());
            m_network_manager->update_storage_saved_networks();
        }
        request->send(200, "text/plain", "Password changed");
    });

    m_server->on("/reorder_networks", HTTP_POST, [this](AsyncWebServerRequest *request) {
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
        m_network_manager->reorder_networks(ssids, should_connect);
        m_network_manager->update_storage_saved_networks();
        request->send(200, "text/plain", "Networks reordered");
    });

};

void WebServer::add_download_logs_page() {
    if (!m_external_storage_info.connected) {
        m_server->on("/download_logs", HTTP_GET, [this](AsyncWebServerRequest *request) {
            request->send(LittleFS, "/www/html/download_logs_unconnected.html", "text/html", false, [](const String &key) -> String {
                if (key == "HEADER") {
                    return get_header();
                }
                if (key == "FOOTER") {
                    return get_footer();
                }
                return "";
            });
        });
        Serial.println("SD card not connected, adding fallback for download_logs_unconnected");
        return;
    }

    m_server->on("/download_logs", HTTP_GET, [this](AsyncWebServerRequest *request) {
        struct LogEntry {
            std::string address;
            long unix_time;
            uint64_t size;
        };

        std::vector<LogEntry> logs;

        Serial.println("Adding download logs page");

        File root = SD.open("/logs");
        if(!root){
            Serial.println("Failed to open /logs/ directory");
            return;
        }
        if(!root.isDirectory()){
            Serial.println("Not a directory");
            return;
        }

        File file = root.openNextFile();
        while(file){
            if(file.isDirectory()){
                file = root.openNextFile();
                continue;
            }
            else {
                const std::string log_address = file.name();

                // extract the unix time from the log file name
                size_t start_pos = log_address.find("log_") + 4;
                size_t end_pos = log_address.find(".csv");
                if (start_pos != std::string::npos && end_pos != std::string::npos && end_pos > start_pos) {
                    std::string unix_time_str = log_address.substr(start_pos, end_pos - start_pos);
                    logs.push_back({log_address, std::stol(unix_time_str), file.size()});
                }

            }
            file = root.openNextFile();
        }

        std::sort(logs.begin(), logs.end(), [](const LogEntry &a, const LogEntry &b) {
            return a.unix_time < b.unix_time;
        });

        Serial.println("Sending download logs page");
        request->send(LittleFS, "/www/html/download_logs.html", "text/html", false, [logs](const String &key) -> String {
            if (key == "HEADER") {
                return get_header();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "LOGS_ADDRESSES") {
                String result;
                for (size_t i = 0; i < logs.size(); ++i) {
                    if (i > 0) result += ",";
                    result += "\"" + String(logs[i].address.c_str()) + "\"";
                }
                return result;
            }
            if (key == "LOGS_UNIX_TIMES") {
                String result;
                for (size_t i = 0; i < logs.size(); ++i) {
                    if (i > 0) result += ",";
                    result += String(logs[i].unix_time);
                }
                return result;
            }
            if (key == "LOGS_SIZES")    {
                String result;
                for (size_t i = 0; i < logs.size(); ++i)  {
                    if (i > 0) result += ",";
                    result += String(logs[i].size);
                }
                return result;
            }
            return String();
        });

    });
}


void WebServer::add_not_found_page() {
    m_server->onNotFound(
        [](AsyncWebServerRequest *request) {
            request->send(404, "text/plain", "Not found");
        }
    );
};

void WebServer::add_settings_page() {
    m_server->on("/settings_time", HTTP_GET, [this](AsyncWebServerRequest *request) {
        DateTime now = m_rtc->now();
        request->send(LittleFS, "/www/html/settings_time.html", "text/html", false, [now](const String &key) -> String {
            if (key == "HEADER") {
                return get_header_settings();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "HEADER_SETTINGS") {
                return WebServer::get_header_settings();
            }
            if (key == "TIME_YEAR") {
                return String(now.year());
            }
            if (key == "TIME_MONTH") {
                return String(now.month());
            }
            if (key == "TIME_DAY") {
                return String(now.day());
            }
            if (key == "TIME_HOUR") {
                return String(now.hour());
            }
            if (key == "TIME_MINUTE") {
                return String(now.minute());
            }
            if (key == "TIME_SECOND") {
                return String(now.second());
            }
            return String();
        });
    });

    m_server->on("/set_current_time", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (m_rtc == nullptr) {
            request->send(500, "text/plain", "RTC not initialized");
            return;
        }
        int year = request->getParam("year", true)->value().toInt();
        int month = request->getParam("month", true)->value().toInt();
        int day = request->getParam("day", true)->value().toInt();
        int hour = request->getParam("hour", true)->value().toInt();
        int minute = request->getParam("minute", true)->value().toInt();
        int second = request->getParam("second", true)->value().toInt();
        m_rtc->adjust(DateTime(year, month, day, hour, minute, second));
        *m_boot_time = get_boot_time(m_rtc);

        request->redirect("/settings");
    });
}

void WebServer::add_access_point_page() {
    m_server->on("/access_point", HTTP_GET, [this](AsyncWebServerRequest *request) {
        request->send(LittleFS, "/www/html/access_point.html", "text/html", false, [](const String &key) -> String {
            if (key == "HEADER") {
                return get_header();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "HEADER_SETTINGS") {
                return get_header_settings();
            }
            return String();
        });
    });

    m_server->on("/access_point_info_post", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (m_access_point_setting_callback == nullptr) {
            request->send(500, "text/plain", "Access point setting callback not set");
            return;
        }
        String ssid = request->getParam("ssid", true)->value();
        String password = request->getParam("password", true)->value();
        m_access_point_setting_callback(ssid.c_str(), password.c_str());
        request->redirect("/access_point");
    });
}

void WebServer::add_diagnostics_page() {
    m_server->on("/diagnostics", HTTP_GET, [this](AsyncWebServerRequest *request) {

        const size_t free_memory = ESP.getFreeHeap();
        const size_t min_free_memory = ESP.getMinFreeHeap();
        const size_t max_alloc_memory = ESP.getMaxAllocHeap();

        request->send(LittleFS, "/www/html/diagnostics.html", "text/html", false, [free_memory, min_free_memory, max_alloc_memory](const String &key) -> String {
            if (key == "HEADER") {
                return get_header();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "HEADER_SETTINGS") {
                return get_header_settings();
            }
            if (key == "FREE_MEMORY") {
                return String(free_memory);
            }
            if (key == "MIN_FREE_MEMORY") {
                return String(min_free_memory);
            }
            if (key == "MAX_ALLOC_MEMORY") {
                return String(max_alloc_memory);
            }
            return String();
        });
    });
}

void WebServer::add_simple_page(const std::string &path) {
    m_server->on(path.c_str(), HTTP_GET, [path](AsyncWebServerRequest *request) {
        request->send(LittleFS, ("/www/html" + path + ".html").c_str(), "text/html", false, [](const String &key) -> String {
            if (key == "HEADER") {
                return get_header();
            }
            if (key == "FOOTER") {
                return get_footer();
            }
            if (key == "HEADER_SETTINGS") {
                return get_header_settings();
            }
            return String();
        });
    });
}