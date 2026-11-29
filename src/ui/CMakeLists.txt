set(app_sources
    main.swift AppDelegate.swift GameView.swift TextPreparer.swift AudioOutput.swift
    Preferences.swift PreferencesWindow.swift
)

set(app_icon_svg "${PROJECT_SOURCE_DIR}/src/icon/swift_pal_02_sword_mountains.svg")
set(app_iconset "${CMAKE_CURRENT_BINARY_DIR}/SwiftPal.iconset")
set(app_icns "${CMAKE_CURRENT_BINARY_DIR}/SwiftPal.icns")
set(app_icon_commands)
foreach(size 16 32 128 256 512)
    math(EXPR double "${size} * 2")
    list(APPEND app_icon_commands
        COMMAND sips -s format png -z ${size} ${size} "${app_icon_svg}" --out "${app_iconset}/icon_${size}x${size}.png"
        COMMAND sips -s format png -z ${double} ${double} "${app_icon_svg}" --out "${app_iconset}/icon_${size}x${size}@2x.png"
    )
endforeach()
add_custom_command(OUTPUT "${app_icns}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${app_iconset}"
    ${app_icon_commands}
    COMMAND iconutil -c icns "${app_iconset}" -o "${app_icns}"
    DEPENDS "${app_icon_svg}"
    VERBATIM
)
set_source_files_properties("${app_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

if(SWIFT_PAL_APP_STORE)
    set(SWIFT_PAL_APP_STORE_PLIST true)
else()
    set(SWIFT_PAL_APP_STORE_PLIST false)
endif()
configure_file(Info.plist.in "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" @ONLY)
add_executable(SwiftPal MACOSX_BUNDLE ${app_sources}
    ../bridge/GameHost.cpp
    "${app_icns}"
)
target_link_libraries(SwiftPal PRIVATE swift_pal_engine
    "-framework AppKit" "-framework Foundation" "-framework CoreText" "-framework CoreGraphics"
    "-framework AVFoundation"
)
target_include_directories(SwiftPal PRIVATE ../bridge)
target_compile_options(SwiftPal PRIVATE
    "$<$<COMPILE_LANGUAGE:Swift>:-cxx-interoperability-mode=default>"
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-Xcc -std=c++20>"
)
set_target_properties(SwiftPal PROPERTIES
    Swift_MODULE_NAME SwiftPal
    OUTPUT_NAME "Swift Pal"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Info.plist"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.swiftpal.game"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "$(SWIFT_PAL_ARCHIVE_SIGNING)"
    XCODE_ATTRIBUTE_SWIFT_PAL_ARCHIVE_SIGNING "NO"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Automatic"
    XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME "YES"
    XCODE_ATTRIBUTE_SKIP_INSTALL "NO"
    XCODE_ATTRIBUTE_INSTALL_PATH "/Applications"
    XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_CURRENT_SOURCE_DIR}/SwiftPal.entitlements"
    XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
    XCODE_ATTRIBUTE_SWIFT_OBJC_INTEROP_MODE "objcxx"
    XCODE_ATTRIBUTE_SWIFT_INCLUDE_PATHS "$(inherited) \"${PROJECT_SOURCE_DIR}/src/bridge\""
    RUNTIME_OUTPUT_DIRECTORY "${PROJECT_SOURCE_DIR}/build/unsigned"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_SOURCE_DIR}/build/unsigned"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PROJECT_SOURCE_DIR}/build/unsigned/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${PROJECT_SOURCE_DIR}/build/unsigned/RelWithDebInfo"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${PROJECT_SOURCE_DIR}/build/unsigned/MinSizeRel"
)

if(CMAKE_GENERATOR MATCHES "Ninja")
    if(CMAKE_OSX_ARCHITECTURES)
        list(LENGTH CMAKE_OSX_ARCHITECTURES architecture_count)
        if(architecture_count GREATER 1)
            message(FATAL_ERROR "Use the Xcode preset to build multiple macOS architectures.")
        endif()
        set(swift_architecture "${CMAKE_OSX_ARCHITECTURES}")
    else()
        set(swift_architecture "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    set(swift_target "${swift_architecture}-apple-macosx${CMAKE_OSX_DEPLOYMENT_TARGET}")
    target_compile_options(SwiftPal PRIVATE "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-target ${swift_target}>")
    target_link_options(SwiftPal PRIVATE "SHELL:-target ${swift_target}")
    add_custom_command(TARGET SwiftPal POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E rm -f "$<TARGET_FILE_DIR:SwiftPal>/main.d"
        VERBATIM
    )
endif()

nxmpeg_embed_runtime(SwiftPal)
if(CMAKE_GENERATOR STREQUAL "Xcode")
    set_target_properties(SwiftPal PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "/\${SWIFT_PAL_APP_OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "/\${SWIFT_PAL_APP_OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "/\${SWIFT_PAL_APP_OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "/\${SWIFT_PAL_APP_OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "/\${SWIFT_PAL_APP_OUTPUT_DIR}"
        XCODE_ATTRIBUTE_SWIFT_PAL_APP_OUTPUT_DIR "${PROJECT_SOURCE_DIR}/build/unsigned/$(CONFIGURATION)"
        "XCODE_ATTRIBUTE_SWIFT_PAL_APP_OUTPUT_DIR[variant=Release]" "${PROJECT_SOURCE_DIR}/build/unsigned"
    )
    add_custom_command(TARGET SwiftPal POST_BUILD
        COMMAND "${PROJECT_SOURCE_DIR}/src/scripts/macos/sign_nested.sh"
        VERBATIM
    )
endif()

set(app_bundle "$<TARGET_BUNDLE_DIR:SwiftPal>")
if(CMAKE_GENERATOR STREQUAL "Xcode")
    set(app_bundle "${PROJECT_SOURCE_DIR}/build/unsigned$<$<NOT:$<CONFIG:Release>>:/$<CONFIG>>/Swift Pal.app")
endif()

set(CODE_SIGN_IDENTITY "" CACHE STRING "Signing identity for deploy. Empty auto-detects. Set - for ad hoc.")
add_custom_target(deploy
    COMMAND "${PROJECT_SOURCE_DIR}/src/scripts/macos/deploy.sh"
            "${app_bundle}" "${PROJECT_SOURCE_DIR}/build/dist"
            "${PROJECT_VERSION}" "${CODE_SIGN_IDENTITY}"
    DEPENDS SwiftPal
    USES_TERMINAL
    VERBATIM
)

add_custom_target(sign
    COMMAND "${PROJECT_SOURCE_DIR}/src/scripts/macos/deploy.sh"
            "${app_bundle}" "${PROJECT_SOURCE_DIR}/build/dist"
            "${PROJECT_VERSION}" "${CODE_SIGN_IDENTITY}" --app-only
    DEPENDS SwiftPal
    USES_TERMINAL
    VERBATIM
)
