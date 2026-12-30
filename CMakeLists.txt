cmake_minimum_required(VERSION 3.24)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(NOT DEFINED CMAKE_PROJECT_TOP_LEVEL_INCLUDES)
        set(CMAKE_PROJECT_TOP_LEVEL_INCLUDES
            "${CMAKE_CURRENT_LIST_DIR}/cmake/dependencies.cmake"
        )
    endif()
endif()

project(yk_effectpp VERSION 0.1.0 LANGUAGES CXX)

add_library(yk_effectpp INTERFACE)
add_library(yk_effectpp::yk_effectpp ALIAS yk_effectpp)

target_compile_features(yk_effectpp INTERFACE cxx_std_26)

file(
    GLOB_RECURSE YK_EFFECTPP_HEADERS
    CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp
)

target_sources(
    yk_effectpp
    INTERFACE
        FILE_SET yk_effectpp_headers
            TYPE HEADERS
            BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/include
            FILES ${YK_EFFECTPP_HEADERS}
)

option(YK_EFFECTPP_BUILD_TESTING "build tests" ${PROJECT_IS_TOP_LEVEL})
if(YK_EFFECTPP_BUILD_TESTING)
    include(CTest)
    add_subdirectory(test)
endif()
