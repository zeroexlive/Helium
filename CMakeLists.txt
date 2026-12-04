cmake_minimum_required(VERSION 3.20)
project(helium VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
option(HELIUM_CORE_ONLY "Build core library and tests without GUI" OFF)
option(HELIUM_SANITIZERS "Build Helium targets with ASan and UBSan" OFF)
option(HELIUM_OFFLINE "Fail instead of downloading dependencies" OFF)
set(HELIUM_CUI_DIR "" CACHE PATH "Local checkout of CUI v1.5.0")
set(CUI_PLATFORM "auto" CACHE STRING "CUI window backend")

function(helium_defaults target)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
  if(HELIUM_SANITIZERS)
    target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${target} PRIVATE -fsanitize=address,undefined)
  endif()
endfunction()

# --- SQLite: system package first, pinned amalgamation fallback -------------
find_package(SQLite3 QUIET)
if(SQLite3_FOUND)
  add_library(helium_sqlite INTERFACE)
  target_link_libraries(helium_sqlite INTERFACE SQLite::SQLite3)
else()
  if(HELIUM_OFFLINE)
    message(FATAL_ERROR "SQLite3 dev package not found and HELIUM_OFFLINE=ON")
  endif()
  include(FetchContent)
  # SQLite 3.46.1 amalgamation from sqlite.org (SHA256 verified).
  FetchContent_Declare(sqlite_amalgamation
    URL https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip
    URL_HASH SHA256=77823cb110929c2bcb0f5d48e4833b5c59a8a6e40cdea3936b99e199dbbe5784)
  FetchContent_MakeAvailable(sqlite_amalgamation)
  add_library(helium_sqlite STATIC ${sqlite_amalgamation_SOURCE_DIR}/sqlite3.c)
  target_include_directories(helium_sqlite PUBLIC ${sqlite_amalgamation_SOURCE_DIR})
  target_compile_definitions(helium_sqlite PRIVATE
    SQLITE_THREADSAFE=1 SQLITE_ENABLE_FTS5 SQLITE_DQS=0)
  find_package(Threads REQUIRED)
  target_link_libraries(helium_sqlite PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
  if(UNIX)
    target_link_libraries(helium_sqlite PUBLIC m)
  endif()
endif()

add_library(helium-core STATIC
  src/core/db.c src/core/posting.c src/core/query.c src/core/seed.c)
target_include_directories(helium-core PUBLIC include)
target_link_libraries(helium-core PUBLIC helium_sqlite)
helium_defaults(helium-core)

enable_testing()
add_executable(helium-core-test tests/test_core.c)
target_link_libraries(helium-core-test PRIVATE helium-core)
helium_defaults(helium-core-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-core-test PRIVATE -UNDEBUG)
endif()
add_test(NAME core COMMAND helium-core-test)

if(NOT HELIUM_CORE_ONLY)
  set(CUI_TEXT_SHAPING ON CACHE BOOL "Shape static Arabic/Persian text" FORCE)
  set(CUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(CUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  if(HELIUM_CUI_DIR)
    add_subdirectory("${HELIUM_CUI_DIR}" "${CMAKE_BINARY_DIR}/cui")
  elseif(HELIUM_OFFLINE)
    message(FATAL_ERROR "HELIUM_OFFLINE=ON and HELIUM_CUI_DIR is not set")
  else()
    include(FetchContent)
    FetchContent_Declare(cui
      GIT_REPOSITORY https://github.com/yappologistic/CUI.git
      # v1.5.0, pinned to the exact commit verified for Folio.
      GIT_TAG f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(cui)
  endif()
  add_executable(helium src/ui/main.c)
  target_link_libraries(helium PRIVATE helium-core cui::cui)
  helium_defaults(helium)
  cui_app_target(helium)
  include(GNUInstallDirs)
  install(TARGETS helium RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES assets/tokens.json assets/logo.svg
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium)
endif()
