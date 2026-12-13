add_executable(
        event-flags-unit-tests
        event_flags_tests.cpp
)

target_custom_compiler_options(event-flags-unit-tests)

target_link_libraries(
        event-flags-unit-tests PRIVATE
        GTest::gtest_main
        event-flags
)

gtest_discover_tests(event-flags-unit-tests)
