include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0 # Use a specific release tag or commit hash
)

FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(
    CortadoTests
    ${CMAKE_CURRENT_LIST_DIR}/CoroutineAllocatorTests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/DefaultTaskTests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/DefaultTaskWithAdditionalStorageTests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/AsyncEventTests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/AsyncMutexTests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/DefaultEventTests.cpp
    ${CMAKE_CURRENT_LIST_DIR}/AsyncStackTraceTests.cpp)

# Allocator tests built with unsized promise `operator delete`, which is
# otherwise selected only when `__cpp_sized_deallocation` is unavailable.
add_executable(
    CortadoUnsizedDeallocationTests
    ${CMAKE_CURRENT_LIST_DIR}/CoroutineAllocatorTests.cpp)

target_compile_definitions(CortadoUnsizedDeallocationTests
    PRIVATE CORTADO_SIZED_FRAME_DEALLOCATION=0)

function(cortado_configure_test_target target)
    if (WIN32)
        target_link_libraries(${target} PRIVATE Synchronization.lib)
    endif()

    target_link_libraries(${target} PRIVATE GTest::gtest_main GTest::gtest)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

    if (MSVC)
        if (CMAKE_SIZEOF_VOID_P EQUAL 8)
            if (CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|x86_64)$")
                target_compile_definitions(${target} PRIVATE _AMD64_)
            elseif (CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|aarch64)$")
                target_compile_definitions(${target} PRIVATE _ARM64_)
            endif()
        elseif (CMAKE_SIZEOF_VOID_P EQUAL 4)
            if (CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86|i[3-6]86)$")
                target_compile_definitions(${target} PRIVATE _X86_)
            elseif (CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM|armv7)$")
                target_compile_definitions(${target} PRIVATE _ARM_)
            endif()
        endif()
    endif()
endfunction()

cortado_configure_test_target(CortadoTests)
cortado_configure_test_target(CortadoUnsizedDeallocationTests)

if (MSVC)
    foreach(flag_var
        CMAKE_C_FLAGS
        CMAKE_C_FLAGS_DEBUG
        CMAKE_C_FLAGS_RELEASE
        CMAKE_C_FLAGS_RELWITHDEBINFO
        CMAKE_C_FLAGS_MINSIZEREL
        CMAKE_CXX_FLAGS
        CMAKE_CXX_FLAGS_DEBUG
        CMAKE_CXX_FLAGS_RELEASE
        CMAKE_CXX_FLAGS_RELWITHDEBINFO
        CMAKE_CXX_FLAGS_MINSIZEREL)
        if(${flag_var} MATCHES "/MDd")
            string(REGEX REPLACE "/MDd" "/MTd" ${flag_var} "${${flag_var}}")
        endif()
        if(${flag_var} MATCHES "/MD")
            string(REGEX REPLACE "/MD" "/MT" ${flag_var} "${${flag_var}}")
        endif()
    endforeach()
endif()

add_test(NAME CortadoTests COMMAND CortadoTests)

include(GoogleTest)
gtest_discover_tests(CortadoTests)
gtest_discover_tests(CortadoUnsizedDeallocationTests TEST_PREFIX "UnsizedDeallocation.")
