# Installs yk_effectpp to a temporary prefix, then builds and runs the consumer
# project next to this script against it with the CMake running the script:
#
#   cmake -D CPP_CI_PACKAGE_TEST_DIR=<dir>
#         [-D "CPP_CI_PACKAGE_TEST_CMAKE_ARGS=-G;Ninja;-DCMAKE_CXX_COMPILER=g++-16"]
#         -P test/package/run.cmake
#
# CPP_CI_PACKAGE_TEST_CMAKE_ARGS is passed to every configure step. The CPP_CI_
# names are those yaito3014/cpp-ci's package-test job passes.

cmake_minimum_required(VERSION 3.24)

if(NOT CPP_CI_PACKAGE_TEST_DIR)
    message(FATAL_ERROR "set CPP_CI_PACKAGE_TEST_DIR to a scratch directory")
endif()

get_filename_component(yk_effectpp_source_dir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
get_filename_component(yk_effectpp_test_dir "${CPP_CI_PACKAGE_TEST_DIR}" ABSOLUTE)
set(yk_effectpp_prefix "${yk_effectpp_test_dir}/prefix")

# The directory is emptied first, so it must be empty or left by an earlier run.
set(yk_effectpp_test_dir_marker "${yk_effectpp_test_dir}/.yk_effectpp_package_test")
file(
    GLOB yk_effectpp_test_dir_entries
    LIST_DIRECTORIES true
    "${yk_effectpp_test_dir}/*"
    "${yk_effectpp_test_dir}/.*"
)
if(yk_effectpp_test_dir_entries AND NOT EXISTS "${yk_effectpp_test_dir_marker}")
    message(
        FATAL_ERROR
        "CPP_CI_PACKAGE_TEST_DIR is not empty and was not made by this script: ${yk_effectpp_test_dir}"
    )
endif()
file(REMOVE_RECURSE "${yk_effectpp_test_dir}")
file(WRITE "${yk_effectpp_test_dir_marker}" "")

function(yk_effectpp_package_test_run)
    execute_process(COMMAND ${ARGN} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

yk_effectpp_package_test_run(
    "${CMAKE_COMMAND}" -S "${yk_effectpp_source_dir}" -B "${yk_effectpp_test_dir}/yk_effectpp"
    ${CPP_CI_PACKAGE_TEST_CMAKE_ARGS}
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_INSTALL_PREFIX=${yk_effectpp_prefix}"
    -DYK_EFFECTPP_BUILD_TESTING=OFF
    -DYK_EFFECTPP_INSTALL=ON
)
yk_effectpp_package_test_run("${CMAKE_COMMAND}" --build "${yk_effectpp_test_dir}/yk_effectpp" --config Release)
yk_effectpp_package_test_run("${CMAKE_COMMAND}" --install "${yk_effectpp_test_dir}/yk_effectpp" --config Release)

set(consumer_binary_dir "${yk_effectpp_test_dir}/header")
yk_effectpp_package_test_run(
    "${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_LIST_DIR}/header" -B "${consumer_binary_dir}"
    ${CPP_CI_PACKAGE_TEST_CMAKE_ARGS}
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_PREFIX_PATH=${yk_effectpp_prefix}"
)
yk_effectpp_package_test_run("${CMAKE_COMMAND}" --build "${consumer_binary_dir}" --config Release)
get_filename_component(cmake_bin_dir "${CMAKE_COMMAND}" DIRECTORY)
yk_effectpp_package_test_run(
    "${cmake_bin_dir}/ctest" --test-dir "${consumer_binary_dir}" -C Release --output-on-failure --no-tests=error
)

message(STATUS "yk_effectpp package test passed")
