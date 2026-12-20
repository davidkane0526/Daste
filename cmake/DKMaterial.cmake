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
    # DKMaterial 1.2.0 candidate (branch claude/glass-edge f672539): glass edge
    # (thickness). Switch to the v1.2.0 tag (shallow) once it is published.
    GIT_TAG        f672539c0b9662fdd5057d398258d5adce95e7b4
    GIT_SHALLOW    FALSE
  )
  FetchContent_MakeAvailable(DKMaterial)
endif()
