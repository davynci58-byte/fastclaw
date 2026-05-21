/*
 * Fastclaw Demo — Showcases gateway creation, provider registration,
 * JSON parsing, and basic AI chat.
 */

#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    const char* config_path = argc > 1 ? argv[1] : "fastclaw.conf";

    printf("╔═══════════════════════════════════════╗\n");
    printf("║     Fastclaw v%d.%d.%d                  ║\n",
           FASTCLAW_VERSION_MAJOR,
           FASTCLAW_VERSION_MINOR,
           FASTCLAW_VERSION_PATCH);
    printf("║     AI Agent Gateway in C              ║\n");
    printf("╚═══════════════════════════════════════╝\n\n");

    /* Demonstrate JSON parsing */
    printf("[1/5] JSON parser test...\n");
    {
        const char* test_json = "{\"name\":\"Fastclaw\",\"version\":1,\"features\":[\"providers\",\"channels\",\"sessions\",\"tools\"]}";
        ex_json_t* j = ex_json_parse(test_json, strlen(test_json));
        if (j) {
            ex_string_t s = ex_json_stringify(j);
            printf("  Parsed: %s\n", s.data);
            ex_string_free(&s);
            ex_json_free(j);
        } else {
            printf("  FAILED to parse JSON\n");
            return 1;
        }
    }

    /* Demonstrate config loading */
    printf("\n[2/5] Config loading...\n");
    {
        /* Try to load config; if doesn't exist, that's ok */
        ex_config_t* cfg = ex_config_load(config_path);
        if (cfg) {
            const char* provider = ex_config_get(cfg, "provider", "openai");
            const char* model = ex_config_get(cfg, "model", "default");
            printf("  Loaded config: provider=%s, model=%s\n", provider, model);
            ex_config_free(cfg);
        } else {
            printf("  No config file found at '%s' (using defaults)\n", config_path);
        }
    }

    /* Demonstrate provider registry */
    printf("\n[3/5] Provider registration...\n");
    {
        ex_provider_registry_t* reg = ex_provider_registry_create();

        int r = ex_provider_openai_register(reg);
        printf("  OpenAI: %s\n", r == EX_OK ? "registered" : "failed");

        r = ex_provider_nvidia_register(reg);
        printf("  NVIDIA: %s\n", r == EX_OK ? "registered" : "failed");

        r = ex_provider_anthropic_register(reg);
        printf("  Anthropic: %s\n", r == EX_OK ? "registered" : "failed");

        r = ex_provider_ollama_register(reg);
        printf("  Ollama: %s\n", r == EX_OK ? "registered" : "failed");

        /* Try to create an OpenAI provider instance */
        ex_config_t* dummy_cfg = ex_config_load("/dev/null");
        ex_provider_t* p = ex_provider_create(reg, "openai", dummy_cfg);
        if (p) {
            /* We can't easily call chat() without a real API key */
            printf("  OpenAI provider instance: created\n");
            ex_provider_destroy(p);
        } else {
            printf("  OpenAI provider instance: failed (expected without config)\n");
        }


        ex_config_free(dummy_cfg);
        ex_provider_registry_destroy(reg);
    }

    /* Demonstrate session management */
    printf("\n[4/5] Session management...\n");
    {
        ex_session_store_t* store = ex_session_store_create(NULL);

        ex_session_t* s1 = ex_session_create("user-123");
        ex_session_set_context(s1, "Hello from the C gateway!", 26);
        ex_session_store_put(store, s1);

        ex_session_t* got = ex_session_store_get(store, "user-123");
        if (got) {
            printf("  Session 'user-123': context=\"%s\"\n",
                   ex_session_get_context(got));
        }

        ex_session_store_destroy(store);
    }

    /* Demonstrate gateway */
    printf("\n[5/5] Gateway creation...\n");
    {
        ex_gateway_t* gw = ex_gateway_create(config_path);
        if (gw) {
            printf("  Gateway created successfully\n");

            /* Register some providers */
            ex_gateway_register_provider(gw, "openai");
            ex_gateway_register_provider(gw, "nvidia");

            printf("  Providers registered: openai, nvidia\n");
            printf("  Gateway ready (run with ex_gateway_run() for event loop)\n");

            ex_gateway_destroy(gw);
        } else {
            printf("  Gateway creation failed\n");
        }
    }

    printf("\n✓ Fastclaw demo completed successfully.\n");
    return 0;
}
