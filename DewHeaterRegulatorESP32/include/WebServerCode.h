#pragma once

#include "utils.h"

#include "WifiConnectionsManager.h"
#include "TimeSeriesBuffer.h"

#include <ESPAsyncWebServer.h>

#include <string>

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

        void initialize();

        static String get_header();

        static String get_footer();

    private:
        AsyncWebServer *m_server = nullptr;
        WifiConnectionsManager *m_network_manager = nullptr;
        TimeSeriesBuffer<float, MEASUREMENT_CHANNELS> *m_measurements_buffer = nullptr;

        void add_index_page();

        void add_output_control_page();

        void add_saved_networks_page();

        void add_networks_managements();

        void add_simple_page(const std::string &path);

};