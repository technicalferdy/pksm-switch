cmake_minimum_required(VERSION 3.20)
project(pksm_nx C CXX)
set(CMAKE_CXX_STANDARD 23)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
file(GLOB_RECURSE CORE_SRC core/source/*.cpp core/source/*.c core/memecrypto/*.c core/memecrypto/*.cpp)
if(CMAKE_CXX_COMPILER_ID MATCHES Clang)
  add_compile_options(-fbracket-depth=1024) # the core has some very long tables
endif()
add_library(pksmcore STATIC ${CORE_SRC})
target_include_directories(pksmcore PUBLIC core/include core/include/enums core/include/personal core/include/pkx core/include/sav core/include/utils core/include/wcx core/memecrypto core/memecrypto/include core/pcg-cpp/include core-config)
find_package(SDL2 REQUIRED)
# Kept apart from romfs/ so the preview never adds anything to the Switch app.
add_custom_target(romfsdata ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/romfs/fonts ${CMAKE_BINARY_DIR}/run/romfs/fonts
  COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/romfs/credits.txt ${CMAKE_SOURCE_DIR}/romfs/pictures.txt ${CMAKE_BINARY_DIR}/run/romfs/
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/romfs/scripts ${CMAKE_BINARY_DIR}/run/romfs/scripts
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/romfs/licenses ${CMAKE_BINARY_DIR}/run/romfs/licenses
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/core/strings ${CMAKE_BINARY_DIR}/run/romfs/i18n
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/core/personals ${CMAKE_BINARY_DIR}/run/romfs/personal)
file(GLOB APP_SRC src/*.cpp src/*.c)
if(EXISTS ${CMAKE_SOURCE_DIR}/romfs/art.pak)
  configure_file(romfs/art.pak ${CMAKE_BINARY_DIR}/run/romfs/art.pak COPYONLY)
endif()
add_executable(pksm ${APP_SRC})
set_source_files_properties(src/picoc_all.c PROPERTIES COMPILE_OPTIONS "-funsigned-char") # as on the consoles the scripts were written for
target_include_directories(pksm PRIVATE src third_party ${SDL2_INCLUDE_DIRS})
target_link_libraries(pksm PRIVATE pksmcore SDL2::SDL2)
find_package(CURL)
find_package(ZLIB)
if(CURL_FOUND AND ZLIB_FOUND) # without it, the pictures come from art.pak
  target_compile_definitions(pksm PRIVATE WITH_CURL)
  target_link_libraries(pksm PRIVATE CURL::libcurl ZLIB::ZLIB)
endif()
set_target_properties(pksm PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/run)
add_dependencies(pksm romfsdata)
add_executable(make_test_save EXCLUDE_FROM_ALL tools/make_test_save.cpp src/session.cpp src/details.cpp src/bank.cpp src/save_view.cpp src/platform_desktop.cpp src/platform_common.cpp)
target_include_directories(make_test_save PRIVATE src)
target_link_libraries(make_test_save PRIVATE pksmcore)
add_executable(session_test EXCLUDE_FROM_ALL tests/session_test.cpp src/session.cpp src/details.cpp src/bank.cpp src/save_view.cpp)
target_include_directories(session_test PRIVATE src)
target_link_libraries(session_test PRIVATE pksmcore)
add_executable(compare_pkhex EXCLUDE_FROM_ALL tests/compare_pkhex.cpp src/session.cpp src/details.cpp src/bank.cpp src/save_view.cpp src/platform_desktop.cpp src/platform_common.cpp)
target_include_directories(compare_pkhex PRIVATE src)
target_link_libraries(compare_pkhex PRIVATE pksmcore)
