cmake_minimum_required (VERSION 3.1)

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

include (GoogleTest)

enable_testing ()

add_executable (Engine_Containers_HashMap_Test "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Containers/HashMap_Test.cpp")
target_link_libraries (Engine_Containers_HashMap_Test PRIVATE Engine gtest gtest_main)

gtest_discover_tests (Engine_Containers_HashMap_Test)