cmake_minimum_required(VERSION 3.16)
project(dater VERSION 0.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DATER_WERROR "Treat compiler warnings as errors" OFF)
option(DATER_BUILD_TESTS "Build the unit and CLI tests" ON)
option(DATER_BUILD_GUI "Build the optional Qt6 Widgets GUI mockup when Qt6 is available" ON)

set(DATER_SOURCES
  src/xml.cpp
  src/header.cpp
  src/hash.cpp
  src/zip.cpp
  src/zip_writer.cpp
  src/disc/gamecube.cpp
  src/disc/chd.cpp
  src/disc/platform_sniff.cpp
  src/dat_parser.cpp
  src/dat_router.cpp
  src/dedup.cpp
  src/auditor.cpp
  src/organizer.cpp
  src/c_api.cpp
)

set(MINIZ_SOURCES
  third_party/miniz/miniz.c
  third_party/miniz/miniz_tdef.c
  third_party/miniz/miniz_tinfl.c
  third_party/miniz/miniz_zip.c
)

add_library(dater_objects OBJECT ${DATER_SOURCES} ${MINIZ_SOURCES})
set_target_properties(dater_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(dater_objects
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
          ${CMAKE_CURRENT_SOURCE_DIR}/third_party
          ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz
)
target_compile_definitions(dater_objects PRIVATE DATER_CORE_BUILD)

function(dater_warnings target)
  # Warnings apply to our C++ only; vendored miniz is compiled as C.
  if(MSVC)
    target_compile_options(${target} PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:/W4>
      $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
  else()
    target_compile_options(${target} PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -Wpedantic>)
  endif()
  if(DATER_WERROR)
    if(MSVC)
      target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/WX>)
    else()
      target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Werror>)
    endif()
  endif()
endfunction()

dater_warnings(dater_objects)

