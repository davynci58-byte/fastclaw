/*
 * tools.c — Tool registry and built-in tools for Fastclaw
 *
 * License: MIT
 */

#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <time.h>

/* ----------------------------------------------------------------- */
/* Tool Registry                                                      */
/* ----------------------------------------------------------------- */

#define MAX_TOOLS 64

struct ex_tool_registry {
    ex_tool_t* tools[MAX_TOOLS];
    int count;
};

ex_tool_registry_t* ex_tool_registry_create(void) {
    return (ex_tool_registry_t*)calloc(1, sizeof(ex_tool_registry_t));
}

void ex_tool_registry_destroy(ex_tool_registry_t* reg) {
    if (!reg) return;
    for (int i = 0; i < reg->count; i++) {
        ex_tool_destroy(reg->tools[i]);
    }
    free(reg);
}

int ex_tool_registry_register(ex_tool_registry_t* reg, ex_tool_t* tool) {
    if (!reg || !tool) return EX_ERR_INVALID;
    if (reg->count >= MAX_TOOLS) return EX_ERR_MEMORY;
    reg->tools[reg->count++] = tool;
    return EX_OK;
}

ex_tool_t* ex_tool_registry_find(ex_tool_registry_t* reg, const char* name) {
    if (!reg || !name) return NULL;
    for (int i = 0; i < reg->count; i++) {
        const ex_tool_spec_t* spec = ex_tool_spec(reg->tools[i]);
        if (spec && spec->name && strcmp(spec->name, name) == 0) {
            return reg->tools[i];
        }
    }
    return NULL;
}

int ex_tool_registry_count(ex_tool_registry_t* reg) {
    return reg ? reg->count : 0;
}

ex_tool_t* ex_tool_registry_get(ex_tool_registry_t* reg, int index) {
    if (!reg || index < 0 || index >= reg->count) return NULL;
    return reg->tools[index];
}

/* ----------------------------------------------------------------- */
/* ex_tool_t implementation                                           */
/* ----------------------------------------------------------------- */

struct ex_tool {
    ex_tool_spec_t spec_copy;      /* Owned copy of the spec strings */
    ex_tool_callback_t cb;
};

ex_tool_t* ex_tool_create(const ex_tool_spec_t* spec, ex_tool_callback_t cb) {
    if (!spec || !spec->name || !cb.execute) return NULL;
    ex_tool_t* t = (ex_tool_t*)calloc(1, sizeof(ex_tool_t));
    if (!t) return NULL;

    /* Copy spec strings so they remain valid */
    t->spec_copy.name = strdup(spec->name);
    t->spec_copy.description = spec->description ? strdup(spec->description) : NULL;
    t->spec_copy.parameters_json = spec->parameters_json ? strdup(spec->parameters_json) : NULL;
    t->cb = cb;
    return t;
}

void ex_tool_destroy(ex_tool_t* tool) {
    if (!tool) return;
    free((void*)tool->spec_copy.name);
    free((void*)tool->spec_copy.description);
    free((void*)tool->spec_copy.parameters_json);
    free(tool);
}

const ex_tool_spec_t* ex_tool_spec(ex_tool_t* tool) {
    return tool ? &tool->spec_copy : NULL;
}

int ex_tool_execute(ex_tool_t* tool, const char* args_json, char* out, size_t out_size) {
    if (!tool || !tool->cb.execute) return EX_ERR_INVALID;
    return tool->cb.execute(&tool->spec_copy, args_json, out, out_size, tool->cb.userdata);
}

/* ----------------------------------------------------------------- */
/* JSON escaping helper for string building                           */
/* ----------------------------------------------------------------- */

