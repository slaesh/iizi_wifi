file(GLOB_RECURSE app_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../examples/basic/basic.cpp")
    list(APPEND app_sources "${CMAKE_CURRENT_SOURCE_DIR}/../examples/basic/basic.cpp")
endif()

idf_component_register(
    SRCS ${app_sources}
    INCLUDE_DIRS "."
)
