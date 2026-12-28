# Host race test for esp_websocket_client

Builds `esp_websocket_client.c`, esp-tls and mbedTLS for the ESP-IDF Linux target with AddressSanitizer. Two
threads send the way an application task does, while the client task reads. Four scenarios:

| Scenario | Server | Passes when |
|---|---|---|
| silent | `resetserver.py silent` (port 8444): stops reading after the handshake | a send times out and the client reports `WEBSOCKET_EVENT_DISCONNECTED` within 5 s (exit code 0) |
| reset | `resetserver.py` (port 8443): streams frames, resets the TCP connection at a random moment | 400 rounds without an ASan report |
| ping | `pingserver.py` (port 8445): sends a PING every 1 ms, parses every client frame | no ASan report, every connection logs `err=none` |
| errormsg | none; `errormsg/` includes `esp_websocket_client.c` and calls the static `esp_websocket_client_error()` from two threads, one holding `client->lock` | 200000 calls per thread without an ASan report |

Run `./run.sh` inside an ESP-IDF 5.2 environment on Linux, for example
`docker run --rm --security-opt seccomp=unconfined -v <repo>:/r espressif/idf:v5.2.2 /r/components/esp_websocket_client/test/host_race/run.sh`.

Results with the client before DEV-5071: heap-use-after-free in `mbedtls_ssl_read` (reset), TLS
`bad_record_mac` and corrupt frames on the server plus a heap-buffer-overflow in `mbedtls_ssl_write` (ping), heap-use-after-free of `errormsg_buffer` (errormsg).

ThreadSanitizer is not usable here: the Linux FreeRTOS shim fails TSan's allocator check at the first client start.
