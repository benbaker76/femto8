cmake_minimum_required(VERSION 3.10)
project(femto8_unittests C)

# Find CMocka
find_package(cmocka REQUIRED)

# Find SDL2
find_package(SDL2 REQUIRED)

add_subdirectory(emu)
add_subdirectory(dialog)

# Run tests
enable_testing()
add_test(NAME p8_emu_tests COMMAND p8_emu_tests)
add_test(NAME p8_dialog_tests COMMAND p8_dialog_tests)
