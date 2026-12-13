cmake_minimum_required(VERSION 3.16)
project(livingdeck CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(LIVINGDECK_STATIC_STDLIB "Link libstdc++ and libgcc statically (used for AppImage builds)" OFF)

find_package(SDL2 REQUIRED)
if(NOT TARGET SDL2::SDL2)  # older SDL2 packages only set variables
  add_library(SDL2::SDL2 INTERFACE IMPORTED)
  target_include_directories(SDL2::SDL2 INTERFACE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(SDL2::SDL2 INTERFACE ${SDL2_LIBRARIES})
endif()

find_package(SDL2_ttf QUIET)
if(NOT TARGET SDL2_ttf::SDL2_ttf)  # some distros ship SDL2_ttf without CMake files
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
  add_library(SDL2_ttf::SDL2_ttf INTERFACE IMPORTED)
  target_link_libraries(SDL2_ttf::SDL2_ttf INTERFACE PkgConfig::SDL2_TTF)
endif()

find_package(SDL2_image QUIET)
if(NOT TARGET SDL2_image::SDL2_image)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)
  add_library(SDL2_image::SDL2_image INTERFACE IMPORTED)
  target_link_libraries(SDL2_image::SDL2_image INTERFACE PkgConfig::SDL2_IMAGE)
endif()

find_package(nlohmann_json REQUIRED)

add_executable(livingdeck src/main.cpp src/launch.cpp src/config.cpp src/ui.cpp src/filebrowser.cpp src/screens.cpp src/settings.cpp src/installed.cpp src/icons.cpp src/textfit.cpp src/i18n.cpp src/theme_loader.cpp)
target_link_libraries(livingdeck PRIVATE SDL2::SDL2 SDL2_ttf::SDL2_ttf SDL2_image::SDL2_image nlohmann_json::nlohmann_json)
if(LIVINGDECK_STATIC_STDLIB)
  target_link_options(livingdeck PRIVATE -static-libstdc++ -static-libgcc)
endif()

install(TARGETS livingdeck RUNTIME DESTINATION bin)
install(FILES packaging/livingdeck.desktop
        DESTINATION share/applications)
install(FILES packaging/livingdeck.png
        DESTINATION share/icons/hicolor/256x256/apps)
install(FILES packaging/io.github.KarlikKad.LivingDeck.metainfo.xml
        DESTINATION share/metainfo)

include(CTest)
if(BUILD_TESTING)
  add_executable(config_tests tests/config_tests.cpp src/config.cpp)
  target_include_directories(config_tests PRIVATE src)
  add_test(NAME config_tests COMMAND config_tests)
  add_executable(settings_tests tests/settings_tests.cpp src/settings.cpp)
  target_include_directories(settings_tests PRIVATE src)
  add_test(NAME settings_tests COMMAND settings_tests)
  add_executable(i18n_tests tests/i18n_tests.cpp src/i18n.cpp)
  target_include_directories(i18n_tests PRIVATE src)
  add_test(NAME i18n_tests COMMAND i18n_tests)
  add_executable(theme_loader_tests tests/theme_loader_tests.cpp src/theme_loader.cpp)
  target_include_directories(theme_loader_tests PRIVATE src)
  target_link_libraries(theme_loader_tests PRIVATE SDL2::SDL2 nlohmann_json::nlohmann_json)
  add_test(NAME theme_loader_tests COMMAND theme_loader_tests)
endif()
