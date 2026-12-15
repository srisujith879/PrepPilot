cmake_minimum_required(VERSION 3.24)
project(preppilot VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(PREPPILOT_TESTS "Build unit tests" ON)

# System libraries: SQLite (data), OpenSSL (JWT signing, random bytes), libcurl (AI calls).
find_package(SQLite3 REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

# Everything else is downloaded at a pinned tag, so every machine builds the same code.
include(FetchContent)
# SOURCE_SUBDIR points at a folder that does not exist, so CMake only downloads
# these projects and we describe how to use them ourselves.
macro(fetch_sources name repo tag)
  FetchContent_Declare(${name} GIT_REPOSITORY ${repo} GIT_TAG ${tag}
    GIT_SHALLOW TRUE SOURCE_SUBDIR _download_only)
  FetchContent_MakeAvailable(${name})
endmacro()

fetch_sources(crow   https://github.com/CrowCpp/Crow.git              v1.3.5)
fetch_sources(asio   https://github.com/chriskohlhoff/asio.git        asio-1-36-0)
fetch_sources(jwtcpp https://github.com/Thalhammer/jwt-cpp.git        v0.7.2)
fetch_sources(json   https://github.com/nlohmann/json.git             v3.12.0)
fetch_sources(argon2 https://github.com/P-H-C/phc-winner-argon2.git   20190702)

add_library(argon2_vendor STATIC
  ${argon2_SOURCE_DIR}/src/argon2.c ${argon2_SOURCE_DIR}/src/core.c
  ${argon2_SOURCE_DIR}/src/blake2/blake2b.c ${argon2_SOURCE_DIR}/src/thread.c
  ${argon2_SOURCE_DIR}/src/encoding.c ${argon2_SOURCE_DIR}/src/ref.c)
target_include_directories(argon2_vendor SYSTEM PUBLIC ${argon2_SOURCE_DIR}/include)
target_link_libraries(argon2_vendor PUBLIC Threads::Threads)

# Business logic. It does not depend on Crow, so it can be unit tested directly.
add_library(preppilot_core STATIC
  src/db/database.cpp src/db/repositories.cpp src/db/seed.cpp
  src/auth/password.cpp src/auth/token.cpp src/auth/password_reset.cpp src/notify/email_sender.cpp
  src/ai/offline_provider.cpp src/ai/openai_provider.cpp src/ai/feedback_service.cpp
  src/rooms/hub.cpp
  src/core/analytics.cpp src/core/validation.cpp src/core/rate_limiter.cpp)
target_include_directories(preppilot_core PUBLIC src)
target_include_directories(preppilot_core SYSTEM PUBLIC
  ${json_SOURCE_DIR}/single_include ${jwtcpp_SOURCE_DIR}/include)
target_compile_definitions(preppilot_core PUBLIC JWT_DISABLE_PICOJSON)
target_link_libraries(preppilot_core PUBLIC
  SQLite::SQLite3 OpenSSL::Crypto CURL::libcurl Threads::Threads argon2_vendor)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(preppilot_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(preppilot src/main.cpp src/http/routes.cpp src/http/static_files.cpp)
target_include_directories(preppilot SYSTEM PRIVATE ${crow_SOURCE_DIR}/include ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(preppilot PRIVATE ASIO_STANDALONE CROW_DISABLE_STATIC_DIR)
target_link_libraries(preppilot PRIVATE preppilot_core)

if(PREPPILOT_TESTS)
  FetchContent_Declare(Catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(Catch2)
  enable_testing()
  add_executable(preppilot_tests tests/test_main.cpp)
  target_link_libraries(preppilot_tests PRIVATE preppilot_core Catch2::Catch2WithMain)
  target_compile_definitions(preppilot_tests PRIVATE
    TEST_MIGRATIONS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/migrations"
    TEST_SEED_FILE="${CMAKE_CURRENT_SOURCE_DIR}/seed/questions.json")
  add_test(NAME unit COMMAND preppilot_tests)
endif()