static void escape_json_str(ex_string_t* out, const char* str) {
    if (!str) {
        ex_string_append_cstr(out, "\"\"");
        return;
    }
    ex_string_append(out, "\"", 1);
    for (const char* p = str; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            ex_string_append(out, "\\", 1);
            ex_string_append(out, (const char*)&c, 1);
        } else if (c == '\n') {
            ex_string_append(out, "\\n", 2);
        } else if (c == '\r') {
            ex_string_append(out, "\\r", 2);
        } else if (c == '\t') {
            ex_string_append(out, "\\t", 2);
        } else if (c < 0x20) {
            char hex[8];
            snprintf(hex, sizeof(hex), "\\u%04x", c);
            ex_string_append(out, hex, strlen(hex));
        } else {
            ex_string_append(out, (const char*)&c, 1);
        }
    }
    ex_string_append(out, "\"", 1);
}

/* ----------------------------------------------------------------- */
/* Build the OpenAI "tools" JSON array from the registry              */
/* ----------------------------------------------------------------- */

char* ex_tool_registry_build_tools_json(ex_tool_registry_t* reg) {
    if (!reg || reg->count == 0) return NULL;

    ex_string_t out = ex_string_create(4096);
    ex_string_append_cstr(&out, "[");

    for (int i = 0; i < reg->count; i++) {
        const ex_tool_spec_t* spec = ex_tool_spec(reg->tools[i]);
        if (!spec || !spec->name) continue;

        if (i > 0) ex_string_append_cstr(&out, ",");

        ex_string_append_cstr(&out, "{\"type\":\"function\",\"function\":{");
        ex_string_append_cstr(&out, "\"name\":");
        escape_json_str(&out, spec->name);
        ex_string_append_cstr(&out, ",\"description\":");
        escape_json_str(&out, spec->description ? spec->description : "");
        ex_string_append_cstr(&out, ",\"parameters\":");
        if (spec->parameters_json) {
            ex_string_append_cstr(&out, spec->parameters_json);
        } else {
            /* Minimal default: empty object schema */
            ex_string_append_cstr(&out, "{\"type\":\"object\",\"properties\":{}}");
        }
        ex_string_append_cstr(&out, "}}");
    }
    ex_string_append_cstr(&out, "]");

    if (out.len <= 2) {
        /* Empty array */
        ex_string_free(&out);
        return NULL;
    }

    return out.data; /* caller must free */
}

/* ----------------------------------------------------------------- */
/* Built-in tool: exec_command                                        */
/* ----------------------------------------------------------------- */

/* JSON schema for exec_command parameters */
static const char* EXEC_COMMAND_PARAMS =
    "{\"type\":\"object\",\"properties\":{"
    "\"command\":{\"type\":\"string\",\"description\":\"Shell command to execute\"}"
    "},\"required\":[\"command\"]}";

