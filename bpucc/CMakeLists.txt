cmake_minimum_required(VERSION 3.16)
project(bpucc VERSION 0.2.9 LANGUAGES C)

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

add_executable(bpucc
  src/main.c src/ast.c src/check.c src/emit.c src/listing.c
  ${BISON_parser_OUTPUTS} ${FLEX_lexer_OUTPUTS})
target_include_directories(bpucc PRIVATE src ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(bpucc PRIVATE
  _POSIX_C_SOURCE=200809L BPUCC_VERSION="${PROJECT_VERSION}")
set_target_properties(bpucc PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(bpucc PRIVATE -Wall -Wextra)
endif()

add_executable(bitrun tests/bitrun.c)      # runs a list of instructions
target_compile_definitions(bitrun PRIVATE BPUCC_VERSION="${PROJECT_VERSION}")

include(GNUInstallDirs)
install(TARGETS bpucc bitrun RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

enable_testing()
add_test(NAME language
  COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/run.sh
          $<TARGET_FILE:bpucc> ${CMAKE_CURRENT_SOURCE_DIR}
          $<TARGET_FILE:bitrun>)
