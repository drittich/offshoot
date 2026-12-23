add_library(testharness STATIC
    harness/appdriver.cpp
    harness/appdriver.h
    harness/environment.cpp
    harness/environment.h
    harness/fixtures.cpp
    harness/fixtures.h
    harness/testrepository.cpp
    harness/testrepository.h
)
target_include_directories(testharness PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(testharness PUBLIC applib Qt6::Test)

# Packages are built with link-time optimisation, which would optimise the whole application again for each test program.
# The tests use its ordinary code instead; only the application itself is optimised that way.
target_compile_options(testharness PRIVATE -fno-lto)

# How many parts to run a slow test in at once. Its data functions divide their rows with isInThisPart().
set(test_lineselections_PARTS 6)

# Each test_<feature>.cpp here becomes a program and a CTest test of the same name, or one for each part.
file(GLOB test_sources CONFIGURE_DEPENDS test_*.cpp)
foreach(test_source IN LISTS test_sources)
    cmake_path(GET test_source STEM test_name)
    add_executable(${test_name} ${test_source})
    target_link_libraries(${test_name} PRIVATE testharness)
    target_compile_options(${test_name} PRIVATE -fno-lto)
    target_link_options(${test_name} PRIVATE -fno-lto)
    if(${test_name}_PARTS)
        foreach(part RANGE 1 ${${test_name}_PARTS})
            add_test(NAME ${test_name}_${part} COMMAND ${test_name})
            set_tests_properties(${test_name}_${part} PROPERTIES TIMEOUT 300 ENVIRONMENT "TEST_PART=${part}/${${test_name}_PARTS}")
        endforeach()
    else()
        add_test(NAME ${test_name} COMMAND ${test_name})
        set_tests_properties(${test_name} PROPERTIES TIMEOUT 300)
    endif()
endforeach()

# Opt-in performance check: build and run it with "cmake --build build --target benchmark".
add_executable(benchmark_history EXCLUDE_FROM_ALL benchmark_history.cpp)
target_link_libraries(benchmark_history PRIVATE testharness)
add_custom_target(benchmark COMMAND benchmark_history USES_TERMINAL)
