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

option(
    YK_EFFECTPP_INSTALL
    "generate install rules for yk_effectpp"
    ${PROJECT_IS_TOP_LEVEL}
)

if(YK_EFFECTPP_INSTALL)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)

    set(YK_EFFECTPP_INSTALL_CMAKEDIR ${CMAKE_INSTALL_LIBDIR}/cmake/yk_effectpp)

    install(
        TARGETS yk_effectpp
        EXPORT yk_effectpp-targets
        FILE_SET yk_effectpp_headers DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    install(
        EXPORT yk_effectpp-targets
        FILE yk_effectpp-targets.cmake
        NAMESPACE yk_effectpp::
        DESTINATION ${YK_EFFECTPP_INSTALL_CMAKEDIR}
    )

    configure_package_config_file(
        cmake/yk_effectpp-config.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/yk_effectpp-config.cmake
        INSTALL_DESTINATION ${YK_EFFECTPP_INSTALL_CMAKEDIR}
    )

    # Before 1.0, a minor release may break compatibility.
    if(PROJECT_VERSION_MAJOR EQUAL 0)
        set(YK_EFFECTPP_COMPATIBILITY SameMinorVersion)
        set(YK_EFFECTPP_COMPAT_VERSION
            ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
        )
    else()
        set(YK_EFFECTPP_COMPATIBILITY SameMajorVersion)
        set(YK_EFFECTPP_COMPAT_VERSION ${PROJECT_VERSION_MAJOR}.0)
    endif()

    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/yk_effectpp-config-version.cmake
        COMPATIBILITY ${YK_EFFECTPP_COMPATIBILITY}
        ARCH_INDEPENDENT
    )

    install(
        FILES
            ${CMAKE_CURRENT_BINARY_DIR}/yk_effectpp-config.cmake
            ${CMAKE_CURRENT_BINARY_DIR}/yk_effectpp-config-version.cmake
        DESTINATION ${YK_EFFECTPP_INSTALL_CMAKEDIR}
    )

    if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.3)
        install(
            PACKAGE_INFO yk_effectpp
            EXPORT yk_effectpp-targets
            VERSION ${PROJECT_VERSION}
            COMPAT_VERSION ${YK_EFFECTPP_COMPAT_VERSION}
        )
    endif()
endif()
