add_executable(
  audio-engine-unit-tests
  audio_driver_tests.cpp
  audio_format_tests.cpp
  audio_device_tests.cpp
  audio_stream_params_tests.cpp
  event_flags_tests.cpp
  miniaudio_library_wrapper_tests.cpp
  audio_buffer_tests.cpp
  audio_engine_tests.cpp
  channel_routing_tests.cpp
  audio_mixer_tests.cpp
  ring_audio_buffer_tests.cpp
  audio_writer_tests.cpp
  audio_recorder_tests.cpp
  audio_connections_tests.cpp
)

target_sources(
  audio-engine-unit-tests
  PRIVATE
  FILE_SET cxx_modules
  TYPE CXX_MODULES
  FILES test_helpers_module.cpp
)

target_custom_compiler_options(audio-engine-unit-tests)

target_link_libraries(
  audio-engine-unit-tests PRIVATE
  GTest::gtest_main
  GTest::gmock_main
  audio-engine
  miniaudio
)

gtest_discover_tests(audio-engine-unit-tests)