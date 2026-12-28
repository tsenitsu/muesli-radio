add_library(temporary-directory)

target_custom_compiler_options(temporary-directory)

target_sources(
        temporary-directory
        PUBLIC
        FILE_SET cxx_modules
        TYPE CXX_MODULES
        FILES temporary_directory_module.cpp
)

target_link_libraries(temporary-directory PRIVATE GTest::gtest)
