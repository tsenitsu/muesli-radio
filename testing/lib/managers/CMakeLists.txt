add_executable(
        managers-integration-tests
        audio_recorder_manager_tests.cpp
        logger_manager_tests.cpp
)

target_custom_compiler_options(managers-integration-tests)

target_link_libraries(
        managers-integration-tests PRIVATE
        GTest::gtest_main
        managers
        audio-engine
        async-task-scheduler
        logger
        event-flags
)

# They run streams and recordings in real time, so they take seconds each: ctest -LE integration leaves them out
gtest_discover_tests(managers-integration-tests PROPERTIES LABELS integration)
