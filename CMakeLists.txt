cmake_minimum_required(VERSION 3.21)
project(helium VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
option(HELIUM_CORE_ONLY "Build core library and tests without GUI" OFF)
option(HELIUM_SANITIZERS "Build Helium targets with ASan and UBSan" OFF)
option(HELIUM_OFFLINE "Fail instead of downloading dependencies" OFF)
set(HELIUM_CUI_DIR "" CACHE PATH "Local checkout of CUI v1.5.0")
set(CUI_PLATFORM "auto" CACHE STRING "CUI window backend")

function(helium_defaults target)
  if(MSVC)
    # /utf-8: Persian string literals are UTF-8 in source and at runtime.
    target_compile_options(${target} PRIVATE /W3 /utf-8)
    target_compile_definitions(${target} PRIVATE
      _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN NOMINMAX)
  elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
  if(HELIUM_SANITIZERS AND NOT MSVC)
    target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${target} PRIVATE -fsanitize=address,undefined)
  endif()
endfunction()

# --- SQLite: system package first, pinned amalgamation fallback -------------
find_package(SQLite3 QUIET)
if(NOT SQLite3_FOUND)
  find_package(unofficial-sqlite3 CONFIG QUIET) # vcpkg
endif()
if(SQLite3_FOUND)
  add_library(helium_sqlite INTERFACE)
  target_link_libraries(helium_sqlite INTERFACE SQLite::SQLite3)
elseif(TARGET unofficial::sqlite3::sqlite3)
  add_library(helium_sqlite INTERFACE)
  target_link_libraries(helium_sqlite INTERFACE unofficial::sqlite3::sqlite3)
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

# Vazirmatn (primary UI + PDF font), pinned v33.003 from the official
# rastikerdar/vazirmatn repository, OFL-1.1. Individual files are fetched
# (the release zip contains non-ASCII paths that break extraction under
# some locales); each SHA256 matches the official release zip members
# (zip SHA256 0a9afd41967e6f57096a56a181a23f81a2b999b62f1f2a4e4b26736580854fdb).
# Binary fonts are fetched at build time and installed with the app;
# they are not committed to the repository.
if(HELIUM_OFFLINE)
  set(HELIUM_FONT_DIR "" CACHE PATH "Directory with Vazirmatn-*.ttf")
