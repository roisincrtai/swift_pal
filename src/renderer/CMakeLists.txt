add_library(swift_pal_renderer STATIC surface.cpp font.cpp)
target_include_directories(swift_pal_renderer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(swift_pal_renderer PUBLIC swift_pal_resource)
target_compile_features(swift_pal_renderer PUBLIC cxx_std_20)
