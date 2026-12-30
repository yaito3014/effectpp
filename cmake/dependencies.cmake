include(FetchContent)

# Fetches Catch2 in a function scope so that the variables set to configure it
# do not leak into the caller of find_package.
function(yk_effectpp_fetch_catch2)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2
        GIT_TAG v3.16.1
        GIT_SHALLOW ON
    )
    FetchContent_MakeAvailable(Catch2)
endfunction()

macro(yk_effectpp_provide_dependency method package_name)
    if("${package_name}" STREQUAL "Catch2")
        yk_effectpp_fetch_catch2()
        set(Catch2_FOUND ON)
    endif()
endmacro()

cmake_language(
    SET_DEPENDENCY_PROVIDER yk_effectpp_provide_dependency
    SUPPORTED_METHODS FIND_PACKAGE
)