static int tool_exec_command(const ex_tool_spec_t* spec,
                              const char* args_json,
                              char* out, size_t out_size,
                              void* userdata) {
    (void)spec;
    (void)userdata;

    if (!args_json || !*args_json) {
        strncpy(out, "{\"error\":\"No arguments provided\"}", out_size - 1);
        return EX_OK;
    }

    ex_json_t* jargs = ex_json_parse(args_json, strlen(args_json));
    if (!jargs || jargs->type != EX_JSON_OBJECT) {
        strncpy(out, "{\"error\":\"Invalid arguments JSON\"}", out_size - 1);
        ex_json_free(jargs);
        return EX_OK;
    }

    const char* command = NULL;
    for (size_t i = 0; i < jargs->object.count; i++) {
        if (strcmp(jargs->object.keys[i].data, "command") == 0 &&
            jargs->object.values[i]->type == EX_JSON_STRING) {
            command = jargs->object.values[i]->s.data;
            break;
        }
    }

    if (!command) {
        strncpy(out, "{\"error\":\"Missing 'command' argument\"}", out_size - 1);
        ex_json_free(jargs);
        return EX_OK;
    }

    /* strdup BEFORE freeing the JSON — command points into JSON memory! */
    char* cmd_dup = strdup(command);
    ex_json_free(jargs);

    /* Safety: refuse dangerous commands */
    const char* forbidden[] = {"rm -rf /", "mkfs.", ":(){ :|:& };:", NULL};
    for (int i = 0; forbidden[i]; i++) {
        if (strstr(cmd_dup, forbidden[i]) != NULL) {
            snprintf(out, out_size, "{\"error\":\"Command blocked for safety: '%s'\"}", cmd_dup);
            free(cmd_dup);
            return EX_OK;
        }
    }

    /* Execute via popen */
    FILE* fp = popen(cmd_dup, "r");
    if (!fp) {
        snprintf(out, out_size, "{\"error\":\"Failed to execute command\"}");
        return EX_OK;
    }

    ex_string_t result = ex_string_create(out_size);
    char buf[4096];
    while (fgets(buf, sizeof(buf), fp) != NULL) {
        if (result.len + strlen(buf) + 1 > out_size) {
            ex_string_append_cstr(&result, "...[truncated]");
            break;
        }
        ex_string_append_cstr(&result, buf);
    }
    int exit_code = pclose(fp);
    free(cmd_dup);

    /* Build JSON result */
    ex_string_t json_out = ex_string_create(out_size + 256);
    ex_string_append_cstr(&json_out, "{\"exit_code\":");
    char code_str[16];
    snprintf(code_str, sizeof(code_str), "%d", exit_code);
    ex_string_append_cstr(&json_out, code_str);
    ex_string_append_cstr(&json_out, ",\"stdout\":");
    escape_json_str(&json_out, result.data ? result.data : "");
    ex_string_append_cstr(&json_out, "}");

    ex_string_free(&result);

    strncpy(out, json_out.data, out_size - 1);
    out[out_size - 1] = '\0';
    ex_string_free(&json_out);
    return EX_OK;
}

/* ----------------------------------------------------------------- */
/* Built-in tool: read_file                                           */
/* ----------------------------------------------------------------- */

static const char* READ_FILE_PARAMS =
    "{\"type\":\"object\",\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"Absolute path to the file to read\"}"
    "},\"required\":[\"path\"]}";

static int tool_read_file(const ex_tool_spec_t* spec,
                           const char* args_json,
                           char* out, size_t out_size,
                           void* userdata) {
    (void)spec;
    (void)userdata;

    if (!args_json || !*args_json) {
        strncpy(out, "{\"error\":\"No arguments provided\"}", out_size - 1);
        return EX_OK;
    }

    ex_json_t* jargs = ex_json_parse(args_json, strlen(args_json));
    if (!jargs || jargs->type != EX_JSON_OBJECT) {
        strncpy(out, "{\"error\":\"Invalid arguments JSON\"}", out_size - 1);
        ex_json_free(jargs);
        return EX_OK;
    }

    const char* path = NULL;
    for (size_t i = 0; i < jargs->object.count; i++) {
        if (strcmp(jargs->object.keys[i].data, "path") == 0 &&
            jargs->object.values[i]->type == EX_JSON_STRING) {
            path = jargs->object.values[i]->s.data;
            break;
        }
    }
    char* path_dup = path ? strdup(path) : NULL;
    ex_json_free(jargs);

    if (!path_dup) {
        strncpy(out, "{\"error\":\"Missing 'path' argument\"}", out_size - 1);
        return EX_OK;
    }

    FILE* fp = fopen(path_dup, "rb");
    if (!fp) {
        snprintf(out, out_size, "{\"error\":\"Cannot open file: %s\"}", path_dup);
        free(path_dup);
        return EX_OK;
    }

    /* Read file into buffer */
    ex_string_t content = ex_string_create(out_size / 2);
    char buf[4096];
    size_t total = 0;
    size_t limit = out_size / 2; /* conservative limit for JSON output */
    while (total < limit) {
        size_t n = fread(buf, 1, sizeof(buf), fp);
        if (n == 0) break;
        ex_string_append(&content, buf, n);
        total += n;
    }
    int was_truncated = (total >= limit && !feof(fp));
    fclose(fp);

    if (was_truncated) {
        ex_string_append_cstr(&content, "...[truncated]");
    }

    ex_string_t json_out = ex_string_create(out_size);
    ex_string_append_cstr(&json_out, "{\"path\":");
    escape_json_str(&json_out, path_dup);
    ex_string_append_cstr(&json_out, ",\"content\":");
    escape_json_str(&json_out, content.data ? content.data : "");
    ex_string_append_cstr(&json_out, ",\"size_bytes\":");
    char size_str[32];
    snprintf(size_str, sizeof(size_str), "%zu", total);
    ex_string_append_cstr(&json_out, size_str);
    ex_string_append_cstr(&json_out, "}");

    ex_string_free(&content);

    strncpy(out, json_out.data, out_size - 1);
    out[out_size - 1] = '\0';
    ex_string_free(&json_out);
    free(path_dup);
    return EX_OK;
}

