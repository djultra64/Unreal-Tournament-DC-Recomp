# Only for an isolated build with no physical controllers.
cmake_language(DEFER CALL target_sources utdc_boot PRIVATE tests/rumble_game.cpp)
set_source_files_properties(tests/rumble_game.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/game")
