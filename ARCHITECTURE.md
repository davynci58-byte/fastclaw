# Fastclaw — Architecture Document

> **Version:** 0.1.0 (evolving)
> **Language:** C11
> **Build:** CMake 3.16+
> **License:** MIT

---

## 1. Table of Contents

1. [Project Name Evaluation](#1-project-name-evaluation)
2. [Project Structure](#2-project-structure)
3. [Core Components](#3-core-components)
4. [Data Flow](#4-data-flow)
5. [Module Interfaces](#5-module-interfaces)
6. [Build System](#6-build-system)
7. [Concurrency Model](#7-concurrency-model)
8. [HTTP Client Strategy](#8-http-client-strategy)
9. [Minimum Viable Product](#9-minimum-viable-product)
10. [Roadmap](#10-roadmap)

---

## 1. Project Name Evaluation

### "Fastclaw"

**Thematic fit:** Excellent. The sword of Arthurian legend — a forged, singular weapon for a singular purpose. Conveys precision, strength, and C-like closeness to the metal.

**Practical concerns:**
- Common word, moderate search-engine clutter (software projects, movies, games named Fastclaw)
- GitHub: 1,000+ repositories with "fastclaw" in the name
- Domain: fastclaw.dev, fastclaw.io are taken
- Memorable, pronounceable, cross-culture

**Verdict:** Good name. Keep it for now.

### 5 Alternatives

| Name | Rationale | Domain Availability |
|------|-----------|-------------------|
| **Sigil** | A sigil is a symbol of power — fitting for an AI gateway. Short, memorable, uncommon in open source. | sigil.dev ✓ |
| **Ferrum** | Latin for "iron" — evokes the metal of swords, the C language's closeness to hardware, strength. | ferrum.dev ✓ |
| **Edgewise** | Conveys running at the edge, cutting-edge, "sideways wisdom" of an agent. | edgewise.dev ✓ |
| **Mote** | A tiny speck of intelligence — humble, honest about being lightweight. | mote.dev ✗ |
| **Gatekeep** | Self-explanatory: it keeps the gate between channels and AI. Slightly edgy. | gatekeep.dev ✓ |

---

## 2. Project Structure

```
fastclaw/
├── CMakeLists.txt                  # Top-level build (library + targets)
├── README.md                       # Getting started
├── ARCHITECTURE.md                 # This document
├── LICENSE                         # MIT
├── fastclaw.conf.example          # Reference config
├── .gitignore
│
├── include/
│   └── fastclaw/
│       └── fastclaw.h             # Single public header (the whole API)
│       └── channels/               # Future: per-channel public headers
│
├── src/
│   ├── core/                       # Platform-independent core engine
│   │   ├── gateway.c               # Main event loop, lifecycle
│   │   ├── config.c                # INI-style config parser
│   │   ├── json.c                  # Recursive-descent JSON parser
│   │   ├── session.c               # In-memory hash-table session store
│   │   ├── registry.c              # Provider + channel plugin registries
│   │   ├── string.c                # Dynamic string, buffer, error state
│   │   ├── plugin.c                # dlopen/LoadLibrary wrapper
│   │   └── log.c                   # Structured logging
│   │
│   ├── channels/                   # Channel backend implementations
│   │   ├── telegram.c              # Telegram Bot API (polling)
│   │   ├── discord.c               # Discord Bot API (gateway)
│   │   ├── signal.c                # Signal CLI/DBus
│   │   └── whatsapp.c              # WhatsApp Web/cloud (future)
│   │
│   └── providers/                  # AI provider implementations
│       ├── openai.c                # OpenAI-compatible API
│       ├── anthropic.c             # Anthropic Claude Messages API
│       ├── nvidia.c                # NVIDIA NIM (OpenAI-compatible)
│       └── ollama.c                # Ollama local API (OpenAI-compatible)
│
├── tests/
│   └── test_core.c                 # Core module unit tests
│
├── examples/
│   └── demo.c                      # End-to-end capability demonstration
│
├── cmake/                          # CMake helper modules
│   └── FindCURL.cmake              # Libcurl CMake finder
│
├── scripts/
    ├── build.sh                    # Quick build helper
    └── test.sh                     # Test runner
```

### Design Rationale

- **Single header** (`fastclaw.h`): Keeps the public API surface explicit and reviewable. Users include one file. Internal details stay in `.c` files.
- **Flat provider/channel modules**: Each provider or channel is a single `.c` file with a single registration function. Easy to add, remove, or conditionally compile.
- **No nested include dirs**: `#include "fastclaw/fastclaw.h"` is the one public include path. Channel/provider consumers use the registry, not direct includes.

---

## 3. Core Components

### 3.1 Gateway (`src/core/gateway.c`)

The gateway is the central orchestrator. It owns the event loop, ties providers to channels, and manages lifecycle.

```c
typedef struct {
    ex_config_t*            config;       // Loaded configuration
    ex_provider_registry_t* providers;    // Registered AI backends
    ex_channel_registry_t*  channels;     // Registered messaging backends
    ex_session_store_t*     sessions;     // Conversation state
    bool                    running;      // Event-loop guard
} ex_gateway_t;
```

**Lifecycle:**
1. `ex_gateway_create(path)` — load config, create registries + session store
2. `ex_gateway_register_provider(gw, "openai")` — register a named provider
3. `ex_gateway_register_channel(gw, "telegram")` — register a named channel
4. `ex_gateway_run(gw)` — start event loop (blocks until SIGINT/SIGTERM)
5. `ex_gateway_stop(gw)` — signal stop
6. `ex_gateway_destroy(gw)` — clean up all resources

**Event loop (current):** Poll-based, 100 ms sleep cycle. Future versions will use `poll()`/`epoll()`/`kqueue` or `IOCP` for event-driven I/O.

### 3.2 Provider Abstraction (`src/core/registry.c`)

A registry-backed plugin system for AI backends. Providers register a vtable struct, and instances are created on demand.

```c
typedef struct {
    const char* name;
    void* (*create)(const ex_config_t* cfg);
    void  (*destroy)(void* p);
    int (*chat)(void* p,
                const char*    system_prompt,
                const char*    messages_json,
                char*          out_buf,
                size_t         out_buf_size,
                int            (*on_token)(const char* token, void* userdata),
                void*          userdata);
    int (*list_models)(void* p, char* out, size_t out_size);
} ex_provider_iface_t;
```

**Key design decisions:**
- Messages are passed as **JSON strings**, not parsed structs — avoids coupling all providers to a common message schema while keeping the C interface simple.
- `on_token` callback enables **streaming** without requiring the provider to manage threads. The provider calls it synchronously during `chat()`.
- **Provider instances** wrap the vtable + private context. `ex_provider_create()` looks up the registry by name and calls the vtable's `create`.

### 3.3 Channel Abstraction (`src/core/registry.c`)

A similar registry pattern for messaging backends.

```c
typedef struct {
    const char* name;
    ex_channel_t* (*create)(const ex_config_t* cfg);
    void          (*destroy)(ex_channel_t* ch);
    int (*connect)(ex_channel_t* ch);
    int (*disconnect)(ex_channel_t* ch);
    int (*send)(ex_channel_t* ch, const char* chat_id, const char* text);
    int (*send_ex)(ex_channel_t* ch, const char* chat_id, const ex_message_t* msg);
    int (*poll)(ex_channel_t* ch, ex_message_t* msg, int timeout_ms);
    void (*set_handler)(ex_channel_t* ch,
                        void (*handler)(const ex_message_t* msg, void* userdata),
                        void* userdata);
} ex_channel_iface_t;
```

**Message struct:**
```c
struct ex_message {
    ex_msg_type_t type;       // TEXT, IMAGE, AUDIO, FILE, STICKER
    const char*   text;       // UTF-8 text content
    const char*   sender_id;  // Platform user ID
    const char*   chat_id;    // Platform conversation ID
    const char*   media_url;  // URL for media messages
    const char*   media_mime; // MIME type
    const char*   provider;   // Originating provider name
    void*         platform_ctx; // Platform-specific context
};
```

**Two modes of operation:**
- **Polling** (`poll` method): The gateway calls `poll()` in the event loop. Channels block for `timeout_ms`. This is the default for HTTP-based backends (Telegram, Signal).
- **Callback** (`set_handler`): For push-based channels (Discord gateway, WebSocket). The channel spawns its own thread or uses the event loop's I/O multiplexing.

### 3.4 Session Manager (`src/core/session.c`)

Manages per-user conversation state with an in-memory hash table.

```c
struct ex_session_store {
    ex_session_entry_t* buckets[SESSION_BUCKETS];  // 256 buckets
    char* file_path;  // Optional: persistence path
};

struct ex_session {
    char id[128];          // User/chat identifier
    char* context;         // JSON-encoded message history
    size_t context_len;
    char* system_prompt;   // Per-session system prompt
    char* provider;        // Preferred provider
    char* model;           // Preferred model
    void* user_data;       // Plugin-accessible opaque data
};
```

**Design:**
- **Hash table** with 256 buckets, djb2 hash, separate chaining. Simple, fast, no external deps.
- **No persistence yet** — sessions live in memory. The `file_path` field is reserved for future JSON-line-based persistence.
- Context is stored as a raw **JSON array of messages** — append-only for simplicity. When context exceeds a configurable limit, oldest messages are evicted.
- Session identity matches `chat_id` from the incoming message — platform-dependent but unambiguous within a single channel.

### 3.5 Tool System (`include/fastclaw/fastclaw.h`)

Tools are callable functions exposed to the AI model. They represent the gateway's ability to act on the world.

```c
typedef struct {
    const char* name;             // Tool name (e.g., "get_weather")
    const char* description;      // Human-readable description
    const char* parameters_json;  // JSON Schema for arguments
} ex_tool_spec_t;

typedef struct {
    int (*execute)(const ex_tool_spec_t* spec,
                   const char* args_json,
                   char* out, size_t out_size,
                   void* userdata);
    void* userdata;
} ex_tool_callback_t;

ex_tool_t* ex_tool_create(const ex_tool_spec_t* spec, ex_tool_callback_t cb);
void       ex_tool_destroy(ex_tool_t* tool);
int        ex_tool_execute(ex_tool_t* tool, const char* args_json,
                            char* out, size_t out_size);
```

**Tool invocation flow (planned):**
1. Gateway sends tool descriptions with the system prompt
2. AI response includes a `tool_calls` block (function calling)
3. Gateway parses the tool call, finds the registered tool, executes it
4. Tool result is sent back to the AI as a "tool" role message
5. AI produces final text response including the tool result

### 3.6 Plugin Loader (`src/core/plugin.c`)

Cross-platform shared library loader for dynamically extending functionality (custom tools, custom providers, custom channels).

```c
void* ex_plugin_load(const char* path);          // dlopen / LoadLibrary
void  ex_plugin_unload(void* handle);            // dlclose / FreeLibrary
int (*ex_plugin_symbol(void* handle, const char* name))(void);  // dlsym / GetProcAddress
```

**Platform abstraction:**
- Linux/macOS: `dlopen`, `dlsym`, `dlclose` from `<dlfcn.h>`
- Windows: `LoadLibraryA`, `GetProcAddress`, `FreeLibrary` from `<windows.h>`

**Plugin contract (convention):**
A plugin shared library exports a `ex_plugin_init` symbol:

```c
// In plugin.so / plugin.dll
int ex_plugin_init(ex_provider_registry_t* providers,
                   ex_channel_registry_t*  channels,
                   ex_session_store_t*     sessions);
```

The gateway calls `ex_plugin_init` after loading, giving the plugin access to register itself.

### 3.7 Configuration (`src/core/config.c`)

Simple INI-style parser. No external dependencies.

**Format:**
```ini
; Comments start with ; or #
[section]
key = value
key: value          # colon separator also works
```

**Lookup:** Keys are stored as `section.key` in a flat array. `ex_config_get(cfg, "openai.model", "gpt-4o")` returns the value or the default.

**Limitations (intentional):**
- No multi-line values
- No interpolation
- No section nesting
- Max 256 keys, 2048 bytes per line
- String array values: comma-separated, split at usage time

For complex configuration, users can point the config loader at a JSON file in the future.

### 3.8 JSON Engine (`src/core/json.c`)

Hand-written recursive-descent JSON parser. Full-featured for a C library.

**Capabilities:**
- Parse: `null`, `true`, `false`, integers, floats, strings (with escapes), arrays, objects
- Stringify: all types to minimal whitespace JSON
- Error handling: returns `NULL` on parse failure
- Approx. 400 lines of C, zero dependencies

**DOM model:**
```c
struct ex_json_value {
    ex_json_type_t type;  // NULL, BOOL, INT, FLOAT, STRING, ARRAY, OBJECT
    union { bool b; int64_t i; double f; ex_string_t s; };
    struct { ex_json_t** items; size_t count, cap; } array;
    struct { ex_string_t* keys; ex_json_t** values; size_t count, cap; } object;
};
```

**Limitations:**
- UTF-16 escape sequences (`\uXXXX`): decoded as `?` placeholder
- Recursive: deep nesting may overflow the C stack (~1,000+ levels)
- No incremental/streaming parsing

### 3.9 Logger (`src/core/log.c`)

Simple structured logger with level filtering and callback support.

```c
typedef enum { EX_LOG_DEBUG, EX_LOG_INFO, EX_LOG_WARN, EX_LOG_ERROR } ex_log_level_t;

void ex_log_set_level(ex_log_level_t level);
void ex_log_set_callback(ex_log_fn cb, void* userdata);
void ex_log(ex_log_level_t level, const char* fmt, ...);
```

**Default output:** Timestamp + level + message to stderr.
**Custom callback:** Redirect logs to a file, syslog, or a channel.

---

## 4. Data Flow

### 4.1 Message In → Response Out

```
  Channel                Gateway Core                Provider
 ┌──────────┐           ┌─────────────────┐         ┌──────────┐
 │ Telegram  │           │                 │         │  OpenAI   │
 │ WebSocket │──poll()──►│ 1. Receive msg  │         │  HTTP API │
 │   or      │           │ 2. Parse type   │         │          │
 │ HTTP poll │           │ 3. Get session │         │          │
 └──────────┘           │ 4. Append hist  │──chat()─►│          │
         ▲              │ 5. Choose prov. │         │          │
         │              │ 6. Format msgs  │◄──resp──│          │
         │              │ 7. Parse resp   │         └──────────┘
         │              │ 8. Tool calls?  │
         │              │ 9. Format reply │
         │              │ 10. Send msg    │
         │              └─────────────────┘
         │              send()        │
         └──────────────────────────────┘
```

### 4.2 Step-by-Step Detail

**A. Receive (Channel → Gateway)**
1. Gateway calls `channel->poll()` in the event loop
2. Channel implementation reads from its platform API (HTTP poll, WebSocket frame, etc.)
3. Returns an `ex_message_t` with chat_id, sender_id, text, and type

**B. Session Resolution**
1. Gateway calls `ex_session_store_get(sessions, message.chat_id)`
2. If no session exists, creates one via `ex_session_create(chat_id)`
3. Appends user message to session context (JSON array of message objects)

**C. Provider Selection**
1. Gateway reads `config.provider` from config or session metadata
2. Looks up provider instance: `ex_provider_create(registry, provider_name, config)`
3. Falls back to default provider if none specified

**D. Chat Completion**
1. Gateway builds messages JSON array from session context
2. Calls `ex_provider_chat(provider, system_prompt, messages_json, ...)`
3. Provider formats HTTP request (JSON body), sends via curl/HTTP client
4. Parses response JSON, extracts content
5. Returns content text in `out_buf`

**E. Tool Execution (optional, planned)**
1. Parse response for `tool_calls` blocks
2. For each tool call: find registered tool by name, execute with parsed args
3. Append tool results to session context as "tool" role messages
4. Send updated context back to provider for final response

**F. Send (Gateway → Channel)**
1. Gateway calls `channel->send(chat_id, response_text)`
2. Channel implementation posts the message to the platform API
3. Gateway appends assistant response to session context

**G. Loop**
1. Return to polling for next message

### 4.3 Streaming Flow (Planned)

For streaming responses, the flow changes slightly:

1. Gateway calls `chat()` with `on_token` callback
2. Provider sends streaming HTTP request (SSE/JSON lines)
3. Each content delta triggers `on_token` → gateway sends a streaming message to the channel (if supported) or buffers tokens
4. On completion, gateway finalizes the response text in the session store

---

## 5. Module Interfaces

### 5.1 AI Provider Interface

```c
// File: include/fastclaw/fastclaw.h (already defined above)

const ex_provider_iface_t openai_iface = {
    .name = "openai",                            // Registry lookup key
    .create = openai_create,                     // Instantiate from config
    .destroy = openai_destroy,                   // Cleanup
    .chat = openai_chat,                         // Chat completion
    .list_models = openai_list_models,           // Available models
};
```

**Provider contract:**
- `create()` receives the global config. Read provider-specific keys with `ex_config_get(cfg, "openai.api_key", ...)`.
- `chat()` is synchronous. For streaming, the `on_token` callback is called for each delta. The function returns the complete response in `out_buf` regardless.
- `body` and `messages_json` are caller-owned. The provider must not hold references after `chat()` returns.
- Return `EX_OK` on success, `EX_ERR_CONFIG` for missing keys, `EX_ERR_PROVIDER` for API errors.

**Currently implemented:** OpenAI, NVIDIA NIM, Anthropic, Ollama.

### 5.2 Channel Backend Interface

```c
// File: include/fastclaw/fastclaw.h (already defined above)

const ex_channel_iface_t telegram_iface = {
    .name = "telegram",                          // Registry lookup key
    .create = telegram_create,                   // Instantiate from config
    .destroy = telegram_destroy,                 // Cleanup
    .connect = telegram_connect,                 // Connect to platform
    .disconnect = telegram_disconnect,           // Disconnect
    .send = telegram_send,                       // Send text message
    .send_ex = telegram_send_ex,                 // Send rich message
    .poll = telegram_poll,                       // Poll for messages
    .set_handler = telegram_set_handler,         // Push message callback
};
```

**Channel contract:**
- `connect()` establishes the connection to the platform (e.g., Telegram's getUpdates long-poll).
- `poll()` blocks for up to `timeout_ms`, returning one message. Returns `EX_OK` with a message, `EX_ERR_TIMEOUT` if no message arrived, or an error code.
- `send()` sends plain text. `send_ex()` sends rich messages (images, files, etc.).
- For push-based channels (WebSocket), `set_handler` sets a callback that the channel calls from its own thread or from the I/O multiplexer.

### 5.3 Tool Plugin Interface

```c
// File: include/fastclaw/fastclaw.h (already defined above)

// === Registration (by the gateway, or by a loaded plugin) ===
ex_tool_t* ex_tool_create(const ex_tool_spec_t* spec, ex_tool_callback_t cb);
void       ex_tool_destroy(ex_tool_t* tool);

// === Execution ===
const ex_tool_spec_t* ex_tool_spec(ex_tool_t* tool);
int ex_tool_execute(ex_tool_t* tool, const char* args_json,
                     char* out, size_t out_size);

// === Plugin loading ===
void* ex_plugin_load(const char* path);       // dlopen/LoadLibrary
void  ex_plugin_unload(void* handle);          // dlclose/FreeLibrary
int (*ex_plugin_symbol(void* handle, const char* name))(void); // dlsym/GetProcAddress
```

**Example plugin (pseudocode for a weather tool):**

```c
// weather_plugin.c
#include "fastclaw/fastclaw.h"

static int weather_execute(const ex_tool_spec_t* spec,
                            const char* args_json,
                            char* out, size_t out_size,
                            void* userdata) {
    // Parse args_json, call weather API, write to out
    snprintf(out, out_size, "{\"temperature\": 22, \"conditions\": \"sunny\"}");
    return EX_OK;
}

int ex_plugin_init(ex_provider_registry_t* providers,
                   ex_channel_registry_t*  channels,
                   ex_session_store_t*     sessions) {
    (void)providers; (void)channels; (void)sessions;

    ex_tool_spec_t spec = {
        .name = "get_weather",
        .description = "Get current weather for a location",
        .parameters_json =
            "{\"type\":\"object\",\"properties\":{"
            "\"location\":{\"type\":\"string\"}"
            "},\"required\":[\"location\"]}"
    };
    ex_tool_callback_t cb = { .execute = weather_execute, .userdata = NULL };
    ex_tool_t* tool = ex_tool_create(&spec, cb);
    // tool must be registered in a tool registry (planned)
    return 0;
}
```

### 5.4 Session Store Interface

```c
// File: include/fastclaw/fastclaw.h (already defined above)

ex_session_store_t* ex_session_store_create(const char* db_path);
void                ex_session_store_destroy(ex_session_store_t* store);

ex_session_t*  ex_session_store_get(ex_session_store_t* store, const char* id);
int            ex_session_store_put(ex_session_store_t* store, ex_session_t* session);
int            ex_session_store_delete(ex_session_store_t* store, const char* id);

ex_session_t*  ex_session_create(const char* id);
void           ex_session_free(ex_session_t* s);
void           ex_session_set_context(ex_session_t* s, const char* ctx, size_t len);
const char*    ex_session_get_context(ex_session_t* s);
```

**Persistence model (future):**
- The session store serializes contexts to a JSON lines file (`sessions.jsonl`).
- On startup, it loads all sessions into memory.
- On each mutation, it appends to the file (append-only for performance).
- Optional: compact the file periodically (rewrite without deleted/evicted sessions).

**Context management strategy:**
- Context is stored as a raw JSON array of `{role, content}` objects.
- Before sending to the provider, the gateway computes token count (approximate: `len / 4` for English).
- If context exceeds the model's context window, oldest messages are removed (with a minimum of 2 messages: system + latest user).

### 5.5 Configuration Interface

```c
// File: include/fastclaw/fastclaw.h (already defined above)

ex_config_t*  ex_config_load(const char* path);   // NULL on failure
void          ex_config_free(ex_config_t* cfg);
const char*   ex_config_get(const ex_config_t* cfg, const char* key, const char* def);
```

**Environment variable fallback pattern** (convention, not enforced by the API):
- Provider implementations check env vars when config keys are missing
- Example: NVIDIA provider checks `NVIDIA_API_KEY` if `nvidia.api_key` is not in config
- Env var name: uppercase, provider-prefixed: `OPENAI_API_KEY`, `ANTHROPIC_API_KEY`

---

## 6. Build System

### 6.1 CMake Structure

```cmake
cmake_minimum_required(VERSION 3.16)
project(fastclaw VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Options
option(EXCALIBUR_BUILD_TESTS "Build tests" ON)
option(EXCALIBUR_BUILD_EXAMPLES "Build examples" ON)
option(EXCALIBUR_USE_CURL "Use libcurl for HTTP" OFF)  # Future: native HTTP client
```

### 6.2 Library Targets

| Target | Type | Source |
|--------|------|--------|
| `fastclaw` | Shared library | `src/core/` + `src/providers/` |
| `fastclaw_static` | Static library | Same sources as shared |
| `fastclaw_test` | Test executable | `tests/test_core.c` → links `fastclaw` |
| `fastclaw_demo` | Demo executable | `examples/demo.c` → links `fastclaw` |

### 6.3 Platform Libraries

| Platform | Libraries |
|----------|-----------|
| Linux | `dl`, `m`, `pthread` (future) |
| macOS | `-framework CoreFoundation` (future: `-framework CFNetwork`) |
| Windows | `ws2_32` (Winsock), no CURL |

### 6.4 Build Commands

```bash
# Standard build
cmake -B build
cmake --build build

# Static library
cmake -B build -DBUILD_SHARED_LIBS=OFF
cmake --build build

# Minimal (no tests, no examples)
cmake -B build -DEXCALIBUR_BUILD_TESTS=OFF -DEXCALIBUR_BUILD_EXAMPLES=OFF
cmake --build build

# Cross-compile (example: arm64 Linux)
cmake -B build -DCMAKE_TOOLCHAIN_FILE=/path/to/aarch64-linux-gnu.toolchain.cmake
cmake --build build

# macOS Universal Binary
cmake -B build -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64"
cmake --build build
```

### 6.5 Dependency Chain

```
fastclaw (shared library)
├── libc (C standard library)
├── dl (Linux: dynamic loading)
├── m (math library, for JSON number parsing)
└── curl (optional, for HTTP; fallback: popen+curl or native sockets)
```

**Current HTTP strategy:** `popen("curl ...")` — works everywhere curl is installed. **Planned replacement:** built-in HTTP client using `epoll`/`kqueue`/`IOCP` + TLS (mbedTLS or BearSSL).

---

## 7. Concurrency Model

### 7.1 Current State: Single-Threaded

The gateway runs a single thread with a simple poll loop. This is sufficient for:
- Low-volume personal usage (1–5 concurrent conversations)
- Polling-based channels (Telegram, Signal)
- Synchronous provider calls

```
Thread 1: Gateway Event Loop
  ┌─────────────────────────────────────┐
  │ while (running) {                   │
  │   for each channel: poll()          │
  │   if message: route + chat() + send │
  │   sleep(100ms)                      │
  │ }                                   │
  └─────────────────────────────────────┘
```

### 7.2 Future: Multi-Threaded / Event-Driven

For production use, the gateway needs:

**Option A: Thread pool per channel**
```
Main Thread: event loop (poll channels, dispatch)
Worker Threads: 1 pool for provider chat() calls (blocking HTTP I/O)
I/O Threads: 1 per push-based channel (Discord WebSocket, etc.)
```

**Option B: Event-driven (single thread, non-blocking I/O)**
```
Main Thread: event loop using epoll/kqueue/IOCP
  ─ poll channels (non-blocking)
  ─ send HTTP requests (non-blocking, via built-in HTTP client)
  ─ process responses as they arrive
```

**Option B is preferred** for Fastclaw's lightweight mandate. It avoids locking, memory overhead of threads, and context switches. A single-threaded event loop with non-blocking I/O can handle thousands of concurrent conversations.

**Where threads are unavoidable:**
- Shared library plugin callbacks that block (must run on a thread pool)
- CPU-bound processing (token counting, JSON parsing of large messages)
- These would use a bounded thread pool (e.g., 4–8 threads) with a work queue

---

## 8. HTTP Client Strategy

### 8.1 Current: Shell-Out to curl

```c
snprintf(cmd, sizeof(cmd),
    "curl -s -X POST \"%s/chat/completions\" "
    "-H \"Content-Type: application/json\" "
    "-H \"Authorization: Bearer %s\" "
    "-d '%s' 2>/dev/null",
    base_url, api_key, body);
FILE* fp = popen(cmd, "r");
```

**Why this is acceptable for MVP:**
- Zero additional dependencies
- Curl is installed on nearly every Linux/macOS/macOS system
- Shell injection risk is mitigated by quoting and the fact that API keys are trusted input

**Why it must be replaced:**
- Fork+exec per request = high latency (~10ms overhead per call)
- No streaming support (popen reads all output before returning)
- No timeout control (easy to hang indefinitely)
- Not portable to Windows (popen exists but curl may not)
- Shell injection risk if user-controlled data enters the URL

### 8.2 Future: Native HTTP Client

A small, synchronous HTTP/1.1 client built into the core library:

```
src/http/
├── http.h              # Public API: ex_http_request()
├── http.c              # DNS resolution + TCP connect + HTTP/1.1 framing
├── tls.c               # TLS wrapper (mbedTLS or BearSSL)
└── tls.h
```

**API design:**
```c
typedef struct {
    const char* method;      // "GET", "POST"
    const char* url;
    const char* headers;     // "\r\n"-separated, null-terminated
    const char* body;
    size_t      body_len;
    int         timeout_ms;  // 0 = no timeout
} ex_http_request_t;

typedef struct {
    int         status_code;
    ex_string_t headers;
    ex_buffer_t body;
} ex_http_response_t;

int ex_http_request(const ex_http_request_t* req, ex_http_response_t* resp);
void ex_http_response_free(ex_http_response_t* resp);
```

**Design goals:**
- < 2,000 lines total
- IPv4 + IPv6
- TLS via mbedTLS (MIT license, small footprint)
- Connection reuse (keep-alive for repeated calls to the same provider)
- No external dependencies beyond libc + mbedTLS

---

## 9. Minimum Viable Product

### 9.1 Definition

The smallest working Fastclaw is a C program that:

1. **Listens** for incoming messages from **one channel** (Telegram, via polling)
2. **Routes** the message through the **session manager** (track per-user history)
3. **Sends** the conversation to **one AI provider** (OpenAI-compatible API)
4. **Returns** the AI's response through the **same channel**

### 9.2 What Already Exists

| Component | Status |
|-----------|--------|
| Core data types (string, buffer, JSON) | ✅ Complete |
| Config parser | ✅ Complete |
| Logger | ✅ Complete |
| Provider registry | ✅ Complete |
| Session store (in-memory) | ✅ Complete |
| Plugin loader | ✅ Complete |
| OpenAI provider | ✅ Complete (uses popen curl) |
| NVIDIA provider | ✅ Complete |
| Anthropic provider | ✅ Complete |
| Ollama provider | ✅ Complete |
| Gateway lifecycle | ✅ Complete (create/destroy/start/stop/run) |
| Gateway event loop | ✅ Basic polling loop |
| **Channel backends** | ❌ Not yet implemented |
| **Tool execution** | ❌ Not yet wired into the pipeline |
| **Native HTTP client** | ❌ Using popen curl |

### 9.3 Remaining Work for MVP

| Priority | Task | Dependencies |
|----------|------|-------------|
| P0 | Implement **Telegram channel** (polling via getUpdates) | None |
| P0 | Wire **message routing** in gateway event loop | Channel + Provider |
| P0 | Build **CLI entry point** (`fastclaw main()`) | All above |
| P1 | Windows support for `getenv`, signals, Sleep | Platform ifdefs |
| P1 | Configurable provider selection per session | Session + Config |

### 9.4 GLib-Free Minimal HTTP (Alternative)

Instead of a full native HTTP client, the MVP can use a **platform-native minimal HTTP helper** that avoids the `popen` overhead:

```c
// src/http/mini_http.c — ~300 lines, sockets only (no TLS)

int ex_http_post_simple(
    const char* host,        // "api.openai.com"
    const char* path,        // "/v1/chat/completions"
    const char* auth_header, // "Authorization: Bearer sk-..."
    const char* body,
    size_t      body_len,
    char*       out_buf,
    size_t      out_buf_size,
    int         timeout_ms
);
```

This connects via TCP socket, sends HTTP/1.1 POST, reads response. TLS can be supported via external tools (stunnel, or simply defer to curl+TLS).

**Trade-off accepted:** No TLS in-process means plaintext on the wire between the gateway and curl/stunnel. For an MVP where both run on the same machine, this is acceptable. Production builds use the native HTTP client with mbedTLS.

### 9.5 MVP Entry Point (main.c)

```c
#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char** argv) {
    const char* config_path = argc > 1 ? argv[1] : "fastclaw.conf";

    ex_gateway_t* gw = ex_gateway_create(config_path);
    if (!gw) {
        fprintf(stderr, "Failed to create gateway\n");
        return 1;
    }

    // Register providers (from config)
    ex_config_t* cfg = gw->config;
    const char* provider = ex_config_get(cfg, "gateway.provider", "openai");
    if (ex_gateway_register_provider(gw, provider) != EX_OK) {
        fprintf(stderr, "Failed to register provider: %s\n", provider);
        ex_gateway_destroy(gw);
        return 1;
    }

    // Register channel
    if (ex_gateway_register_channel(gw, "telegram") != EX_OK) {
        fprintf(stderr, "Failed to register telegram channel\n");
        ex_gateway_destroy(gw);
        return 1;
    }

    printf("Fastclaw v%d.%d.%d starting...\n",
           EXCALIBUR_VERSION_MAJOR,
           EXCALIBUR_VERSION_MINOR,
           EXCALIBUR_VERSION_PATCH);

    int ret = ex_gateway_run(gw);
    ex_gateway_destroy(gw);
    return ret == EX_OK ? 0 : 1;
}
```

### 9.6 Verified MVP Checklist

- [x] Config loads from `fastclaw.conf`
- [x] Provider registry works (create, register, create instances)
- [x] JSON parser handles provider API responses
- [x] Session store creates/lookups/updates conversations
- [x] Gateway lifecycle (create, run, stop, destroy)
- [ ] Telegram channel polls for messages
- [ ] Gateway routes message → session → provider → channel
- [ ] Response appears in Telegram chat

---

## 10. Roadmap

### Phase 1: MVP (Current)
- [ ] Telegram channel backend (polling)
- [ ] Gateway message routing
- [ ] CLI entry point

### Phase 2: Channels
- [ ] Discord channel (WebSocket gateway)
- [ ] WhatsApp channel (cloud API)
- [ ] Signal channel (signal-cli)
- [ ] Webhook listener for push-based platforms

### Phase 3: Production HTTP
- [ ] Native HTTP/1.1 client (synchronous)
- [ ] TLS support via mbedTLS
- [ ] Connection pooling and keep-alive
- [ ] Streaming response support (SSE parsing)

### Phase 4: Tools & Plugins
- [ ] Tool registry and invocation pipeline
- [ ] Plugin discovery (scan `plugins/` directory)
- [ ] Example plugins (weather, time, web search)
- [ ] Tool call → execute → feed back to AI

### Phase 5: Production Hardening
- [ ] Session persistence (JSON lines file)
- [ ] Context window management (token counting + eviction)
- [ ] Provider failover (primary → secondary on error)
- [ ] Rate limiting per channel/chat
- [ ] Graceful shutdown with in-flight request draining
- [ ] Configuration reload (SIGHUP)

### Phase 6: Event-Driven
- [ ] `epoll`/`kqueue`/`IOCP` event loop
- [ ] Non-blocking HTTP client
- [ ] Non-blocking channel I/O
- [ ] Remove popen curl dependency entirely

### Phase 7: Advanced Features
- [ ] Multi-modal (image inputs, audio transcription via whisper.cpp)
- [ ] Embedded WASM tool runtime (wasm3 or similar)
- [ ] Systemd integration (socket activation, notify)
- [ ] Prometheus metrics endpoint
- [ ] Health check HTTP server

---

## Appendix A: Error Code Reference

```c
typedef enum {
    EX_OK                =  0,  // Success
    EX_ERR_MEMORY        = -1,  // Allocation failure
    EX_ERR_IO            = -2,  // File/I/O error
    EX_ERR_CONFIG        = -3,  // Configuration error
    EX_ERR_PROVIDER      = -4,  // AI provider API error
    EX_ERR_CHANNEL       = -5,  // Channel backend error
    EX_ERR_SESSION       = -6,  // Session store error
    EX_ERR_TOOL          = -7,  // Tool execution error
    EX_ERR_TIMEOUT       = -8,  // Operation timed out
    EX_ERR_NOT_FOUND     = -9,  // Resource not found
    EX_ERR_INVALID       = -10, // Invalid argument
    EX_ERR_UNSUPPORTED   = -11, // Operation not supported
} ex_error_t;
```

Thread-local error strings are set via the internal `set_error()` function and retrieved via `ex_last_error()`.

## Appendix B: Memory Management Policy

- **Ownership:** The function that allocates a resource owns it unless otherwise documented.
- **Provider/Channel instances:** Created by `ex_provider_create` / `channel->create()`, destroyed by corresponding `_destroy()` function.
- **JSON values:** Caller must free with `ex_json_free()` after use.
- **Strings:** Stack-allocated `ex_string_t` must be released with `ex_string_free()` before going out of scope.
- **Config:** Read-only after load. Provider implementations must not modify the config struct.
- **Message structs:** Owned by the channel implementation. The gateway must copy any data it needs to retain.

## Appendix C: Platform Abstraction Table

| Feature | Linux | macOS | Windows |
|---------|-------|-------|---------|
| Dynamic loading | `<dlfcn.h>` | `<dlfcn.h>` | `<windows.h>` |
| Socket API | `<sys/socket.h>` | `<sys/socket.h>` | `<winsock2.h>` |
| Threads (future) | `<pthread.h>` | `<pthread.h>` | `<windows.h>` (CreateThread) |
| Filesystem | POSIX | POSIX | `<windows.h>` + `<io.h>` |
| Environment | `getenv`/`setenv` | `getenv`/`setenv` | `getenv_s`/`_putenv_s` |
| Signals | `sigaction` | `sigaction` | `SetConsoleCtrlHandler` |
| Sleep | `nanosleep` | `nanosleep` | `Sleep` (milliseconds) |
| Time | `clock_gettime` | `clock_gettime` | `QueryPerformanceCounter` |

Platform `#ifdef` guards are localized in individual source files rather than a single platform header, keeping the abstraction close to the usage site.

---

*Forged with precision. ⚔️ — Fastclaw Team*
