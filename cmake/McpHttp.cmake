# Compile the pinned, portable parser directly; no configure-time downloads,
# shared DLLs, native CPU requirements, networking at startup or second EXE.
enable_language(C)
find_package(Threads REQUIRED)
add_library(daste_mcp_http STATIC
  DK/Adapters/McpHttpServer.cpp
  third_party/llhttp/src/api.c
  third_party/llhttp/src/http.c
  third_party/llhttp/src/llhttp.c)
target_include_directories(daste_mcp_http PRIVATE third_party/llhttp/include)
target_compile_features(daste_mcp_http PRIVATE c_std_11 cxx_std_20)
target_link_libraries(daste_mcp_http PUBLIC Threads::Threads)
if(WIN32)
  target_compile_definitions(daste_mcp_http PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_link_libraries(daste_mcp_http PUBLIC ws2_32 bcrypt)
endif()
