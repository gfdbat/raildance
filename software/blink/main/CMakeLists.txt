idf_component_register(
    SRCS "main.cpp" "state.cpp" "outputs.cpp" "displays.cpp" "demo.cpp" "net.cpp" "dns_server.cpp" "wallclock.cpp"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "index.html"
    REQUIRES nvs_flash esp_wifi esp_netif esp_event esp_http_server esp_driver_gpio esp_driver_ledc esp_timer lwip
)
