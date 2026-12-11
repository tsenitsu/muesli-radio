add_library(utils)

target_custom_compiler_options(utils)

target_sources(utils
        PUBLIC
        FILE_SET cxx_modules
        TYPE CXX_MODULES
        FILES utils_module.cpp
        time_utils_module.cpp
        file_utils_module.cpp
        directories_module.cpp)

# The user's folders come from the shell
if (WIN32)
    target_link_libraries(utils PRIVATE shell32 ole32 uuid)
endif()