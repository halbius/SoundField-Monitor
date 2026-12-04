cmake_minimum_required(VERSION 3.16)
project(SFDSP C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)

# Algorithmus-Kern (reines C, spaeter auch fuer den TI-Build)
add_library(sfcore STATIC src/SFCore.c)
target_include_directories(sfcore PUBLIC src)

# Host-seitige Koeffizientenberechnung
add_library(sfcoeffs STATIC src/SFCoeffs.cpp)
target_link_libraries(sfcoeffs PUBLIC sfcore)

# Offline-Test
add_executable(sftest tools/sftest.cpp)
target_link_libraries(sftest PRIVATE sfcoeffs)

if(MSVC)
  target_compile_options(sfcore PRIVATE /W4)
else()
  target_compile_options(sfcore PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_options(sfcoeffs PRIVATE -Wall -Wextra)
  target_compile_options(sftest PRIVATE -Wall -Wextra)
endif()
