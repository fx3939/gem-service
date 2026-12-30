cmake_minimum_required(VERSION 3.25)
project(gem_service LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
endif()

# ---------------------------------------------------------------- core library
add_library(secs STATIC
    src/codec/item.cpp
    src/codec/encoder.cpp
    src/codec/decoder.cpp
    src/core/timer.cpp
    src/core/dispatcher.cpp
    src/core/transaction.cpp
    src/gem/variable.cpp
    src/gem/report.cpp
    src/gem/alarm.cpp
    src/gem/equipment.cpp
    src/transport/frame.cpp
    src/transport/server.cpp
)
target_include_directories(secs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(WIN32)
    target_link_libraries(secs PUBLIC ws2_32)
endif()

# ---------------------------------------------------------------- executables
add_executable(gem-service src/main.cpp)
target_link_libraries(gem-service PRIVATE secs)

add_executable(host_sim tools/host_sim.cpp)
target_link_libraries(host_sim PRIVATE secs)

enable_testing()
add_executable(secs-tests
    tests/test_main.cpp
    tests/test_frame.cpp
    tests/test_codec.cpp
    tests/test_parse.cpp
    tests/test_timer.cpp
    tests/test_dispatcher.cpp
    tests/test_transaction.cpp
    tests/test_variable.cpp
    tests/test_gem_state.cpp
    tests/test_gem_handlers.cpp
    tests/test_gem_event.cpp
    tests/test_gem_command.cpp
    tests/test_gem_alarm.cpp
    tests/test_gem_ec.cpp
)
target_link_libraries(secs-tests PRIVATE secs)
add_test(NAME secs-tests COMMAND secs-tests)
