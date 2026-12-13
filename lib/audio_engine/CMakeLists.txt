set(MINIAUDIO_BUILD_EXAMPLES OFF)
set(MINIAUDIO_BUILD_TESTS OFF)
set(MINIAUDIO_NO_EXTRA_NODES ON)
set(MINIAUDIO_NO_LIBVORBIS ON)
set(MINIAUDIO_NO_LIBOPUS ON)
set(MINIAUDIO_NO_SNDIO ON)
set(MINIAUDIO_NO_PIPEWIRE ON)
set(MINIAUDIO_NO_AUDIO4 ON)
set(MINIAUDIO_NO_OSS ON)
set(MINIAUDIO_NO_AAUDIO ON)
set(MINIAUDIO_NO_OPENSL ON)
set(MINIAUDIO_NO_WEBAUDIO ON)
set(MINIAUDIO_NO_DREAMCAST ON)
set(MINIAUDIO_NO_XAUDIO ON)
set(MINIAUDIO_NO_VITA ON)
set(MINIAUDIO_NO_SDL2 ON)
set(MINIAUDIO_NO_CUSTOM ON)
set(MINIAUDIO_NO_FLAC ON)
set(MINIAUDIO_NO_MP3 ON)
set(MINIAUDIO_NO_RESOURCE_MANAGER ON)
set(MINIAUDIO_NO_NODE_GRAPH ON)
set(MINIAUDIO_NO_ENGINE ON)
set(MINIAUDIO_NO_GENERATION ON)

if (MSVC)
    set(MINIAUDIO_NO_PULSEAUDIO ON)
endif()

FetchContent_Declare(
        miniaudio
        GIT_REPOSITORY https://github.com/mackron/miniaudio
        GIT_TAG        dev-0.12
        SYSTEM
)

FetchContent_MakeAvailable(miniaudio)

if (WIN32)
    # ASIO drivers are hosted directly through the ASIO SDK (Steinberg's, licensed under GPLv3 or its proprietary license):
    # every other Windows driver comes from miniaudio. Only the SDK's interface headers in common/ are used, so none of its
    # sources is built: asio_library_wrapper.cpp finds and loads the drivers itself.
    # The repository has no CMakeLists.txt: FetchContent_MakeAvailable() only downloads it.
    FetchContent_Declare(
            asiosdk
            GIT_REPOSITORY https://github.com/audiosdk/asio
            GIT_TAG        496a0765b8bb9c26f764f22f9a9712a937177db2 # ASIO SDK 2.3.4
    )

    FetchContent_MakeAvailable(asiosdk)
endif()

add_library(audio-engine
        audio_engine.cpp
        audio_driver.cpp
        audio_device.cpp
        audio_stream_params.cpp
        audio_library_wrapper.cpp
        miniaudio_library_wrapper.cpp
        channel_routing.cpp
        audio_recorder.cpp
        audio_connections.cpp
)

target_custom_compiler_options(audio-engine)

target_sources(audio-engine
        PUBLIC
        FILE_SET cxx_modules
        TYPE CXX_MODULES
        FILES audio_engine_module.cpp
        audio_device_module.cpp
        audio_driver_module.cpp
        audio_format_module.cpp
        audio_stream_params_module.cpp
        audio_buffer_module.cpp
        event_flags_module.cpp
        audio_library_wrapper_module.cpp
        miniaudio_library_wrapper_module.cpp
        mixer_channel_module.cpp
        channel_routing_module.cpp
        audio_mixer_module.cpp
        ring_audio_buffer_module.cpp
        audio_writer_module.cpp
        audio_recorder_module.cpp
        audio_connections_module.cpp
)

target_link_libraries(audio-engine PRIVATE miniaudio logger utils)

if (WIN32)
    target_sources(audio-engine PRIVATE asio_library_wrapper.cpp)

    target_sources(audio-engine
            PUBLIC
            FILE_SET cxx_modules
            TYPE CXX_MODULES
            FILES asio_library_wrapper_module.cpp
    )

    # SYSTEM: the SDK's headers are not held to the project's warnings
    target_include_directories(audio-engine SYSTEM PRIVATE "${asiosdk_SOURCE_DIR}/common")

    # COM (ole32), the registry (advapi32) and GetDesktopWindow() (user32)
    target_link_libraries(audio-engine PRIVATE ole32 advapi32 user32)
endif()