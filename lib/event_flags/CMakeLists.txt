# A library of its own: the audio engine and the logger both raise events, and the audio engine depends on the logger
add_library(event-flags)

target_custom_compiler_options(event-flags)

target_sources(event-flags
        PUBLIC
        FILE_SET cxx_modules
        TYPE CXX_MODULES
        FILES event_flags_module.cpp)
