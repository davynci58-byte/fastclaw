#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <signal.h>
#include <time.h>

static volatile int g_running = 1;

static void sigint_handler(int sig) {
    (void)sig;
    g_running = 0;
}

ex_gateway_t* ex_gateway_create(const char* config_path) {
    ex_gateway_t* gw = (ex_gateway_t*)calloc(1, sizeof(ex_gateway_t));
    if (!gw) return NULL;

    gw->config = ex_config_load(config_path);
    gw->providers = ex_provider_registry_create();
    gw->channels = ex_channel_registry_create();
    gw->sessions = ex_session_store_create(NULL);
    gw->running = false;

    if (!gw->providers || !gw->channels || !gw->sessions) {
        ex_gateway_destroy(gw);
        return NULL;
    }

    return gw;
}

void ex_gateway_destroy(ex_gateway_t* gw) {
    if (!gw) return;
    ex_config_free(gw->config);
    ex_provider_registry_destroy(gw->providers);
    ex_channel_registry_destroy(gw->channels);
    ex_session_store_destroy(gw->sessions);
    free(gw);
}

int ex_gateway_register_provider(ex_gateway_t* gw, const char* name) {
    if (!gw || !name) return EX_ERR_INVALID;

    if (strcmp(name, "openai") == 0)
        return ex_provider_openai_register(gw->providers);
    else if (strcmp(name, "nvidia") == 0)
        return ex_provider_nvidia_register(gw->providers);
    else if (strcmp(name, "anthropic") == 0)
        return ex_provider_anthropic_register(gw->providers);
    else if (strcmp(name, "ollama") == 0)
        return ex_provider_ollama_register(gw->providers);

    return EX_ERR_NOT_FOUND;
}

int ex_gateway_register_channel(ex_gateway_t* gw, const char* name) {
    /* Channel registration would come from compiled-in channel modules */
    (void)gw;
    (void)name;
    return EX_ERR_NOT_FOUND;
}

int ex_gateway_start(ex_gateway_t* gw) {
    if (!gw) return EX_ERR_INVALID;
    gw->running = true;
    g_running = 1;

    signal(SIGINT, sigint_handler);
    signal(SIGTERM, sigint_handler);

    ex_log(EX_LOG_INFO, "Fastclaw v%d.%d.%d started",
           FASTCLAW_VERSION_MAJOR,
           FASTCLAW_VERSION_MINOR,
           FASTCLAW_VERSION_PATCH);

    return EX_OK;
}

void ex_gateway_stop(ex_gateway_t* gw) {
    if (gw) {
        gw->running = false;
        g_running = 0;
    }
    ex_log(EX_LOG_INFO, "Fastclaw stopped");
}

int ex_gateway_run(ex_gateway_t* gw) {
    if (!gw) return EX_ERR_INVALID;

    int ret = ex_gateway_start(gw);
    if (ret != EX_OK) return ret;

    ex_log(EX_LOG_INFO, "Gateway event loop running (polling mode)");

    /* Main event loop - simple poll-based */
    while (g_running && gw->running) {
        /* In a full implementation, this would:
         * 1. Poll each registered channel for incoming messages
         * 2. Route messages through session manager
         * 3. Call AI provider for responses
         * 4. Send responses back through channels
         *
         * For now, sleep to avoid busy-waiting.
         */

        /* Platform-neutral sleep: use a simple busy-wait with nanosleep equivalent */
        struct timespec ts = {0, 100000000}; /* 100ms */
        nanosleep(&ts, NULL);
    }

    return EX_OK;
}
