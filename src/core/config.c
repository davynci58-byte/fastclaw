#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

#define MAX_KEYS 256

struct ex_config {
    char* keys[MAX_KEYS];
    char* vals[MAX_KEYS];
    int count;
    char* path; /* for reference */
};

ex_config_t* ex_config_load(const char* path) {
    if (!path) return NULL;
    FILE* f = fopen(path, "r");
    if (!f) return NULL;

    ex_config_t* cfg = (ex_config_t*)calloc(1, sizeof(ex_config_t));
    if (!cfg) { fclose(f); return NULL; }
    cfg->path = strdup(path);

    char line[2048];
    char section[256] = "";
    while (fgets(line, sizeof(line), f)) {
        char* p = line;
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || *p == ';' || *p == '#') continue; /* comments */

        /* Section [name] */
        if (*p == '[') {
            p++;
            char* end = strchr(p, ']');
            if (end) {
                *end = '\0';
                strncpy(section, p, sizeof(section) - 1);
                section[sizeof(section) - 1] = '\0';
            }
            continue;
        }

        /* key = value or key: value */
        char* eq = strchr(p, '=');
        if (!eq) eq = strchr(p, ':');
        if (!eq) continue;

        *eq = '\0';
        char* key = p;
        char* val = eq + 1;

        /* Trim key */
        char* end = key + strlen(key) - 1;
        while (end >= key && isspace((unsigned char)*end)) *end-- = '\0';

        /* Trim val */
        while (*val && isspace((unsigned char)*val)) val++;
        end = val + strlen(val) - 1;
        while (end >= val && isspace((unsigned char)*end)) *end-- = '\0';

        /* Remove surrounding quotes */
        if (strlen(val) >= 2 && val[0] == '"' && val[strlen(val)-1] == '"') {
            val[strlen(val)-1] = '\0';
            val++;
        }

        /* Build full key: section.key or just key */
        char full_key[2304];
        if (section[0]) {
            int n = snprintf(full_key, sizeof(full_key), "%s.%s", section, key);
            if (n >= (int)sizeof(full_key)) continue;
        } else {
            strncpy(full_key, key, sizeof(full_key) - 1);
        }

        if (cfg->count < MAX_KEYS) {
            cfg->keys[cfg->count] = strdup(full_key);
            cfg->vals[cfg->count] = strdup(val);
            cfg->count++;
        }
    }
    fclose(f);
    return cfg;
}

void ex_config_free(ex_config_t* cfg) {
    if (!cfg) return;
    for (int i = 0; i < cfg->count; i++) {
        free(cfg->keys[i]);
        free(cfg->vals[i]);
    }
    free(cfg->path);
    free(cfg);
}

const char* ex_config_get(const ex_config_t* cfg, const char* key, const char* def) {
    if (!cfg || !key) return def;
    for (int i = 0; i < cfg->count; i++) {
        if (strcmp(cfg->keys[i], key) == 0)
            return cfg->vals[i];
    }
    return def;
}
