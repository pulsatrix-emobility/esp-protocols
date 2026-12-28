// Repro harness for DEV-5071: real esp_websocket_client.c + esp-tls/mbedTLS from the 4.17.3 tree.
// Senders write like OcppJClient::outboundMessageChannel (another task than the client task);
// the server resets the TCP connection at random moments, so a write fails while the client task reads.
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static esp_websocket_client_handle_t client;
static pthread_mutex_t life = PTHREAD_MUTEX_INITIALIZER;  // keeps destroy out of the race under test
static int running = 1, disconnects, sendFails;
static int64_t firstFailMs, disconnectMs;

static int64_t nowMs(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void handler(void *a, esp_event_base_t b, int32_t id, void *d) {
  if (id == WEBSOCKET_EVENT_DISCONNECTED) {
    int64_t zero = 0;
    __atomic_compare_exchange_n(&disconnectMs, &zero, nowMs(), false, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
    __atomic_add_fetch(&disconnects, 1, __ATOMIC_RELAXED);
  }
}

static void *sender(void *arg) {
  char msg[700];
  memset(msg, 'x', sizeof msg);
  while (__atomic_load_n(&running, __ATOMIC_RELAXED)) {
    pthread_mutex_lock(&life);
    if (client && esp_websocket_client_is_connected(client)) {
      if (esp_websocket_client_send_text(client, msg, sizeof msg, pdMS_TO_TICKS(5000)) <= 0) {  // 0: write timed out
        int64_t zero = 0;
        __atomic_compare_exchange_n(&firstFailMs, &zero, nowMs(), false, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
        __atomic_add_fetch(&sendFails, 1, __ATOMIC_RELAXED);
      }
    }
    pthread_mutex_unlock(&life);
    usleep(200);
  }
  return NULL;
}

// A failed send on a connection that went silent must still lead to a disconnect within a few seconds, not only after
// the PONG timeout (firmware: ping every 60 s, PONG timeout 180 s). Exit code 2 if it does not.
static int silentScenario(void) {
  pthread_t s[2];
  for (int i = 0; i < 2; i++) pthread_create(&s[i], NULL, sender, NULL);
  esp_websocket_client_config_t cfg = {.uri = "wss://127.0.0.1:8444/ocpp", .disable_auto_reconnect = true,
                                       .network_timeout_ms = 10000, .ping_interval_sec = 60, .pingpong_timeout_sec = 180,
                                       .skip_cert_common_name_check = true};
  esp_websocket_client_handle_t c = esp_websocket_client_init(&cfg);
  esp_websocket_register_events(c, WEBSOCKET_EVENT_ANY, handler, NULL);
  esp_websocket_client_start(c);
  pthread_mutex_lock(&life); client = c; pthread_mutex_unlock(&life);
  int64_t start = nowMs();
  while (nowMs() - start < 40000 && !__atomic_load_n(&disconnectMs, __ATOMIC_RELAXED)) usleep(10000);
  __atomic_store_n(&running, 0, __ATOMIC_RELAXED);
  pthread_mutex_lock(&life); client = NULL; pthread_mutex_unlock(&life);
  for (int i = 0; i < 2; i++) pthread_join(s[i], NULL);
  int64_t f = firstFailMs, d = disconnectMs;
  fprintf(stderr, "silent: first send failure after %lld ms, disconnect %s %lld ms after it\n", (long long) (f ? f - start : -1),
          d ? "" : "NOT within 40 s, last check", (long long) (d && f ? d - f : -1));
  return f && d && d - f < 5000 ? 0 : 2;
}

int main(void) {
  signal(SIGPIPE, SIG_IGN);  // lwIP raises no SIGPIPE on the device
  esp_log_level_set("*", getenv("LOG") ? ESP_LOG_INFO : ESP_LOG_NONE);
  if (getenv("SILENT")) return silentScenario();
  int rounds = getenv("ROUNDS") ? atoi(getenv("ROUNDS")) : 200;
  pthread_t s[2];
  for (int i = 0; i < 2; i++) pthread_create(&s[i], NULL, sender, NULL);
  for (int r = 0; r < rounds; r++) {
    esp_websocket_client_config_t cfg = {.uri = getenv("WSURI") ? getenv("WSURI") : "wss://127.0.0.1:8443/ocpp", .disable_auto_reconnect = true,
                                         .network_timeout_ms = 10000, .ping_interval_sec = 1,
                                         .skip_cert_common_name_check = true};
    esp_websocket_client_handle_t c = esp_websocket_client_init(&cfg);
    esp_websocket_register_events(c, WEBSOCKET_EVENT_ANY, handler, NULL);
    int before = disconnects;
    esp_websocket_client_start(c);
    pthread_mutex_lock(&life); client = c; pthread_mutex_unlock(&life);
    for (int t = 0; t < 300 && __atomic_load_n(&disconnects, __ATOMIC_RELAXED) == before; t++) usleep(10000);
    usleep(20000);
    pthread_mutex_lock(&life); client = NULL; pthread_mutex_unlock(&life);
    if (getenv("VERBOSE")) fprintf(stderr, "round %d disc %d fails %d\n", r, disconnects, sendFails);
    // shortcut: finished clients are leaked; stop/destroy can block forever after a send-side abort
    if (esp_websocket_client_is_connected(c)) esp_websocket_client_stop(c);
  }
  __atomic_store_n(&running, 0, __ATOMIC_RELAXED);
  for (int i = 0; i < 2; i++) pthread_join(s[i], NULL);
  fprintf(stderr, "rounds %d disconnects %d sendFails %d\n", rounds, disconnects, sendFails);
  return 0;
}
