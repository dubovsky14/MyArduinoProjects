#include "WifiConnectionsManager.h"

#include <Arduino.h>

#include <LittleFS.h>

WifiConnectionsManager::WifiConnectionsManager(const std::string& file_with_networks, const std::string& access_point_config)
    : m_file_with_networks(file_with_networks), m_access_point_config(access_point_config) {

    load_saved_networks();
    load_access_point_config();
}

void WifiConnectionsManager::load_saved_networks() {
    m_networks.clear();
    if (LittleFS.exists(m_file_with_networks.c_str())) {
        File file = LittleFS.open(m_file_with_networks.c_str(), "r");
        if (file) {
            SavedNetwork network;
            auto process_line = [&](const std::string& line, SavedNetwork* network) -> bool {
                if (line.length() >= 6 && line.substr(0, 6) == "ssid: ") {
                    network->ssid = line.substr(6);
                } else if (line.length() >= 10 && line.substr(0, 10) == "password: ") {
                    network->password = line.substr(10);
                } else if (line.length() >= 16 && line.substr(0, 16) == "should_connect: ") {
                    network->should_connect = (line.substr(16) == "1" || line.substr(16) == "true");
                }
                if (line.length() == 0 || line == "\n") {
                    return true;
                }
                return false;
            };

            std::string line;
            while (file.available()) {
                line = file.readStringUntil('\n').c_str();
                if (line.length() != 0) {
                    line = line.substr(0, line.length() - 1); // Remove trailing newline character if present
                }
                if (process_line(line, &network)) {
                    add_network(network.ssid, network.password, network.should_connect);
                    network = SavedNetwork();
                }
            }
            Serial.println("Finished reading network configuration file.");
        }
        else {
            Serial.println("Failed to open network configuration file.");
        }
    }
}


void WifiConnectionsManager::load_access_point_config() {
    if (LittleFS.exists(m_access_point_config.c_str())) {
        File file = LittleFS.open(m_access_point_config.c_str(), "r");
        if (file) {
            std::string ssid, password;
            std::string line;
            while (file.available()) {
                line = file.readStringUntil('\n').c_str();
                if (line.length() != 0) {
                    line = line.substr(0, line.length() - 1); // Remove trailing newline character if present
                }
                if (line.length() >= 6 && line.substr(0, 6) == "ssid: ") {
                    ssid = line.substr(6);
                } else if (line.length() >= 10 && line.substr(0, 10) == "password: ") {
                    password = line.substr(10);
                }
            }
            if (ssid == "" || password == "")   {
                Serial.println("Failed to open access_point configuration file.");
            }

            m_ap_ssid = ssid;
            m_ap_password = password;
            Serial.println("Finished reading access_point configuration file.");
        }
        else {
            Serial.println("Failed to open access_point configuration file.");
        }
    }
}

void WifiConnectionsManager::update_storage_saved_networks() {
    File file = LittleFS.open(m_file_with_networks.c_str(), "w");
    if (file) {
        for (const SavedNetwork& network : m_networks) {
            file.println("ssid: " + String(network.ssid.c_str()));
            file.println("password: " + String(network.password.c_str()));
            file.println("should_connect: " + String(network.should_connect ? "1" : "0"));
            file.println();
        }
        file.close();
    }
    else {
        Serial.print("Failed to open file for writing: ");
        Serial.println(m_file_with_networks.c_str());
    }
}

void WifiConnectionsManager::update_storage_access_point() {
    File file = LittleFS.open(m_access_point_config.c_str(), "w");
    if (file) {
        file.println("ssid: " + String(m_ap_ssid.c_str()));
        file.println("password: " + String(m_ap_password.c_str()));
        file.close();
    }
    else {
        Serial.print("Failed to open file for writing: ");
        Serial.println(m_access_point_config.c_str());
    }
}

