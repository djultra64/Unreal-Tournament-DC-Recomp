# Explicitly opt into the SDL two-player test driver on a development build.
# Production builds must never attach a controller on the player's behalf.
cmake_language(DEFER CALL target_sources utdc_boot PRIVATE tests/two_players.cpp)
