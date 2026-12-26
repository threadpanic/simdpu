cmake_minimum_required(VERSION 3.16)
project(qpucc VERSION 0.2.9 LANGUAGES C)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(BISON 3.6 REQUIRED)
find_package(FLEX 2.6 REQUIRED)

bison_target(parser src/parser.y ${CMAKE_CURRENT_BINARY_DIR}/parser.c
  COMPILE_FLAGS "-Wall -Wcounterexamples"
  DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/parser.h)
flex_target(lexer src/lexer.l ${CMAKE_CURRENT_BINARY_DIR}/lexer.c
  DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/lexer.h)
add_flex_bison_dependency(lexer parser)

add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/machine_text.c
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/src
          -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/machine_text.c
          -P ${CMAKE_CURRENT_SOURCE_DIR}/src/embed.cmake
  DEPENDS src/run.h src/run.c src/embed.cmake)

add_executable(qpucc
  src/main.c src/ast.c src/check.c src/gates.c src/listing.c
  ${CMAKE_CURRENT_BINARY_DIR}/machine_text.c
  ${BISON_parser_OUTPUTS} ${FLEX_lexer_OUTPUTS})
target_link_libraries(qpucc PRIVATE m)
add_executable(qrun src/qrun.c src/run.c)
target_link_libraries(qrun PRIVATE m)
target_include_directories(qpucc PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(qpucc PRIVATE
  _POSIX_C_SOURCE=200809L QPUCC_VERSION="${PROJECT_VERSION}")
target_compile_definitions(qrun PRIVATE QPUCC_VERSION="${PROJECT_VERSION}")
foreach(target qpucc qrun)
  set_target_properties(${target} PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()

include(GNUInstallDirs)
install(TARGETS qpucc qrun RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

enable_testing()
add_test(NAME language
  COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/run.sh
          $<TARGET_FILE:qpucc> $<TARGET_FILE:qrun> ${CMAKE_CURRENT_SOURCE_DIR})
