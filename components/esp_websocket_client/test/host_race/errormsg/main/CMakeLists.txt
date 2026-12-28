# main.c includes esp_websocket_client.c to reach the static error function, so the component itself is not linked
idf_component_register(SRCS "main.c" INCLUDE_DIRS "." "../../../../include"
                       REQUIRES esp-tls tcp_transport http_parser esp_event nvs_flash esp_stubs json esp_timer)
