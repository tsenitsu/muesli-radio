add_executable(
        managers-integration-tests
        app_controller_integration_tests.cpp
        audio_engine_manager_tests.cpp
        audio_recorder_manager_tests.cpp
        logger_manager_tests.cpp
)

target_custom_compiler_options(managers-integration-tests)

target_link_libraries(
        managers-integration-tests PRIVATE
        GTest::gtest_main
        temporary-directory
        managers
        audio-engine
        async-task-scheduler
        logger
        event-flags
)

# They run streams and recordings in real time, so they take seconds each: ctest -LE integration leaves them out
gtest_discover_tests(managers-integration-tests PROPERTIES LABELS integration)

# No stream and no recording: they run in no time
add_executable(
        managers-unit-tests
        app_controller_tests.cpp
)

target_custom_compiler_options(managers-unit-tests)

target_link_libraries(
        managers-unit-tests PRIVATE
        GTest::gtest_main
        managers
        audio-engine
        async-task-scheduler
        logger
        event-flags
)

gtest_discover_tests(managers-unit-tests)
