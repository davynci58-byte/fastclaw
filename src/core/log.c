#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>

static ex_log_level_t g_level = EX_LOG_INFO;
static ex_log_fn g_callback = NULL;
static void* g_cb_userdata = NULL;

static const char* level_str(ex_log_level_t lv) {
    switch (lv) {
        case EX_LOG_DEBUG: return "DEBUG";
        case EX_LOG_INFO:  return "INFO";
        case EX_LOG_WARN:  return "WARN";
        case EX_LOG_ERROR: return "ERROR";
        default:           return "?";
    }
}

void ex_log_set_level(ex_log_level_t level) {
    g_level = level;
}

void ex_log_set_callback(ex_log_fn cb, void* userdata) {
    g_callback = cb;
    g_cb_userdata = userdata;
}

void ex_log(ex_log_level_t level, const char* fmt, ...) {
    if (level < g_level) return;

    char buf[4096];
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    int off = strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tm_info);
    off += snprintf(buf + off, sizeof(buf) - off, " [%s] ", level_str(level));

    va_list args;
    va_start(args, fmt);
    vsnprintf(buf + off, sizeof(buf) - off, fmt, args);
    va_end(args);

    if (g_callback) {
        g_callback(level, buf, g_cb_userdata);
    } else {
        fprintf(stderr, "%s\n", buf);
    }
}
