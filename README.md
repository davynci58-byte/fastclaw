# ⚔️ Fastclaw — AI Agent Gateway in C

> *"The sword of AI infrastructure, forged in C."*

**Fastclaw** is a lightweight, cross-platform AI agent gateway written entirely in C. It provides a modular framework for connecting AI language models (LLMs) to multiple messaging platforms — inspired by OpenClaw, but built for embedded systems, edge devices, and performance-critical environments.

## Features

- **Provider Abstraction** — Plugin-style AI backends (OpenAI, NVIDIA NIM, Anthropic, Ollama)
- **Channel System** — Extensible messaging channel backends (platform support coming)
- **Session Manager** — Per-user conversation state with hash-table store
- **Tool System** — Shared-library plugin loading via `dlopen`/`LoadLibrary`
- **JSON Engine** — Built-in recursive descent JSON parser (no external deps)
- **Configuration** — Simple INI-style config files with section support
- **Cross-Platform** — Linux, macOS, Windows (C11, CMake build)
- **Minimal Dependencies** — Pure C, libc only + curl for HTTP

## Quick Start

```bash
git clone https://github.com/davynci58-byte/fastclaw.git
cd fastclaw
mkdir build && cd build
cmake ..
make
```

### Run the demo

```bash
LD_LIBRARY_PATH=. ./fastclaw_demo
```

### Run tests

```bash
LD_LIBRARY_PATH=. ./fastclaw_test
```

## Configuration

Create `fastclaw.conf`:

```ini
; Provider settings
[openai]
api_key = sk-your-key-here
model = gpt-4o

[nvidia]
api_key = nvapi-your-key-here
model = meta/llama-3.1-8b-instruct

[anthropic]
api_key = sk-ant-your-key-here
model = claude-3-5-sonnet-20241022

[ollama]
base_url = http://localhost:11434
model = llama3.2
```

Providers also read from environment variables:
- `NVIDIA_API_KEY` for NVIDIA NIM

## Architecture

```
fastclaw/
├── include/fastclaw/    # Public API headers
├── src/
│   ├── core/             # Core gateway engine
│   │   ├── gateway.c     # Main event loop
│   │   ├── config.c      # Config parser
│   │   ├── json.c        # JSON parser
│   │   ├── session.c     # Session store
│   │   ├── plugin.c      # Dynamic loader
│   │   ├── registry.c    # Provider/channel registry
│   │   ├── string.c      # String/buffer utilities
│   │   └── log.c         # Logging system
│   └── providers/        # AI provider implementations
│       ├── openai.c      # OpenAI-compatible API
│       ├── nvidia.c      # NVIDIA NIM API
│       ├── anthropic.c   # Anthropic Claude API
│       └── ollama.c      # Ollama local API
├── tests/                # Unit tests
├── examples/             # Usage demos
└── CMakeLists.txt        # Cross-platform build
```

## Supported Providers

| Provider   | Status | Auth              |
|------------|--------|-------------------|
| OpenAI     | ✅     | API key           |
| NVIDIA NIM | ✅     | API key / `NVIDIA_API_KEY` |
| Anthropic  | ✅     | API key           |
| Ollama     | ✅     | None (local)      |

## Building for All Platforms

```bash
# Linux
cmake -B build && cmake --build build

# macOS
cmake -B build -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" && cmake --build build

# Windows (MinGW or MSVC)
cmake -B build -G "MinGW Makefiles" && cmake --build build
```

## Why C?

- **Embedded-friendly:** Runs on routers, IoT, and edge devices
- **Zero runtime:** No Python, Node.js, or JVM required
- **Performance:** Direct memory control, no GC pauses
- **Portable:** Any system with a C11 compiler
- **Tiny footprint:** ~100KB binary, minimal memory

## Why Not Assembly?

C gives us portability across 20+ architectures. Assembly is reserved for hot paths where it genuinely matters — we'll add SSE/AVX-optimized tensor operations when needed.

## License

MIT — Free for any use. See [LICENSE](LICENSE).

## Related

- [OpenClaw](https://github.com/openclaw/openclaw) — The Node.js inspiration
- [NVIDIA NIM](https://build.nvidia.com) — Free AI API tier

---

*Forged with honor.* ⚔️