/* ----------------------------------------------------------------- */
/* Built-in tool: write_file                                          */
/* ----------------------------------------------------------------- */

static const char* WRITE_FILE_PARAMS =
    "{\"type\":\"object\",\"properties\":{"
    "\"path\":{\"type\":\"string\",\"description\":\"Absolute path to write the file to\"},"
    "\"content\":{\"type\":\"string\",\"description\":\"Content to write to the file\"}"
    "},\"required\":[\"path\",\"content\"]}";

static int tool_write_file(const ex_tool_spec_t* spec,
                            const char* args_json,
                            char* out, size_t out_size,
                            void* userdata) {
    (void)spec;
    (void)userdata;

    if (!args_json || !*args_json) {
        strncpy(out, "{\"error\":\"No arguments provided\"}", out_size - 1);
        return EX_OK;
    }

    ex_json_t* jargs = ex_json_parse(args_json, strlen(args_json));
    if (!jargs || jargs->type != EX_JSON_OBJECT) {
        strncpy(out, "{\"error\":\"Invalid arguments JSON\"}", out_size - 1);
        ex_json_free(jargs);
        return EX_OK;
    }

    const char* path = NULL;
    const char* content = NULL;
    for (size_t i = 0; i < jargs->object.count; i++) {
        if (strcmp(jargs->object.keys[i].data, "path") == 0 &&
            jargs->object.values[i]->type == EX_JSON_STRING) {
            path = jargs->object.values[i]->s.data;
        }
        if (strcmp(jargs->object.keys[i].data, "content") == 0 &&
            jargs->object.values[i]->type == EX_JSON_STRING) {
            content = jargs->object.values[i]->s.data;
        }
    }
    char* wf_path = path ? strdup(path) : NULL;
    char* wf_content = content ? strdup(content) : NULL;
    ex_json_free(jargs);

    if (!wf_path) {
        free(wf_content);
        strncpy(out, "{\"error\":\"Missing 'path' argument\"}", out_size - 1);
        return EX_OK;
    }
    if (!wf_content) {
        free(wf_path);
        strncpy(out, "{\"error\":\"Missing 'content' argument\"}", out_size - 1);
        return EX_OK;
    }

    /* Safety: refuse paths that could be destructive */
    const char* dangerous[] = {"/etc/shadow", "/etc/sudoers", "/etc/passwd", NULL};
    for (int i = 0; dangerous[i]; i++) {
        if (strcmp(wf_path, dangerous[i]) == 0) {
            snprintf(out, out_size, "{\"error\":\"Writing to '%s' is blocked for safety\"}", wf_path);
            free(wf_path);
            free(wf_content);
            return EX_OK;
        }
    }

    FILE* fp = fopen(wf_path, "wb");
    if (!fp) {
        snprintf(out, out_size, "{\"error\":\"Cannot write file: %s\"}", wf_path);
        free(wf_path);
        free(wf_content);
        return EX_OK;
    }

    size_t written = fwrite(wf_content, 1, strlen(wf_content), fp);
    fclose(fp);

    snprintf(out, out_size, "{\"path\":\"%s\",\"written\":%zu,\"success\":true}", wf_path, written);
    free(wf_path);
    free(wf_content);
    return EX_OK;
}

