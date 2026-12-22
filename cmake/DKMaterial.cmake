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
    # DKMaterial 1.3.0 plus live glass-style sliders and the lighter accent (1.3.1, not
    # tagged yet). Pin the tag with GIT_SHALLOW TRUE once it exists.
    GIT_TAG        06d7d04bc09c9a21ad7864b12c286d71878fa2df
    GIT_SHALLOW    FALSE
  )
  FetchContent_MakeAvailable(DKMaterial)
endif()
