cmake_minimum_required(VERSION 3.20)

set (CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

project(tp++
    VERSION 1.0
    LANGUAGES CXX
)

add_library(tp++ INTERFACE)
target_include_directories(tp++ INTERFACE include)

add_executable(tests
	test/thread_pool_test.cpp
	test/thread_safe_queue_test.cpp
)

find_package(GTest CONFIG REQUIRED)
target_link_libraries(tests PRIVATE GTest::gtest GTest::gtest_main GTest::gmock GTest::gmock_main tp++)
