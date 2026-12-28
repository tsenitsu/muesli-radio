add_executable(
        logger-unit-tests
        logger_tests.cpp
)

target_custom_compiler_options(logger-unit-tests)

target_link_libraries(
        logger-unit-tests PRIVATE
        GTest::gtest_main
        temporary-directory
        logger
        utils
)

gtest_discover_tests(logger-unit-tests)
