cmake_minimum_required(VERSION 3.10)
project(edslib C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -Wconversion)

add_library(eds STATIC
    src/eds_util.c
    src/eds_parse.c
    src/eds_free.c
    src/eds_query.c
    src/eds_dump.c
)
target_include_directories(eds PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(eds PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(eds_dump examples/eds_dump.c)
target_link_libraries(eds_dump PRIVATE eds)

enable_testing()
add_executable(test_eds tests/test_eds.c)
target_link_libraries(test_eds PRIVATE eds)
add_test(NAME test_eds COMMAND test_eds)

# Optional: validate against the bundled sample file
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/slave_X060P.eds)
    add_test(NAME sample_parse
             COMMAND eds_dump ${CMAKE_CURRENT_SOURCE_DIR}/slave_X060P.eds)
endif()
