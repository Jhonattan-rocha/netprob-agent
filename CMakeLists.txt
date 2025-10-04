cmake_minimum_required(VERSION 3.20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# cxxopts (CLI)
FetchContent_Declare(
    cxxopts
    GIT_REPOSITORY https://github.com/jarro2783/cxxopts.git
    GIT_TAG v3.2.0
)
FetchContent_MakeAvailable(cxxopts)


# nlohmann_json (config/resultados)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)


# ASIO (rede, standalone)
FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG asio-1-30-2
)
FetchContent_MakeAvailable(asio)


# spdlog (logging)
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.13.0
)
FetchContent_MakeAvailable(spdlog)


add_executable(netprobe
    src/main.cpp
    src/Probes.hpp
    src/TcpProbe.hpp
    src/TcpProbe.cpp
)


target_compile_definitions(netprobe PRIVATE ASIO_STANDALONE)


target_include_directories(netprobe PRIVATE
    ${asio_SOURCE_DIR}/asio/include
)


target_link_libraries(netprobe PRIVATE
    cxxopts::cxxopts
    nlohmann_json::nlohmann_json
    spdlog::spdlog_header_only
)


if (MSVC)
    target_compile_options(netprobe PRIVATE /W4)
else()
    target_compile_options(netprobe PRIVATE -Wall -Wextra -Wpedantic)
endif()