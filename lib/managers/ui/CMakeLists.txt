add_library(ui-managers
        ui_manager.cpp
        mixer_section_manager.cpp
        audio_settings_manager.cpp
        recording_settings_manager.cpp
)

target_custom_compiler_options(ui-managers)

target_sources(ui-managers
        PUBLIC
        FILE_SET cxx_modules
        TYPE CXX_MODULES
        FILES ui_manager_module.cpp
        mixer_section_manager_module.cpp
        audio_settings_manager_module.cpp
        recording_settings_manager_module.cpp
)

target_link_libraries(ui-managers PRIVATE managers components audio-engine utils)