void WifiConnectionsManager::remove_network(const std::string& ssid) {
    m_networks.erase(
        std::remove_if(m_networks.begin(), m_networks.end(),
                       [&](const SavedNetwork& network) { return network.ssid == ssid; }),
        m_networks.end());
}

void WifiConnectionsManager::set_should_connect(const std::string& ssid, bool should_connect) {
    for (SavedNetwork& network : m_networks) {
        if (network.ssid == ssid) {
            network.should_connect = should_connect;
            break;
        }
    }
}

void WifiConnectionsManager::set_password(const std::string& ssid, const std::string& new_password) {
    for (SavedNetwork& network : m_networks) {
        if (network.ssid == ssid) {
            network.password = new_password;
            break;
        }
    }
}

void WifiConnectionsManager::reorder_networks(const std::vector<std::string>& ssids) {
    std::vector<SavedNetwork> reordered;
    for (const std::string& ssid : ssids) {
        std::vector<SavedNetwork>::iterator it = std::find_if(m_networks.begin(), m_networks.end(),
                               [&](const SavedNetwork& network) { return network.ssid == ssid; });
        if (it != m_networks.end()) {
            reordered.push_back(*it);
        }
    }
    m_networks = std::move(reordered);
}

void WifiConnectionsManager::initialize_connection() {
    std::vector<std::string> available_ssids;
    WiFi.mode(WIFI_STA);
    const int n_wifi = WiFi.scanNetworks();
    for (int i = 0; i < n_wifi; ++i) {
        available_ssids.push_back(WiFi.SSID(i).c_str());
        Serial.println(("Found network: " + available_ssids.back()).c_str());
    }
    for (const SavedNetwork& network : m_networks) {
        if (network.should_connect && std::find(available_ssids.begin(), available_ssids.end(), network.ssid) != available_ssids.end()) {
            WiFi.begin(network.ssid.c_str(), network.password.c_str());
            unsigned long start_time = millis();
            while (WiFi.status() != WL_CONNECTED && millis() - start_time < m_connection_timeout_ms) {
                delay(100);
            }
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println(("Failed to connect to network: " + network.ssid).c_str());
                continue;
            }
            m_current_ssid = network.ssid;
            m_current_ip_address = WiFi.localIP().toString().c_str();
            return;
        }
    }

    const IPAddress local_IP(192, 168, 10, 1);
    const IPAddress gateway(192, 168, 10, 1);
    const IPAddress subnet(255, 255, 255, 0);

    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(local_IP, gateway, subnet);
    WiFi.softAP(m_ap_ssid.c_str(), m_ap_password.c_str());
    m_current_ssid = m_ap_ssid;
    m_current_ip_address = WiFi.softAPIP().toString().c_str();
};

bool WifiConnectionsManager::is_connected() const {
    return WiFi.status() == WL_CONNECTED || WiFi.getMode() == WIFI_AP;
};

void WifiConnectionsManager::get_connection_info(std::string* ssid, std::string* ip_address)    const {
    if (ssid) {
        *ssid = m_current_ssid;
    }
    if (ip_address) {
        *ip_address = m_current_ip_address;
    }
}

void WifiConnectionsManager::change_password(const std::string& ssid, const std::string& new_password) {
    for (SavedNetwork& network : m_networks) {
        if (network.ssid == ssid) {
            network.password = new_password;
            break;
        }
    }
}

void WifiConnectionsManager::reorder_networks(const std::vector<std::string>& ssids, const std::vector<bool>& should_connect)   {
    std::vector<SavedNetwork> reordered;
    for (size_t i_new = 0; i_new < ssids.size(); ++i_new) {
        const std::string& ssid = ssids[i_new];
        for (SavedNetwork& network : m_networks) {
            if (network.ssid == ssid) {
                if (i_new < should_connect.size()) {
                    network.should_connect = should_connect[i_new];
                }
                reordered.push_back(network);
                break;
            }
        }
    }
    m_networks = std::move(reordered);
};

