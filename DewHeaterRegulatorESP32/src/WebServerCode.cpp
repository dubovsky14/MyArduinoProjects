#include <Arduino.h>
#include <LittleFS.h>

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

    m_server->serveStatic("/www/", LittleFS, "/www/");
    m_server->serveStatic("/network_config.txt", LittleFS, "/network_config.txt");

    add_index_page();

    add_output_control_page();
    add_saved_networks_page();
    add_networks_managements();
    add_measurements_api();

    add_simple_page("/add_network");

    add_not_found_page();
}


String WebServer::get_header() {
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

String WebServer::get_footer() {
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


void WebServer::add_index_page() {
    TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> *measurement_buffer = m_measurements_buffer;
    m_server->on("/", HTTP_GET,
        [measurement_buffer](AsyncWebServerRequest *request) {
            std::shared_ptr<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>> frozen_buffer = std::make_shared<TimeSeriesFrozenBuffer<float, MEASUREMENT_CHANNELS>>(measurement_buffer->get_frozen());

            request->send(
                LittleFS,
                "/www/html/index.html",
                "text/html",
                false,
                [frozen_buffer](const String &key) -> String {
                    if (key == "HEADER") {
                        return WebServer::get_header();
                    }
                    if (key == "FOOTER") {
                        return WebServer::get_footer();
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
}

void WebServer::add_measurements_api() {
    TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> *measurement_buffer = m_measurements_buffer;
    m_server->on(
        "/api/measurement",
        HTTP_GET,
        [measurement_buffer](AsyncWebServerRequest *request) {

            std::array<float, MEASUREMENT_CHANNELS> measurement;
            uint32_t time;

            if (!measurement_buffer->latest(&measurement, &time)) {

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
    std::array<unsigned char, N_OUTPUTS> *output_pin_states = m_output_pin_states;

    auto output_control_lambda = [output_pin_states](AsyncWebServerRequest *request) {
        String output_states = "";
        for (size_t i = 0; i < output_pin_states->size(); ++i) {
            output_states += "Output " + String(i) + ": " + String(output_pin_states->at(i)) + "<br>";
        }
        request->send(
                LittleFS,
                "/www/html/output_control.html",
                "text/html",
                false,
                [output_states, output_pin_states](const String &key) -> String {
                    if (key == "HEADER") {
                        return WebServer::get_header();
                    }
                    if (key == "FOOTER") {
                        return WebServer::get_footer();
                    }
                    for (size_t i = 0; i < output_pin_states->size(); ++i) {
                        if (key == "OUTPUT_" + String(i)) {
                            return String(output_pin_states->at(i));
                        }
                    }
                    return String();
                }
        );
    };

    std::function<void()> update_output_pins_function = m_update_output_pins_function;
    m_server->on("/set_output_voltage_post", HTTP_POST, [output_control_lambda, output_pin_states, update_output_pins_function](AsyncWebServerRequest *request) {
        for (unsigned int i_output = 0; i_output < output_pin_states->size(); i_output++)  {
            if (request->hasParam("output_" + String(i_output), true)) {
                int output_value = request->getParam("output_" + String(i_output), true)->value().toInt();
                if (output_value < 0)   output_value = 0;
                if (output_value > 100) output_value = 100;
                output_pin_states->at(i_output) = output_value;
            }
        }
        update_output_pins_function();
        output_control_lambda(request);
        //request->send(400, "text/plain", "Invalid parameters");
    });

    m_server->on("/output_control", HTTP_GET, output_control_lambda);


};

void WebServer::add_saved_networks_page() {
    WifiConnectionsManager *network_manager = m_network_manager;
    m_server->on("/saved_networks", HTTP_GET, [network_manager](AsyncWebServerRequest *request) {
        const std::vector<SavedNetwork> saved_networks = network_manager ? network_manager->get_saved_networks() : std::vector<SavedNetwork>();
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
};

void WebServer::add_networks_managements()  {

    WifiConnectionsManager *network_manager = m_network_manager;
    m_server->on("/add_network_info_post", HTTP_POST, [network_manager](AsyncWebServerRequest *request) {
        if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
            String ssid = request->getParam("ssid", true)->value();
            String password = request->getParam("password", true)->value();
            network_manager->add_network(ssid.c_str(), password.c_str(), true);
            network_manager->update_storage();
        }
        request->send(200, "text/plain", "Network added");
    });

    m_server->on("/change_password_post", HTTP_POST, [network_manager](AsyncWebServerRequest *request) {
        if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
            String ssid = request->getParam("ssid", true)->value();
            String password = request->getParam("password", true)->value();
            network_manager->change_password(ssid.c_str(), password.c_str());
            network_manager->update_storage();
        }
        request->send(200, "text/plain", "Password changed");
    });

    m_server->on("/reorder_networks", HTTP_POST, [network_manager](AsyncWebServerRequest *request) {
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
        network_manager->reorder_networks(ssids, should_connect);
        network_manager->update_storage();
        request->send(200, "text/plain", "Networks reordered");
    });

};


void WebServer::add_not_found_page() {
    m_server->onNotFound(
        [](AsyncWebServerRequest *request) {
            request->send(404, "text/plain", "Not found");
        }
    );
};

void WebServer::add_simple_page(const std::string &path) {
    m_server->on(path.c_str(), HTTP_GET, [path](AsyncWebServerRequest *request) {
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
}