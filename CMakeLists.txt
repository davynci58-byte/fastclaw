cmake_minimum_required(VERSION 3.16)
project(fastclaw VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Options
option(FASTCLAW_BUILD_TESTS "Build tests" ON)
option(FASTCLAW_BUILD_EXAMPLES "Build examples" ON)
option(FASTCLAW_BUILD_BOT "Build Telegram bot binary" ON)

# Find packages
find_package(PkgConfig REQUIRED)
pkg_check_modules(CURL REQUIRED libcurl)
pkg_check_modules(WEBSOCKETS REQUIRED libwebsockets)

# Sources
set(FASTCLAW_CORE_SOURCES
    src/core/string.c
    src/core/json.c
    src/core/config.c
    src/core/log.c
    src/core/gateway.c
    src/core/session.c
    src/core/plugin.c
    src/core/registry.c
    src/core/tools.c
    src/core/websocket.c
)

set(FASTCLAW_PROVIDER_SOURCES
    src/providers/openai.c
    src/providers/nvidia.c
    src/providers/anthropic.c
    src/providers/ollama.c
)

set(FASTCLAW_CHANNEL_SOURCES
    src/channels/telegram.c
)

# Library
add_library(fastclaw SHARED
    ${FASTCLAW_CORE_SOURCES}
    ${FASTCLAW_PROVIDER_SOURCES}
    ${FASTCLAW_CHANNEL_SOURCES}
)
target_include_directories(fastclaw PUBLIC include)
target_compile_definitions(fastclaw PRIVATE FASTCLAW_BUILD_DLL)

# Link curl and websockets
target_include_directories(fastclaw PUBLIC ${CURL_INCLUDE_DIRS} ${WEBSOCKETS_INCLUDE_DIRS})
target_link_libraries(fastclaw PUBLIC ${CURL_LIBRARIES} ${WEBSOCKETS_LIBRARIES})

# Platform-specific
if(WIN32)
    target_link_libraries(fastclaw PRIVATE ws2_32)
elseif(APPLE)
    target_link_libraries(fastclaw PRIVATE "-framework CoreFoundation")
else()
    target_link_libraries(fastclaw PRIVATE dl m pthread)
endif()

# Tests
if(FASTCLAW_BUILD_TESTS)
    enable_testing()
    add_executable(fastclaw_test tests/test_core.c)
    target_link_libraries(fastclaw_test fastclaw)
    add_test(NAME core_test COMMAND fastclaw_test)
endif()

# Examples
if(FASTCLAW_BUILD_EXAMPLES)
    add_executable(fastclaw_demo examples/demo.c)
    target_link_libraries(fastclaw_demo fastclaw)
endif()

# Telegram Bot
if(FASTCLAW_BUILD_BOT)
    add_executable(fastclaw-bot src/main.c)
    target_link_libraries(fastclaw-bot fastclaw)
endif()

# Install
install(TARGETS fastclaw DESTINATION lib)
install(DIRECTORY include/fastclaw DESTINATION include)
