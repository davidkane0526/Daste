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
    # DKMaterial 1.3.0 plus live glass-style sliders, the lighter accent and dark glass
    # that leans slightly blue instead of plain grey, and MaterialSession::ready() (1.3.1,
    # not tagged yet). Pin the tag with GIT_SHALLOW TRUE once it exists.
    GIT_TAG        360ef5b478c87805e4cecabcdb89e1681a99c1fc
    GIT_SHALLOW    FALSE
  )
  FetchContent_MakeAvailable(DKMaterial)
endif()