/* ----------------------------------------------------------------- */
/* Built-in tool: web_fetch                                           */
/* ----------------------------------------------------------------- */

static const char* WEB_FETCH_PARAMS =
    "{\"type\":\"object\",\"properties\":{"
    "\"url\":{\"type\":\"string\",\"description\":\"URL to fetch\"}"
    "},\"required\":[\"url\"]}";

static int tool_web_fetch(const ex_tool_spec_t* spec,
                           const char* args_json,
                           char* out, size_t out_size,
                           void* userdata) {
    (void)spec;
    (void)userdata;

    if (!args_json || !*args_json) {
        strncpy(out, "{\"error\":\"No arguments provided\"}", out_size - 1);
        return EX_OK;
    }

    ex_json_t* jargs = ex_json_parse(args_json, strlen(args_json));
    if (!jargs || jargs->type != EX_JSON_OBJECT) {
        strncpy(out, "{\"error\":\"Invalid arguments JSON\"}", out_size - 1);
        ex_json_free(jargs);
        return EX_OK;
    }

    const char* url = NULL;
    for (size_t i = 0; i < jargs->object.count; i++) {
        if (strcmp(jargs->object.keys[i].data, "url") == 0 &&
            jargs->object.values[i]->type == EX_JSON_STRING) {
            url = jargs->object.values[i]->s.data;
            break;
        }
    }

    char* url_dup = url ? strdup(url) : NULL;
    ex_json_free(jargs);

    if (!url_dup) {
        strncpy(out, "{\"error\":\"Missing 'url' argument\"}", out_size - 1);
        return EX_OK;
    }

    /* Use curl CLI for simplicity */
    char cmd[8192];
    int n = snprintf(cmd, sizeof(cmd),
        "curl -s -L --max-time 15 \"%s\" 2>/dev/null", url_dup);
    free(url_dup);
    if (n >= (int)sizeof(cmd)) {
        strncpy(out, "{\"error\":\"URL too long\"}", out_size - 1);
        return EX_OK;
    }

    FILE* fp = popen(cmd, "r");
    if (!fp) {
        strncpy(out, "{\"error\":\"Failed to execute curl\"}", out_size - 1);
        return EX_OK;
    }

    ex_string_t content = ex_string_create(out_size / 2);
    char buf[4096];
    size_t limit = out_size / 2;
    while (content.len < limit && fgets(buf, sizeof(buf), fp)) {
        ex_string_append_cstr(&content, buf);
    }
    int status = pclose(fp);

    if (status != 0) {
        ex_string_free(&content);
        snprintf(out, out_size, "{\"error\":\"curl failed with exit code %d\"}", status);
        return EX_OK;
    }

    ex_string_t json_out = ex_string_create(out_size);
    ex_string_append_cstr(&json_out, "{\"url\":");
    escape_json_str(&json_out, url);
    ex_string_append_cstr(&json_out, ",\"content\":");
    escape_json_str(&json_out, content.data ? content.data : "");
    ex_string_append_cstr(&json_out, "}");

    ex_string_free(&content);

    strncpy(out, json_out.data, out_size - 1);
    out[out_size - 1] = '\0';
    ex_string_free(&json_out);
    return EX_OK;
}

/* ----------------------------------------------------------------- */
/* Built-in tool: web_search                                          */
/* ----------------------------------------------------------------- */

static const char* WEB_SEARCH_PARAMS =
    "{\"type\":\"object\",\"properties\":{"
    "\"query\":{\"type\":\"string\",\"description\":\"Search query string\"}"
    "},\"required\":[\"query\"]}";

