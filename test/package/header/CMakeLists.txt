cmake_minimum_required(VERSION 3.24)

project(yk_effectpp_package_header_test LANGUAGES CXX)

# 0.1 rather than the exact version, so that the CPS package must declare
# its compatible versions.
find_package(yk_effectpp 0.1 REQUIRED)

include(${CMAKE_CURRENT_LIST_DIR}/../check_config.cmake)

add_executable(yk_effectpp_package_header_test main.cpp)
target_link_libraries(yk_effectpp_package_header_test PRIVATE yk_effectpp::yk_effectpp)

enable_testing()
add_test(NAME yk_effectpp_package_header_test COMMAND yk_effectpp_package_header_test)
