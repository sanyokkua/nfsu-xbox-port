cmake_minimum_required(VERSION 3.20)
project(nv2a_metal C OBJC)

# Metal renderer for the pushbuffer executor (XBOXRECOMP_METAL=ON, Apple
# only). Wraps the shader generators of nv2a_gl (gl_vsh.c, gl_psh.c) in MSL.
add_library(xbox_nv2a_metal STATIC
    nv2a_metal.m
    nv2a_post.m
    nv2a_metal_msl.c
    nv2a_frametime.c
    ../nv2a_gl/gl_vsh.c
    ../nv2a_gl/gl_psh.c
)
target_include_directories(xbox_nv2a_metal PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(xbox_nv2a_metal PUBLIC
    "-framework Metal" "-framework QuartzCore" "-framework Foundation")
# The back end needs macOS 14 / iOS 17 (dynamic vertex strides); the host
# checks that once before installing it, so the per-call warnings are noise.
set_source_files_properties(nv2a_metal.m nv2a_post.m PROPERTIES COMPILE_OPTIONS
    "-fobjc-arc;-Wno-unguarded-availability-new;-Wno-unguarded-availability")
target_compile_options(xbox_nv2a_metal PRIVATE -Wall -Wextra -Wno-unused-parameter
                       -Wno-missing-field-initializers -O2)