static int tool_web_search(const ex_tool_spec_t* spec,
                            const char* args_json,
                            char* out, size_t out_size,
                            void* userdata) {
    (void)spec;
    (void)userdata;

    if (!args_json || !*args_json) {
        strncpy(out, "{\"error\":\"No arguments provided\"}", out_size - 1);
        return EX_OK;
    }

    ex_json_t* jargs = ex_json_parse(args_json, strlen(args_json));
    if (!jargs || jargs->type != EX_JSON_OBJECT) {
        strncpy(out, "{\"error\":\"Invalid arguments JSON\"}", out_size - 1);
        ex_json_free(jargs);
        return EX_OK;
    }

    const char* query = NULL;
    for (size_t i = 0; i < jargs->object.count; i++) {
        if (strcmp(jargs->object.keys[i].data, "query") == 0 &&
            jargs->object.values[i]->type == EX_JSON_STRING) {
            query = jargs->object.values[i]->s.data;
            break;
        }
    }
    char* query_dup = query ? strdup(query) : NULL;
    ex_json_free(jargs);

    if (!query_dup) {
        strncpy(out, "{\"error\":\"Missing 'query' argument\"}", out_size - 1);
        return EX_OK;
    }

    /* Try to use a search API if configured, otherwise use a simple approach */
    const char* search_api_key = getenv("SEARCH_API_KEY");
    if (search_api_key && search_api_key[0]) {
        /* Use SerpAPI or similar - construct a simple URL search */
        char encoded_query[2048];
        size_t pos = 0;
        for (const char* p = query_dup; *p && pos < sizeof(encoded_query) - 4; p++) {
            unsigned char c = (unsigned char)*p;
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                encoded_query[pos++] = c;
            } else if (c == ' ') {
                encoded_query[pos++] = '+';
            } else {
                snprintf(encoded_query + pos, sizeof(encoded_query) - pos, "%%%02X", c);
                pos += 3;
            }
        }
        encoded_query[pos] = '\0';

        /* Try Brave Search API (free tier, requires API key) */
        char cmd[12288];
        int n = snprintf(cmd, sizeof(cmd),
            "curl -s -H \"Accept: application/json\" "
            "-H \"X-Subscription-Token: %s\" "
            "\"https://api.search.brave.com/res/v1/web/search?q=%s&count=5\" 2>/dev/null",
            search_api_key, encoded_query);

        if (n < (int)sizeof(cmd)) {
            FILE* fp = popen(cmd, "r");
            if (fp) {
                ex_string_t result = ex_string_create(out_size / 2);
                char buf[4096];
                while (fgets(buf, sizeof(buf), fp)) {
                    if (result.len + strlen(buf) + 1 > out_size / 2) {
                        ex_string_append_cstr(&result, "...[truncated]");
                        break;
                    }
                    ex_string_append_cstr(&result, buf);
                }
                pclose(fp);

                ex_string_t json_out = ex_string_create(out_size);
                ex_string_append_cstr(&json_out, "{\"query\":");
                escape_json_str(&json_out, query_dup);
                ex_string_append_cstr(&json_out, ",\"results\":");
                if (result.data) {
                    ex_string_append_cstr(&json_out, result.data);
                } else {
                    ex_string_append_cstr(&json_out, "\"no results\"");
                }
                ex_string_append_cstr(&json_out, "}");

                ex_string_free(&result);

                strncpy(out, json_out.data, out_size - 1);
                out[out_size - 1] = '\0';
                ex_string_free(&json_out);
                return EX_OK;
            }
        }
    }

    /* Fallback: return not configured */
    snprintf(out, out_size,
        "{\"query\":\"%s\",\"error\":\"Web search not configured. "
        "Set SEARCH_API_KEY environment variable for Brave Search.\"}",
        query_dup);
    free(query_dup);
    return EX_OK;
}

/* ----------------------------------------------------------------- */
/* Built-in tool: current_date                                        */
/* ----------------------------------------------------------------- */

