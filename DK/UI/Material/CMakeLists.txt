cmake_minimum_required(VERSION 3.20)
project(DKMaterial LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "DKMaterial currently targets Windows only")
endif()

add_library(DKMaterial STATIC
  src/EffectInterop.cpp
  src/GeometryClip.cpp
  src/ShadowEffect.cpp
  src/BackdropHost.cpp
  src/CompositionGlass.cpp
  src/OpticalGlass.cpp
  src/SystemBackdrop.cpp
  src/MaterialPolicy.cpp
  src/MaterialEngine.cpp
  src/Diagnostics.cpp
  adapters/Win32Host.cpp
  adapters/CAbiBridge.cpp
)

add_library(DK::Material ALIAS DKMaterial)

target_compile_features(DKMaterial PUBLIC cxx_std_20)
set_target_properties(DKMaterial PROPERTIES
  CXX_STANDARD 20
  CXX_STANDARD_REQUIRED ON
  CXX_EXTENSIONS OFF
)

target_include_directories(DKMaterial
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(DKMaterial
  PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
)

if(MSVC)
  target_compile_options(DKMaterial PRIVATE /utf-8 /bigobj /W3)
endif()

target_link_libraries(DKMaterial
  PUBLIC
    user32
    gdi32
    dwmapi
    d2d1
    comctl32
    advapi32
    windowsapp
    CoreMessaging
    dxguid
)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  include(CTest)
  if(BUILD_TESTING)
    add_executable(dk_material_test tests/MaterialEngineTest.cpp)
    target_link_libraries(dk_material_test PRIVATE DKMaterial)
    target_compile_definitions(dk_material_test PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
    if(MSVC)
      target_compile_options(dk_material_test PRIVATE /utf-8 /UNDEBUG)
    endif()
    add_test(NAME dk_material_engine COMMAND dk_material_test)
  endif()
endif()
