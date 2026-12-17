# Standalone target and install tree. No vendor checkout, MFC, staging or
# legacy build script. The existing Windows CI also compiles this target.
if(NOT TARGET DKMaterial)
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/DK/UI/Material" "${CMAKE_BINARY_DIR}/DKMaterial")
endif()
add_executable(Daste WIN32
  DK/App/NativePanelMain.cpp DK/App/EmbeddedHistory.cpp DK/App/EmbeddedHistory/McpSettings.cpp DK/Services/WindowsPeerConnection.cpp DK/UI/Renderer/LiquidGlass.cpp DK/UI/Localization.cpp)
target_compile_features(Daste PRIVATE cxx_std_20)
target_compile_definitions(Daste PRIVATE
  DASTE_STANDALONE_VERSION=203 DASTE_NATIVE_BACKEND_ONLY=1 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
target_link_libraries(Daste PRIVATE SQLite::SQLite3 Threads::Threads daste_mcp_http DKMaterial
  d2d1 dwrite user32 wtsapi32 shell32 gdi32 windowscodecs ole32 oleaut32 oleacc comctl32
  advapi32 crypt32 bcrypt ncrypt secur32 ws2_32 iphlpapi winhttp dwmapi
  uxtheme imm32 comdlg32 winmm dxgi d3d11 d3dcompiler shlwapi uuid)
option(DASTE_ENABLE_PCH "Experimental STL-only PCH for the desktop application" OFF)
option(DASTE_PROFILE_COMPILE "MSVC compilation timing diagnostics (local experiments)" OFF)
set(DASTE_MSVC_COMPILE_JOBS "2" CACHE STRING "Parallel MSVC source compilations inside Daste (Visual Studio generator)")
if(NOT DASTE_MSVC_COMPILE_JOBS MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "DASTE_MSVC_COMPILE_JOBS must be a positive integer")
endif()
if(DASTE_ENABLE_PCH)
  target_precompile_headers(Daste PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:<string$<ANGLE-R>>" "$<$<COMPILE_LANGUAGE:CXX>:<vector$<ANGLE-R>>" "$<$<COMPILE_LANGUAGE:CXX>:<memory$<ANGLE-R>>" "$<$<COMPILE_LANGUAGE:CXX>:<functional$<ANGLE-R>>" "$<$<COMPILE_LANGUAGE:CXX>:<optional$<ANGLE-R>>" "$<$<COMPILE_LANGUAGE:CXX>:<unordered_map$<ANGLE-R>>")
endif()
if(MSVC)
  target_compile_options(Daste PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/bigobj> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
  if(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT STREQUAL "Embedded")
    # sccache needs object-embedded debug info; the linker still emits the PDB.
    target_compile_options(Daste PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Z7>)
  else()
    target_compile_options(Daste PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Zi>)
  endif()
  # Ninja already schedules individual sources. Bound MSBuild concurrency.
  if(CMAKE_GENERATOR MATCHES "^Visual Studio" AND NOT DASTE_ENABLE_PCH AND NOT DASTE_PROFILE_COMPILE)
    target_compile_options(Daste PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/MP${DASTE_MSVC_COMPILE_JOBS}>)
  endif()
  if(DASTE_PROFILE_COMPILE)
    target_compile_options(Daste PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Bt+> $<$<COMPILE_LANGUAGE:CXX>:/d2cgsummary>)
  endif()
  target_link_options(Daste PRIVATE /DEBUG:FULL /OPT:REF /OPT:ICF)
  add_custom_command(TARGET Daste POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/Testing/Temporary/symbols"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PDB_FILE:Daste>" "${CMAKE_BINARY_DIR}/Testing/Temporary/symbols/Daste.pdb" VERBATIM)
endif()
include(cmake/NativeIconResource.cmake)
install(TARGETS Daste RUNTIME DESTINATION . COMPONENT Native)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/ui/Daste.ui.json" DESTINATION ui COMPONENT Native)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/scripts/DasteUpdate.ps1" DESTINATION . COMPONENT Native)
# Carry the MIT notice in the existing file, preserving the update inventory.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" native_license)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/third_party/llhttp/LICENSE" native_http_license)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt" "${native_license}\n\nllhttp\n${native_http_license}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt" DESTINATION . COMPONENT Native)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/RELEASE_ALPHA203.md" DESTINATION . RENAME READ-FIRST.md COMPONENT Native)
# Optional SDK bridge, built independently by the packaging script. When
# absent, the native panel retains its Direct2D/Win32 material fallback.
set(DASTE_NATIVE_ACRYLIC_RUNTIME "" CACHE PATH "Optional private Windows App SDK runtime directory")
if(DASTE_NATIVE_ACRYLIC_RUNTIME)
  if(NOT EXISTS "${DASTE_NATIVE_ACRYLIC_RUNTIME}/DasteAcrylicBridge.dll" OR
     NOT EXISTS "${DASTE_NATIVE_ACRYLIC_RUNTIME}/Microsoft.WindowsAppRuntime.dll")
    message(FATAL_ERROR "Incomplete private acrylic runtime")
  endif()
  install(DIRECTORY "${DASTE_NATIVE_ACRYLIC_RUNTIME}/" DESTINATION AcrylicRuntime COMPONENT Native
    PATTERN "*.pdb" EXCLUDE PATTERN "*.lib" EXCLUDE PATTERN "*.exp" EXCLUDE PATTERN "*.obj" EXCLUDE PATTERN "*.ilk" EXCLUDE PATTERN "*.tlog" EXCLUDE)
endif()
if(BUILD_TESTING)
  add_test(NAME standalone_native_package
    COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}" "-DCONFIG=$<CONFIG>"
      "-DPACKAGE_DIR=${CMAKE_CURRENT_BINARY_DIR}/standalone-package-test" "-DPYTHON_EXECUTABLE=${Python3_EXECUTABLE}"
      "-DREQUIRE_NATIVE_PDB=${MSVC}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TestNativePackage.cmake")
  set_tests_properties(standalone_native_package PROPERTIES TIMEOUT 70 RUN_SERIAL TRUE)
endif()
