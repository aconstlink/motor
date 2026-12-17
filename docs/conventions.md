# Editing conventions

- Match the surrounding C++20 code, including motor type aliases, ownership
  conventions and API/export macros. Check the module's typedefs.h and api.h.
- Use the repository .clang-format for touched code. Avoid unrelated formatting,
  renames, abstractions and opportunistic refactoring.
- Follow the neighboring module CMakeLists.txt for targets, public dependencies
  and shared/static linkage. Check consumers before changing a public header.
- Treat externals as dependency boundaries. Distinguish motor's CMake wrappers
  from upstream sources. Do not patch vendors or change pinned commits unless
  specifically requested.