else()
  include(FetchContent)
  set(_vaz_base https://raw.githubusercontent.com/rastikerdar/vazirmatn/v33.003)
  FetchContent_Declare(vazirmatn_regular
    URL ${_vaz_base}/fonts/ttf/Vazirmatn-Regular.ttf
    URL_HASH SHA256=b69fd4c680b8f3f225feabcc655a2c585d97627b8f5f5c0f9985e894069f3a56
    DOWNLOAD_NO_EXTRACT TRUE)
  FetchContent_Declare(vazirmatn_medium
    URL ${_vaz_base}/fonts/ttf/Vazirmatn-Medium.ttf
    URL_HASH SHA256=b986623e4ddef10755e04be39f8ea7bcb1dc08bfe8dd0aa6af395736f256ad4a
    DOWNLOAD_NO_EXTRACT TRUE)
  FetchContent_Declare(vazirmatn_bold
    URL ${_vaz_base}/fonts/ttf/Vazirmatn-Bold.ttf
    URL_HASH SHA256=f635fdbea28f265de395ba83b4b1570dcf2f58d13c65469e61903b1c2d2ae723
    DOWNLOAD_NO_EXTRACT TRUE)
  FetchContent_Declare(vazirmatn_ofl
    URL ${_vaz_base}/OFL.txt
    URL_HASH SHA256=17e355067c8284f47743a1ee3b1ef7ff684ff0601eda357f9353b10b3016ab31
    DOWNLOAD_NO_EXTRACT TRUE)
  FetchContent_MakeAvailable(vazirmatn_regular vazirmatn_medium
                             vazirmatn_bold vazirmatn_ofl)
  set(HELIUM_FONT_DIR "${CMAKE_BINARY_DIR}/fonts")
  file(MAKE_DIRECTORY ${HELIUM_FONT_DIR})
  file(COPY ${vazirmatn_regular_SOURCE_DIR}/Vazirmatn-Regular.ttf
            ${vazirmatn_medium_SOURCE_DIR}/Vazirmatn-Medium.ttf
            ${vazirmatn_bold_SOURCE_DIR}/Vazirmatn-Bold.ttf
       DESTINATION ${HELIUM_FONT_DIR})
  set(HELIUM_FONT_OFL "${vazirmatn_ofl_SOURCE_DIR}/OFL.txt")
endif()

# --- Invoice PDF export: Cairo + Pango (correct Persian shaping and
# font embedding). Optional: without them hl_export_invoice_pdf returns
# a clear error and everything else builds as before.
option(HELIUM_PDF "Invoice PDF export via Cairo/Pango when available" ON)
option(HELIUM_REQUIRE_PDF "Fail configure if PDF deps are missing (CI)" OFF)
option(HELIUM_REQUIRE_SODIUM "Fail configure if libsodium is missing (CI)" OFF)
option(HELIUM_REQUIRE_OPENSSL "Fail configure if OpenSSL is missing (CI)" OFF)
if(HELIUM_PDF)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(HELIUM_PDF_DEPS IMPORTED_TARGET
      pangocairo cairo fontconfig pangoft2)
  endif()
endif()
if(HELIUM_REQUIRE_PDF AND NOT HELIUM_PDF_DEPS_FOUND)
  message(FATAL_ERROR
    "HELIUM_REQUIRE_PDF=ON but pangocairo/cairo/fontconfig/pangoft2 not found")
endif()

# stb_image (public domain, v2.30) for barcode image-file decoding and
# camera MJPEG frames; pinned single header fetched like the font.
if(HELIUM_OFFLINE)
  set(HELIUM_STB_DIR "" CACHE PATH "Directory with stb_image.h")
  if(NOT HELIUM_STB_DIR AND HELIUM_CUI_DIR AND
     EXISTS "${HELIUM_CUI_DIR}/third_party/stb_image.h")
    set(HELIUM_STB_DIR "${HELIUM_CUI_DIR}/third_party")
  endif()
else()
  include(FetchContent)
  FetchContent_Declare(stb_image
    URL https://raw.githubusercontent.com/yappologistic/CUI/f9597a30d3bba4f7ef3e0f918e31c28bdcd4d2a3/third_party/stb_image.h
    URL_HASH SHA256=594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3
    DOWNLOAD_NO_EXTRACT TRUE)
  FetchContent_MakeAvailable(stb_image)
  set(HELIUM_STB_DIR "${stb_image_SOURCE_DIR}")
endif()

# Barcode/QR decoder: ZXing-C++ when available (QR, DataMatrix,
# EAN-13/8, UPC-A/E, Code128/39, ...). Optional: without it the scan
# dialog shows an honest unavailable state and manual/USB entry works.
option(HELIUM_BARCODE "Barcode/QR decoding via ZXing-C++ when available" ON)
option(HELIUM_REQUIRE_BARCODE "Fail configure if ZXing is missing (CI)" OFF)
set(HELIUM_HAVE_ZXING OFF)
if(HELIUM_BARCODE)
  find_package(ZXing QUIET)
  if(ZXing_FOUND)
    set(HELIUM_HAVE_ZXING ON)
  endif()
endif()
if(HELIUM_REQUIRE_BARCODE AND NOT HELIUM_HAVE_ZXING)
  message(FATAL_ERROR "HELIUM_REQUIRE_BARCODE=ON but ZXing-C++ not found")
endif()

add_library(helium-core STATIC
  src/core/db.c src/core/posting.c src/core/query.c
  src/core/pdf.c src/core/spec.c src/core/auth.c src/core/net.c src/core/license.c
  src/core/scan.c)
if(HELIUM_HAVE_ZXING)
  target_sources(helium-core PRIVATE src/core/scan_zxing.cpp)
  target_compile_definitions(helium-core PRIVATE HELIUM_HAVE_ZXING)
  target_link_libraries(helium-core PUBLIC ZXing::ZXing)
  message(STATUS "Helium: barcode/QR decoding via ZXing-C++")
else()
  message(WARNING "ZXing-C++ not found: barcode camera/image decoding disabled (manual entry still works)")
endif()
if(HELIUM_STB_DIR AND EXISTS "${HELIUM_STB_DIR}/stb_image.h")
  target_include_directories(helium-core PRIVATE ${HELIUM_STB_DIR})
  target_compile_definitions(helium-core PRIVATE HELIUM_HAVE_STB_IMAGE)
else()
  message(WARNING "stb_image.h not found: barcode image-file decoding disabled (camera/manual entry still work)")
endif()
target_include_directories(helium-core PUBLIC include)
include(GNUInstallDirs)
# The schema SQL file is read at runtime, never embedded. These are
# only search paths: source tree for dev builds, installed share dir.
target_compile_definitions(helium-core PRIVATE
  HELIUM_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  HELIUM_INSTALL_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/helium")
target_link_libraries(helium-core PUBLIC helium_sqlite)
# Argon2id password/recovery verifiers via libsodium (preferred);
# OpenSSL PBKDF2 remains the fallback in auth.c. HELIUM_USE_SODIUM=OFF
# forces the fallback (e.g. to test it on machines with libsodium).
option(HELIUM_USE_SODIUM "Use libsodium Argon2id when available" ON)
find_package(PkgConfig QUIET)
if(HELIUM_USE_SODIUM AND PkgConfig_FOUND)
  pkg_check_modules(HELIUM_SODIUM IMPORTED_TARGET libsodium)
endif()
if(HELIUM_USE_SODIUM AND NOT HELIUM_SODIUM_FOUND)
  find_package(unofficial-sodium CONFIG QUIET) # vcpkg
endif()
if(HELIUM_SODIUM_FOUND)
  target_compile_definitions(helium-core PRIVATE HELIUM_HAVE_SODIUM)
  target_link_libraries(helium-core PUBLIC PkgConfig::HELIUM_SODIUM)
  message(STATUS "Helium: Argon2id password hashing via libsodium ${HELIUM_SODIUM_VERSION}")
elseif(TARGET unofficial-sodium::sodium)
  target_compile_definitions(helium-core PRIVATE HELIUM_HAVE_SODIUM)
  target_link_libraries(helium-core PUBLIC unofficial-sodium::sodium)
  message(STATUS "Helium: Argon2id password hashing via libsodium (vcpkg)")
elseif(HELIUM_REQUIRE_SODIUM)
  message(FATAL_ERROR "HELIUM_REQUIRE_SODIUM=ON but libsodium not found")
else()
  message(WARNING "libsodium unavailable or disabled: password hashing falls back to OpenSSL PBKDF2")
endif()
if(WIN32)
  # bcrypt: BCryptGenRandom CSPRNG. ws2_32/iphlpapi: networking.
  target_link_libraries(helium-core PUBLIC bcrypt ws2_32 iphlpapi)
endif()
find_package(OpenSSL QUIET)
find_package(Threads REQUIRED)
target_link_libraries(helium-core PUBLIC Threads::Threads)
if(OPENSSL_FOUND)
  target_compile_definitions(helium-core PRIVATE HELIUM_HAVE_OPENSSL)
  # Crypto: password hashing. SSL: host/client networking (TLS).
  target_link_libraries(helium-core PUBLIC OpenSSL::Crypto OpenSSL::SSL)
  message(STATUS "Helium: password hashing + networking TLS via OpenSSL ${OPENSSL_VERSION}")
  # Windows: OpenSSL is used as DLLs (vcpkg x64-windows). The DLLs call
  # back into the executable via OPENSSL_Applink, which must be defined
  # in each executable that links OpenSSL (CI run #26: network + license
  # tests failed with "no OPENSSL_Applink"). The stub must live in the
  # executable itself, not in the helium-core static library, or the
  # linker drops the unreferenced symbol.
  if(WIN32)
    set(HELIUM_OPENSSL_APPLINK_SRC src/core/openssl_applink.c)
  endif()
elseif(HELIUM_REQUIRE_OPENSSL)
  message(FATAL_ERROR "HELIUM_REQUIRE_OPENSSL=ON but OpenSSL not found")
else()
  message(WARNING "Helium: OpenSSL not found; password hashing disabled")
endif()
if(HELIUM_PDF_DEPS_FOUND)
  target_compile_definitions(helium-core PRIVATE HELIUM_HAVE_PDF=1)
  target_link_libraries(helium-core PRIVATE PkgConfig::HELIUM_PDF_DEPS)
else()
  message(WARNING "pangocairo/cairo/fontconfig not found: invoice PDF export disabled")
endif()
if(HELIUM_FONT_DIR)
  target_compile_definitions(helium-core PRIVATE
    HELIUM_FONT_DIR="${HELIUM_FONT_DIR}")
endif()
helium_defaults(helium-core)

enable_testing()
add_executable(helium-core-test tests/test_core.c ${HELIUM_OPENSSL_APPLINK_SRC})
target_link_libraries(helium-core-test PRIVATE helium-core)
helium_defaults(helium-core-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-core-test PRIVATE -UNDEBUG)
endif()
add_test(NAME core COMMAND helium-core-test)
if(HELIUM_SANITIZERS)
  set_tests_properties(core PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()
add_executable(helium-text-test tests/test_text.c)
helium_defaults(helium-text-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-text-test PRIVATE -UNDEBUG)
endif()
add_test(NAME text COMMAND helium-text-test)
add_executable(helium-lines-test tests/test_lines.c)
helium_defaults(helium-lines-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-lines-test PRIVATE -UNDEBUG)
endif()
add_test(NAME lines COMMAND helium-lines-test)
add_executable(helium-actions-test tests/test_actions.c ${HELIUM_OPENSSL_APPLINK_SRC})
target_link_libraries(helium-actions-test PRIVATE helium-core)
helium_defaults(helium-actions-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-actions-test PRIVATE -UNDEBUG)
endif()
add_test(NAME actions COMMAND helium-actions-test)
if(HELIUM_SANITIZERS)
  set_tests_properties(actions PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()
add_executable(helium-zoom-test tests/test_zoom.c ${HELIUM_OPENSSL_APPLINK_SRC})
target_link_libraries(helium-zoom-test PRIVATE helium-core)
helium_defaults(helium-zoom-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-zoom-test PRIVATE -UNDEBUG)
endif()
add_test(NAME zoom COMMAND helium-zoom-test)
if(HELIUM_SANITIZERS)
  set_tests_properties(zoom PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()

add_executable(helium-onboarding-test tests/test_onboarding.c ${HELIUM_OPENSSL_APPLINK_SRC})
target_link_libraries(helium-onboarding-test PRIVATE helium-core)
helium_defaults(helium-onboarding-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-onboarding-test PRIVATE -UNDEBUG)
endif()
add_test(NAME onboarding COMMAND helium-onboarding-test)
if(HELIUM_SANITIZERS)
  set_tests_properties(onboarding PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()

add_executable(helium-responsive-test tests/test_responsive.c)
helium_defaults(helium-responsive-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-responsive-test PRIVATE -UNDEBUG)
endif()
add_test(NAME responsive COMMAND helium-responsive-test)

add_executable(helium-network-test tests/test_network.c ${HELIUM_OPENSSL_APPLINK_SRC})
target_link_libraries(helium-network-test PRIVATE helium-core)
helium_defaults(helium-network-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-network-test PRIVATE -UNDEBUG)
endif()
add_test(NAME network COMMAND helium-network-test)
add_executable(helium-license-test tests/test_license.c ${HELIUM_OPENSSL_APPLINK_SRC})
target_link_libraries(helium-license-test PRIVATE helium-core)
helium_defaults(helium-license-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-license-test PRIVATE -UNDEBUG)
endif()
add_test(NAME license COMMAND helium-license-test)
if(HELIUM_SANITIZERS)
  set_tests_properties(license PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()
add_executable(helium-scan-test tests/test_scan.cpp ${HELIUM_OPENSSL_APPLINK_SRC})
if(HELIUM_HAVE_ZXING)
  target_compile_definitions(helium-scan-test PRIVATE HELIUM_HAVE_ZXING)
endif()
target_link_libraries(helium-scan-test PRIVATE helium-core)
helium_defaults(helium-scan-test)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(helium-scan-test PRIVATE -UNDEBUG)
endif()
add_test(NAME scan COMMAND helium-scan-test)
if(HELIUM_SANITIZERS)
  set_tests_properties(scan PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()
if(HELIUM_SANITIZERS)
  set_tests_properties(network PROPERTIES ENVIRONMENT
    "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp")
endif()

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
  add_executable(helium src/ui/main.c src/ui/camera.c ${HELIUM_OPENSSL_APPLINK_SRC})
  target_link_libraries(helium PRIVATE helium-core cui::cui)
  if(WIN32)
    # Media Foundation camera capture for barcode scanning.
    target_link_libraries(helium PRIVATE mf mfplat mfreadwrite mfuuid ole32)
  endif()
  target_compile_definitions(helium PRIVATE
    HELIUM_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    HELIUM_INSTALL_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/helium"
    HELIUM_FONT_DIR="${HELIUM_FONT_DIR}")
  helium_defaults(helium)
  cui_app_target(helium)
  if(WIN32)
    # Bundle dependency DLLs (vcpkg) beside the exe so the artifact
    # runs extracted; system DLLs are excluded.
    install(TARGETS helium
      RUNTIME_DEPENDENCIES
        DIRECTORIES ${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin
                    ${CMAKE_BINARY_DIR}
        PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*"
        POST_EXCLUDE_REGEXES ".*[Ss]ystem32/.*"
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  else()
    install(TARGETS helium RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
  install(FILES README.md CHANGELOG.md docs/LIMITATIONS.md
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium)
  install(FILES assets/tokens.json assets/logo.svg
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium)
  # Provided onboarding kit assets (SVG icons/illustration/background
  # + tokens); the logo PNG is embedded as text in
  # src/helium_mark_asset.h so it ships in text snapshots.
  file(GLOB HELIUM_ONBOARDING_ASSETS assets/onboarding/*.svg
       assets/onboarding/tokens.json)
  install(FILES ${HELIUM_ONBOARDING_ASSETS}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium/assets/onboarding)
  # Helium icon pack: 44 custom SVGs recreated from the approved
  # icon-pack board (24x24 grid, #0E4E3B strokes, #22C55E accents);
  # see assets/icons/README.md. Installed as data, not wired into
  # the UI yet — nav/buttons still use the Lucide font in CUI.
  file(GLOB HELIUM_ICON_PACK assets/icons/*.svg assets/icons/README.md)
  install(FILES ${HELIUM_ICON_PACK}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium/assets/icons)
  install(FILES migrations/001_init.sql
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium/migrations)
endif()
if(HELIUM_FONT_DIR)
  install(FILES ${HELIUM_FONT_DIR}/Vazirmatn-Regular.ttf
                ${HELIUM_FONT_DIR}/Vazirmatn-Medium.ttf
                ${HELIUM_FONT_DIR}/Vazirmatn-Bold.ttf
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium/fonts)
  install(FILES ${HELIUM_FONT_OFL}
          DESTINATION ${CMAKE_INSTALL_DATADIR}/helium/fonts
          RENAME Vazirmatn-OFL.txt)
endif()
