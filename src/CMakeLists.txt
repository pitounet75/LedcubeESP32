FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.cpp ${CMAKE_SOURCE_DIR}/src/*.c)
idf_component_register(SRCS ${app_sources}
                       INCLUDE_DIRS "."
                       EMBED_FILES "www_embedded/index.html.gz")
