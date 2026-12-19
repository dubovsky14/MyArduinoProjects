#pragma once

#include <WiFi.h>

#include <string>
#include <vector>

struct SavedNetwork {
    std::string ssid;
    std::string password;
    bool should_connect = true;

    SavedNetwork() {
        ssid = "";
        password = "";
        should_connect = true;
    };

    SavedNetwork(const std::string& ssid_, const std::string& password_, bool should_connect_ = true) {
        ssid = ssid_;
        password = password_;
        should_connect = should_connect_;
    }
};

class WifiConnectionsManager {
    public:
        WifiConnectionsManager() = delete;

        WifiConnectionsManager(const std::string& file_with_networks, const std::string& ap_config);

        void load_saved_networks();

        void load_access_point_config();

        void update_storage_saved_networks();

        void update_storage_access_point();

        void remove_network(const std::string& ssid);

        void add_network(const std::string& ssid, const std::string& password, bool should_connect = true)   {
            SavedNetwork network;
            network.ssid = ssid;
            network.password = password;
            network.should_connect = should_connect;
            m_networks.push_back(network);
        };

        void set_should_connect(const std::string& ssid, bool should_connect);

        void set_password(const std::string& ssid, const std::string& new_password);

        void reorder_networks(const std::vector<std::string>& ssids);

        void initialize_connection();

        /**
         * True if the device is currently connected to a Wi-Fi network of other device or it its own access point is active
         */
        bool is_connected() const;

        void get_connection_info(std::string *ssid, std::string *ip_address)  const;

        void set_connection_timeout(unsigned int timeout_ms) { m_connection_timeout_ms = timeout_ms; };

        unsigned int get_connection_timeout() const { return m_connection_timeout_ms; };

        const std::vector<SavedNetwork>& get_saved_networks() const { return m_networks; };

        void change_password(const std::string& ssid, const std::string& new_password);

        void reorder_networks(const std::vector<std::string>& ssids, const std::vector<bool>& should_connect);

        void set_access_point_ssid_and_password(const std::string& ssid, const std::string& new_password)   {
            m_ap_ssid = ssid;
            m_ap_password = new_password;
            update_storage_access_point();
        };


    private:
        std::vector<SavedNetwork> m_networks;
        std::string m_file_with_networks;
        std::string m_access_point_config;

        std::string m_ap_ssid;
        std::string m_ap_password;

        std::string m_current_ssid;
        std::string m_current_ip_address;

        unsigned int m_connection_timeout_ms = 5'000;
};