# Stand-alone project: cmake -B build-tests tests && cmake --build build-tests && ctest --test-dir build-tests
cmake_minimum_required(VERSION 3.13)
project(TsVitchTests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

add_executable(tsvitch_tests
        tests.cpp
        ${ROOT}/tsvitch/source/core/channel_cache.cpp
        ${ROOT}/tsvitch/source/core/channel_groups.cpp
        ${ROOT}/tsvitch/source/core/epg_parser.cpp
        ${ROOT}/tsvitch/source/core/playlist_parser.cpp
        ${ROOT}/tsvitch/source/utils/file_helper.cpp)
target_include_directories(tsvitch_tests PRIVATE
        ${ROOT}/tsvitch/include
        ${ROOT}/tsvitch/include/api
        ${ROOT}/library/borealis/library/include/borealis/extern)
if (NOT MSVC)
    target_compile_options(tsvitch_tests PRIVATE -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover)
    target_link_options(tsvitch_tests PRIVATE -fsanitize=address,undefined)
endif ()

enable_testing()
add_test(NAME tsvitch_tests COMMAND tsvitch_tests)

# DownloadManager needs cpr, built here on top of the curl installed in the system
find_package(CURL)
find_package(Python3 COMPONENTS Interpreter)
if (CURL_FOUND AND Python3_FOUND)
    set(CPR_USE_SYSTEM_CURL ON CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF)
    add_subdirectory(${ROOT}/library/cpr cpr EXCLUDE_FROM_ALL)
    add_executable(download_tests
            download_tests.cpp
            ${ROOT}/tsvitch/source/core/DownloadManager.cpp
            ${ROOT}/tsvitch/source/utils/file_helper.cpp)
    target_include_directories(download_tests PRIVATE
            ${ROOT}/tsvitch/include
            ${ROOT}/library/borealis/library/include/borealis/extern)
    target_link_libraries(download_tests PRIVATE cpr::cpr)
    if (NOT MSVC)
        target_compile_options(download_tests PRIVATE -Wall -Wextra -fsanitize=thread)
        target_link_options(download_tests PRIVATE -fsanitize=thread)
    endif ()
    add_test(NAME download_tests
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/download_server.py $<TARGET_FILE:download_tests>)
else ()
    message(WARNING "curl or Python not found: the download tests are skipped")
endif ()
