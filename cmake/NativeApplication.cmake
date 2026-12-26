# Standalone target and install tree. No vendor checkout, MFC, staging or
# legacy build script. The existing Windows CI also compiles this target.
include(cmake/DKMaterial.cmake)
add_executable(Daste WIN32
  DK/App/NativePanelMain.cpp DK/App/EmbeddedHistory.cpp DK/App/EmbeddedHistory/McpSettings.cpp DK/App/EmbeddedHistory/IPhoneSettings.cpp DK/App/EmbeddedHistory/AndroidSettings.cpp
  DK/Services/WindowsPeerConnection.cpp DK/Services/WindowsIPhoneProbe.cpp DK/Services/WindowsIPhoneClipboard.cpp DK/Services/IPhonePasteboardContent.cpp DK/Services/WindowsImageTranscode.cpp
  DK/Services/PhoneClipText.cpp DK/Services/AndroidPairingStore.cpp DK/Services/WindowsAndroidDiscovery.cpp DK/Services/WindowsAndroidClipboard.cpp
  DK/Services/WindowsMcpKernel.cpp
  DK/Sync/AppleCryptexDdi.cpp DK/Sync/AppleCrypto.cpp DK/Sync/AppleRemoteXpc.cpp DK/Sync/AppleRemotePairing.cpp
  DK/Sync/AppleTlsPskTunnel.cpp DK/Sync/AppleUserspaceTcp.cpp DK/Sync/AppleUsbCoreDevice.cpp
  DK/Sync/AdbKey.cpp DK/Sync/AdbTls.cpp DK/Sync/AdbPairing.cpp DK/Sync/AdbConnection.cpp DK/Sync/AndroidClipSession.cpp
  DK/UI/Renderer/LiquidGlass.cpp DK/UI/Localization.cpp)
target_compile_features(Daste PRIVATE cxx_std_20)
target_compile_definitions(Daste PRIVATE
  DASTE_STANDALONE_VERSION=235 DASTE_NATIVE_BACKEND_ONLY=1 UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
target_link_libraries(Daste PRIVATE SQLite::SQLite3 Threads::Threads daste_mcp_http DKMaterial
  d2d1 dwrite user32 wtsapi32 shell32 gdi32 windowscodecs ole32 oleaut32 oleacc comctl32
  advapi32 crypt32 bcrypt ncrypt secur32 ws2_32 iphlpapi dnsapi winhttp dwmapi
  uxtheme imm32 comdlg32 winmm dxgi d3d11 d3dcompiler shlwapi uuid)
option(DASTE_ENABLE_PCH "Experimental STL-only PCH for the desktop application" OFF)
option(DASTE_PROFILE_COMPILE "MSVC compilation timing diagnostics (local experiments)" OFF)
option(DASTE_ENABLE_LTCG "Whole-program optimization (/GL, /LTCG) of the Release application" ON)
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
  # Only Daste's own sources: the static libraries are shared with the tests,
  # which link without /LTCG. Other configurations keep their faster link.
  if(DASTE_ENABLE_LTCG)
    if(daste_compact AND TARGET daste_sqlite)
      target_compile_options(daste_sqlite PRIVATE $<$<CONFIG:Release>:/GL>)
    endif()
    target_compile_options(Daste PRIVATE $<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>>:/GL>)
    target_link_options(Daste PRIVATE $<$<CONFIG:Release>:/LTCG> $<$<CONFIG:Release>:/INCREMENTAL:NO>)
  endif()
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
file(READ "${dkmaterial_SOURCE_DIR}/LICENSE" native_dkmaterial_license)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt" "${native_license}\n\nllhttp\n${native_http_license}\n\nDKMaterial\n${native_dkmaterial_license}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt" DESTINATION . COMPONENT Native)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/RELEASE_ALPHA235.md" DESTINATION . RENAME READ-FIRST.md COMPONENT Native)
if(BUILD_TESTING)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_test(NAME standalone_native_package
    COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}" "-DCONFIG=$<CONFIG>"
      "-DPACKAGE_DIR=${CMAKE_CURRENT_BINARY_DIR}/standalone-package-test" "-DPYTHON_EXECUTABLE=${Python3_EXECUTABLE}"
      "-DREQUIRE_NATIVE_PDB=${MSVC}"
      "-DCOMPACT_RELEASE=$<AND:$<BOOL:${daste_compact}>,$<CONFIG:Release>>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/TestNativePackage.cmake")
  set_tests_properties(standalone_native_package PROPERTIES TIMEOUT 70 RUN_SERIAL TRUE)
endif()
