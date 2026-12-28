add_executable(
        utils-unit-tests
        utils_tests.cpp
)

target_custom_compiler_options(utils-unit-tests)

target_link_libraries(
        utils-unit-tests PRIVATE
        GTest::gtest_main
        utils
)

gtest_discover_tests(utils-unit-tests)
