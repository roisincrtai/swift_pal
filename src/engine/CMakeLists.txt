add_library(swift_pal_engine STATIC
    clock.cpp engine.cpp io.cpp present.cpp palette.cpp save.cpp world.cpp render.cpp movement.cpp
    script.cpp dialog.cpp ui.cpp menu.cpp startup.cpp video.cpp audio.cpp sound.cpp)
target_include_directories(swift_pal_engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(swift_pal_engine PUBLIC swift_pal_renderer nxformat nxscale nxresample)
target_compile_features(swift_pal_engine PUBLIC cxx_std_20)

if(BUILD_TESTING AND APPLE)
    add_executable(engine_trace tests/engine_trace.cpp)
    target_link_libraries(engine_trace PRIVATE swift_pal_engine "-framework CoreFoundation")
    target_compile_definitions(engine_trace PRIVATE NXMPEG_PLUGIN_DIR="${NXMPEG_PLUGIN_DIRECTORY}")
    set_target_properties(engine_trace PROPERTIES BUILD_RPATH "${NXMPEG_OUTPUT_DIRECTORY}"
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO")
    add_dependencies(engine_trace nxmpeg_plugins)
endif()
