/*
 * SPDX-FileCopyrightText: 2026 pulsatrix gmbh
 *
 * SPDX-License-Identifier: Apache-2.0
 */
// esp_websocket_client_error() from a sender (client->lock held) and from the client task (no lock) at the same
// time, with message lengths that make it free and reallocate errormsg_buffer (DEV-5071).
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../../../esp_websocket_client.c"

static esp_websocket_client_handle_t client;
static int rounds = 200000;
static pthread_barrier_t start;

static void *caller(void *arg)
{
    int sender = (int)(intptr_t)arg;
    char msg[400];
    pthread_barrier_wait(&start);
    for (int i = 0; i < rounds; i++) {
        int n = 20 + (i * 7 + sender * 13) % 360;
        memset(msg, sender ? 's' : 'c', n);
        msg[n] = 0;
        if (sender) {
            xSemaphoreTakeRecursive(client->lock, portMAX_DELAY);
            if (i % 64 == 0) { // the buffer only grows: shrink it now and then, so both threads keep reallocating
                free(client->errormsg_buffer);
                client->errormsg_buffer = NULL;
                client->errormsg_size = 0;
            }
        }
        esp_websocket_client_error(client, "%s", msg);
        if (sender) {
            xSemaphoreGiveRecursive(client->lock);
        }
    }
    return NULL;
}

int main(void)
{
    esp_log_level_set("*", ESP_LOG_NONE);
    if (getenv("ROUNDS")) {
        rounds = atoi(getenv("ROUNDS"));
    }
    esp_websocket_client_config_t cfg = { .uri = "ws://127.0.0.1:1" };
    client = esp_websocket_client_init(&cfg);
    pthread_barrier_init(&start, NULL, 2);
    pthread_t s, c;
    pthread_create(&s, NULL, caller, (void *)1);
    pthread_create(&c, NULL, caller, (void *)0);
    pthread_join(s, NULL);
    pthread_join(c, NULL);
    printf("errormsg: 2 threads, %d calls each, no ASan report\n", rounds);
    fflush(stdout);
    _exit(0);
}
