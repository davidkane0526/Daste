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
    # DKMaterial 1.2.0 candidate (branch claude/glass-edge 8de455c): glass edge
    # (thickness) and glass tone (floor and ceiling). Switch to the v1.2.0 tag (shallow) once it is published.
    GIT_TAG        8de455c05edc5df5e88b172d7f8015b9e6693da3
    GIT_SHALLOW    FALSE
  )
  FetchContent_MakeAvailable(DKMaterial)
endif()
