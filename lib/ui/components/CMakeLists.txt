find_package(nfd CONFIG REQUIRED)

add_library(components
        title_bar.cpp
        main_window.cpp
        label.cpp
        dropdown.cpp
        toggle_button.cpp
        toast_popup.cpp
        level_meter.cpp
        channel_strip.cpp
        mixer.cpp
        button.cpp
        folder_picker.cpp
        list_box.cpp
        settings_dialog.cpp
        toast_stack.cpp
        native_window.cpp
        centered_text.cpp
)

target_custom_compiler_options(components)

target_sources(components
        PUBLIC
        FILE_SET cxx_modules
        TYPE CXX_MODULES
        FILES title_bar_module.cpp
        main_window_module.cpp
        label_module.cpp
        dropdown_module.cpp
        toggle_button_module.cpp
        toast_popup_module.cpp
        level_meter_module.cpp
        channel_strip_module.cpp
        mixer_module.cpp
        button_module.cpp
        folder_picker_module.cpp
        list_box_module.cpp
        settings_dialog_module.cpp
        toast_stack_module.cpp
        native_window_module.cpp
        centered_text_module.cpp
)

target_link_libraries(components PRIVATE visage colors fonts nfd::nfd utils)

# native_window's own calls under X11
if (UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_link_libraries(components PRIVATE X11::X11)
endif()