add_library(dater_static STATIC $<TARGET_OBJECTS:dater_objects>)
target_include_directories(dater_static PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(dater_static INTERFACE DATER_STATIC)
set_target_properties(dater_static PROPERTIES OUTPUT_NAME dater_static)

add_library(dater_shared SHARED $<TARGET_OBJECTS:dater_objects>)
target_include_directories(dater_shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(dater_shared PROPERTIES
  OUTPUT_NAME dater
  VERSION ${PROJECT_VERSION}
  SOVERSION 0
)

add_executable(dater_cli src/cli.cpp)
target_link_libraries(dater_cli PRIVATE dater_static)
set_target_properties(dater_cli PROPERTIES OUTPUT_NAME dater)
dater_warnings(dater_cli)

if(WIN32)
  set_target_properties(dater_shared PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

install(TARGETS dater_static dater_shared dater_cli
  RUNTIME DESTINATION bin
  LIBRARY DESTINATION lib
  ARCHIVE DESTINATION lib)
install(FILES include/dater.h DESTINATION include)

if(DATER_BUILD_GUI)
  find_package(Qt6 COMPONENTS Widgets Concurrent Svg QUIET)
  if(Qt6_FOUND)
    add_subdirectory(gui)
  else()
    message(STATUS "Qt6 Widgets/Concurrent/Svg not found; skipping the optional dater-gui target")
  endif()
endif()

if(DATER_BUILD_TESTS)
  enable_testing()

  include(FetchContent)
  FetchContent_Declare(
    catch2_header
    URL https://github.com/catchorg/Catch2/releases/download/v2.13.10/catch.hpp
    URL_HASH SHA256=3725c0f0a75f376a5005dde31ead0feb8f7da7507644c201b814443de8355170
    DOWNLOAD_NO_EXTRACT TRUE
  )
  FetchContent_MakeAvailable(catch2_header)

  add_executable(dater_tests
    tests/test_main.cpp
    tests/test_xml.cpp
    tests/test_hash.cpp
    tests/test_zip.cpp
    tests/test_dat_parser.cpp
    tests/test_dedup.cpp
    tests/test_auditor.cpp
    tests/test_fix_planner.cpp
    tests/test_content_unit.cpp
    tests/test_zip_writer.cpp
    tests/test_gamecube.cpp
    tests/test_chd.cpp
    tests/test_platform_sniff.cpp
    tests/test_organizer.cpp
    tests/test_dat_router.cpp
    tests/test_c_api.cpp
  )
  target_include_directories(dater_tests PRIVATE
    ${catch2_header_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz
  )
  target_link_libraries(dater_tests PRIVATE dater_static)
  target_compile_definitions(dater_tests PRIVATE
    DATER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  dater_warnings(dater_tests)

  add_test(NAME dater_unit COMMAND dater_tests)

  add_test(NAME dater_cli_help COMMAND dater_cli --help)
  add_test(NAME dater_cli_version COMMAND dater_cli --version)
  set_tests_properties(dater_cli_version PROPERTIES
    PASS_REGULAR_EXPRESSION "DaTer ${PROJECT_VERSION}")

  add_test(NAME dater_cli_audit_json
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/roms
      --json)
  set_tests_properties(dater_cli_audit_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"correct\"[ ]*:[ ]*2")

  add_test(NAME dater_cli_audit_text
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/roms)
  set_tests_properties(dater_cli_audit_text PROPERTIES
    PASS_REGULAR_EXPRESSION "MISNAMED")

  add_test(NAME dater_cli_audit_cmp
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample_cmp.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/roms
      --json)
  set_tests_properties(dater_cli_audit_cmp PROPERTIES
    PASS_REGULAR_EXPRESSION "\"missing\"[ ]*:[ ]*1")

  add_test(NAME dater_cli_dedup_json
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/roms
      --dedup
      --json)
  set_tests_properties(dater_cli_dedup_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"dedup\"[ ]*:")

  add_test(NAME dater_cli_disc_detection
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/discs
      --json)
  set_tests_properties(dater_cli_disc_detection PROPERTIES
    PASS_REGULAR_EXPRESSION "\"supported\"[ ]*:[ ]*false")

  add_test(NAME dater_cli_gamecube_json
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/gamecube.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/gamecube
      --json)
  set_tests_properties(dater_cli_gamecube_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"dedup_potential_bytes\"[ ]*:")

  add_test(NAME dater_cli_chd_json
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/chd.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/chd
      --json)
  set_tests_properties(dater_cli_chd_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"status\"[ ]*:[ ]*\"matched\"")

  add_test(NAME dater_cli_platform_hints_json
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/platform
      --json)
  set_tests_properties(dater_cli_platform_hints_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"platform\"[ ]*:[ ]*\"saturn\"")

  add_test(NAME dater_cli_organize_json
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/roms
      --organize ${CMAKE_CURRENT_BINARY_DIR}/organize-plan
      --json)
  set_tests_properties(dater_cli_organize_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"organize\"[ ]*:")

  add_test(NAME dater_cli_dat_dir_json
    COMMAND dater_cli
      --dat-dir ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/multi/dats
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/multi/roms
      --json)
  set_tests_properties(dater_cli_dat_dir_json PROPERTIES
    PASS_REGULAR_EXPRESSION "\"routing\"[ ]*:")

  add_test(NAME dater_cli_dat_and_dat_dir_error
    COMMAND dater_cli
      --dat ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample.dat
      --dat-dir ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/multi/dats
      --folder ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/multi/roms)
  set_tests_properties(dater_cli_dat_and_dat_dir_error PROPERTIES
    PASS_REGULAR_EXPRESSION "mutually exclusive")

  if(TARGET dater-gui)
    set(DATER_GUI_SHOT_DIR ${CMAKE_CURRENT_BINARY_DIR}/gui-screenshots)
    add_test(NAME dater_gui_screenshots
      COMMAND dater-gui --screenshots ${DATER_GUI_SHOT_DIR})
    set_tests_properties(dater_gui_screenshots PROPERTIES
      ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME dater_gui_screenshots_check
      COMMAND ${CMAKE_COMMAND} -DSHOT_DIR=${DATER_GUI_SHOT_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_gui_screenshots.cmake)
    set_tests_properties(dater_gui_screenshots_check PROPERTIES
      DEPENDS dater_gui_screenshots)
  endif()
endif()
