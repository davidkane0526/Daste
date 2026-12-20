include_guard(GLOBAL)

if(NOT TARGET DKMaterial)
  include(FetchContent)
  set(DKMATERIAL_BUILD_STATIC ON CACHE BOOL "" FORCE)
  set(DKMATERIAL_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  set(DKMATERIAL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(DKMATERIAL_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(DKMATERIAL_INSTALL OFF CACHE BOOL "" FORCE)

  FetchContent_Declare(
    DKMaterial
    GIT_REPOSITORY https://github.com/davidkane0526/DKMaterial.git
    # DKMaterial 1.1.1 (main 9f464cc): minimum-power adapter for the noise tile.
    GIT_TAG        9f464cc617d9d85f553c670c07e70a4b2fde7f01
    GIT_SHALLOW    FALSE
  )
  FetchContent_MakeAvailable(DKMaterial)
endif()
