#pragma once

#include "utils.h"

#include "WifiConnectionsManager.h"
#include "TimeSeriesBuffer.h"
#include "ExternalStorageInfo.h"

#include <ESPAsyncWebServer.h>
#include <RTClib.h>

#include <string>
#include <array>
#include <functional>

class WebServer {
    public:
        WebServer(AsyncWebServer *server) : m_server(server) {};

        WebServer(const WebServer&) = delete;
        WebServer& operator=(const WebServer&) = delete;
        WebServer(WebServer&&) = delete;
        WebServer() = delete;

        void set_network_manager(WifiConnectionsManager *network_manager) {
            m_network_manager = network_manager;
        }

        void set_measurements_buffer(TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> *measurements_buffer) {
            m_measurements_buffer = measurements_buffer;
        }

        void set_output_pin_states_and_update_function(std::array<unsigned char, N_OUTPUTS> *output_pin_states, std::function<void()> update_function) {
            m_output_pin_states = output_pin_states;
            m_update_output_pins_function = update_function;
        }

        void set_rtc(RTC_DS3231 *rtc) {
            m_rtc = rtc;
        }

        void set_boot_time_ptr(DateTime *boot_time) {
            m_boot_time = boot_time;
        }

        void set_external_storage_info(const ExternalStorageInfo &external_storage_info) {
            m_external_storage_info = external_storage_info;
        }

        void set_access_point_setting_callback(std::function<void(const std::string &, const std::string &)> callback) {
            m_access_point_setting_callback = callback;
        }

        void initialize();

        static String get_template_content(const String &template_path);

        static String get_header();

        static String get_footer();

        static String get_header_settings();

    private:
        AsyncWebServer *m_server = nullptr;
        WifiConnectionsManager *m_network_manager = nullptr;
        TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> *m_measurements_buffer = nullptr;
        std::array<unsigned char, N_OUTPUTS> *m_output_pin_states = nullptr;
        std::function<void()> m_update_output_pins_function = nullptr;
        RTC_DS3231 *m_rtc = nullptr;
        DateTime *m_boot_time = nullptr;
        ExternalStorageInfo m_external_storage_info;

        void add_index_page();

        std::function<void(const std::string &, const std::string &)> m_access_point_setting_callback = nullptr;

        void add_measurements_api();

        void add_output_control_page();

        void add_saved_networks_page();

        void add_networks_managements();

        void add_download_logs_page();

        void add_not_found_page();

        void add_settings_page();

        void add_access_point_page();

        void add_diagnostics_page();

        void add_simple_page(const std::string &path);

};