static const char* CURRENT_DATE_PARAMS =
    "{\"type\":\"object\",\"properties\":{}}";

static int tool_current_date(const ex_tool_spec_t* spec,
                              const char* args_json,
                              char* out, size_t out_size,
                              void* userdata) {
    (void)spec;
    (void)args_json;
    (void)userdata;

    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    char buf[128];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z", tm_info);

    snprintf(out, out_size, "{\"datetime\":\"%s\"}", buf);
    return EX_OK;
}

/* ----------------------------------------------------------------- */
/* Register all built-in tools                                        */
/* ----------------------------------------------------------------- */

int ex_tools_register_builtins(ex_tool_registry_t* reg) {
    if (!reg) return EX_ERR_INVALID;

    int ret;

    ex_tool_spec_t exec_spec = {
        .name = "exec_command",
        .description = "Execute a shell command and return its output",
        .parameters_json = EXEC_COMMAND_PARAMS,
    };
    ex_tool_callback_t exec_cb = { .execute = tool_exec_command };
    ex_tool_t* t = ex_tool_create(&exec_spec, exec_cb);
    if (!t) return EX_ERR_MEMORY;
    ret = ex_tool_registry_register(reg, t);
    if (ret != EX_OK) { ex_tool_destroy(t); return ret; }

    ex_tool_spec_t read_spec = {
        .name = "read_file",
        .description = "Read the contents of a file at the given path",
        .parameters_json = READ_FILE_PARAMS,
    };
    ex_tool_callback_t read_cb = { .execute = tool_read_file };
    t = ex_tool_create(&read_spec, read_cb);
    if (!t) return EX_ERR_MEMORY;
    ret = ex_tool_registry_register(reg, t);
    if (ret != EX_OK) { ex_tool_destroy(t); return ret; }

    ex_tool_spec_t write_spec = {
        .name = "write_file",
        .description = "Write content to a file at the given path",
        .parameters_json = WRITE_FILE_PARAMS,
    };
    ex_tool_callback_t write_cb = { .execute = tool_write_file };
    t = ex_tool_create(&write_spec, write_cb);
    if (!t) return EX_ERR_MEMORY;
    ret = ex_tool_registry_register(reg, t);
    if (ret != EX_OK) { ex_tool_destroy(t); return ret; }

    ex_tool_spec_t fetch_spec = {
        .name = "web_fetch",
        .description = "Fetch a URL and return its content",
        .parameters_json = WEB_FETCH_PARAMS,
    };
    ex_tool_callback_t fetch_cb = { .execute = tool_web_fetch };
    t = ex_tool_create(&fetch_spec, fetch_cb);
    if (!t) return EX_ERR_MEMORY;
    ret = ex_tool_registry_register(reg, t);
    if (ret != EX_OK) { ex_tool_destroy(t); return ret; }

    ex_tool_spec_t search_spec = {
        .name = "web_search",
        .description = "Search the web for information. Set SEARCH_API_KEY env var for Brave Search API.",
        .parameters_json = WEB_SEARCH_PARAMS,
    };
    ex_tool_callback_t search_cb = { .execute = tool_web_search };
    t = ex_tool_create(&search_spec, search_cb);
    if (!t) return EX_ERR_MEMORY;
    ret = ex_tool_registry_register(reg, t);
    if (ret != EX_OK) { ex_tool_destroy(t); return ret; }

    ex_tool_spec_t date_spec = {
        .name = "current_date",
        .description = "Get the current date, time, and timezone",
        .parameters_json = CURRENT_DATE_PARAMS,
    };
    ex_tool_callback_t date_cb = { .execute = tool_current_date };
    t = ex_tool_create(&date_spec, date_cb);
    if (!t) return EX_ERR_MEMORY;
    ret = ex_tool_registry_register(reg, t);
    if (ret != EX_OK) { ex_tool_destroy(t); return ret; }

    return EX_OK;
}
