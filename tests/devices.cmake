# Only enable in an isolated test build with a fresh profile and no physical pads.
cmake_language(DEFER CALL target_sources utdc_boot PRIVATE tests/devices.cpp)
cmake_language(DEFER CALL target_include_directories utdc_boot PRIVATE game)
