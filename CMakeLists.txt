cmake_minimum_required(VERSION 3.16)
project(Heresy CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL3 REQUIRED IMPORTED_TARGET sdl3)
pkg_check_modules(EPOXY REQUIRED IMPORTED_TARGET epoxy)

add_executable(heresy src/main.cpp)
target_compile_options(heresy PRIVATE -Wall -Wno-missing-field-initializers)
target_link_libraries(heresy PRIVATE PkgConfig::SDL3 PkgConfig::EPOXY m)

add_executable(gen_test tools/gen_test.cpp)
target_include_directories(gen_test PRIVATE src)

# Tests split so `ctest` works headless by default:
#  - gen_seeds: non-GL generator check (always safe)
#  - heresy_smoke_zones: GL --shot smoke per zone, opt-in (needs SDL offscreen/llvmpipe)
enable_testing()
add_test(NAME gen_seeds COMMAND gen_test)
set_tests_properties(gen_seeds PROPERTIES LABELS "nogl")
option(HERESY_GL_SMOKE "Register GL --shot smoke tests (needs offscreen SDL/GL)" OFF)
if(HERESY_GL_SMOKE)
  foreach(LVL 1 2 3)
    add_test(NAME heresy_smoke_zone${LVL}
      COMMAND heresy --play --level ${LVL} --shot ${CMAKE_BINARY_DIR}/ctest-zone${LVL}.bmp --frames 30)
    set_tests_properties(heresy_smoke_zone${LVL} PROPERTIES
      ENVIRONMENT "SDL_VIDEODRIVER=offscreen" LABELS "gl;smoke" TIMEOUT 60)
  endforeach()
endif()
