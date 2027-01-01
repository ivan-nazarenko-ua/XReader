cmake_minimum_required(VERSION 3.21)
project(XReader VERSION 1.2.1 LANGUAGES CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "XReader uses Microsoft Edge WebView2 and builds only for Windows")
endif()

option(XREADER_BUILD_TESTS "Build unit tests" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui LinguistTools Widgets)

qt_standard_project_setup()

set(WEBVIEW2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2")

# Logic without UI, shared with the tests.
add_library(xreader_core STATIC
    src/backgroundstore.cpp src/backgroundstore.h
    src/pagebuilder.cpp src/pagebuilder.h
    src/settings.cpp src/settings.h
    src/textparser.cpp src/textparser.h
)
target_include_directories(xreader_core PUBLIC src)
target_link_libraries(xreader_core PUBLIC Qt::Core Qt::Gui) # Gui only for QColor

configure_file(resources/app.rc.in app.rc @ONLY)

qt_add_executable(XReader
    WIN32
    src/main.cpp
    src/dialogs.cpp src/dialogs.h
    src/language.cpp src/language.h
    src/mainwindow.cpp src/mainwindow.h src/mainwindow.ui
    src/readerwindow.cpp src/readerwindow.h
    src/webview.cpp src/webview.h
    "${CMAKE_CURRENT_BINARY_DIR}/app.rc"
)
set_source_files_properties(src/main.cpp PROPERTIES
    COMPILE_DEFINITIONS "XREADER_VERSION=\"${PROJECT_VERSION}\"")
target_include_directories(XReader SYSTEM PRIVATE "${WEBVIEW2_DIR}/include")
target_link_libraries(XReader PRIVATE xreader_core Qt::Widgets ole32 shlwapi)

# Master templates are embedded too, to restore them if they are missing.
qt_add_resources(XReader "templates"
    PREFIX "/"
    BASE resources
    FILES resources/styles.css resources/container.html
)
qt_add_resources(XReader "scripts"
    PREFIX "/"
    BASE src
    FILES src/reader.js
)

qt_add_resources(XReader "flags"
    PREFIX "/"
    BASE resources
    FILES resources/flags/uk.png resources/flags/en.png resources/flags/fr.png
)

# Strings in the code are English. Run the "update_translations" target after
# changing them, then translate new entries in the .ts files.
qt_add_translations(XReader
    TS_FILES translations/xreader_uk.ts translations/xreader_fr.ts
    RESOURCE_PREFIX "/i18n"
    LUPDATE_OPTIONS -no-obsolete -locations none
)

set(RUNTIME_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/styles.css"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/container.html"
    "${WEBVIEW2_DIR}/x64/WebView2Loader.dll"
)
add_custom_command(TARGET XReader POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RUNTIME_FILES} "$<TARGET_FILE_DIR:XReader>"
    VERBATIM
)

# "portable" collects everything needed to run from a flash drive in dist/XReader.
# An existing settings.json and images in that folder are kept.
set(PORTABLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dist/XReader")
get_target_property(QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
get_filename_component(QT_BIN_DIR "${QMAKE_EXECUTABLE}" DIRECTORY)
get_filename_component(COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
add_custom_target(portable
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PORTABLE_DIR}/resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:XReader>" ${RUNTIME_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "${PORTABLE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/licenses" "${PORTABLE_DIR}/licenses"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PORTABLE_DIR}/licenses/webview2"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${WEBVIEW2_DIR}/LICENSE.txt" "${WEBVIEW2_DIR}/NOTICE.txt" "${PORTABLE_DIR}/licenses/webview2"
    COMMAND ${CMAKE_COMMAND} -E env "PATH=${COMPILER_DIR}\;${QT_BIN_DIR}\;$ENV{SystemRoot}/System32"
            "${QT_BIN_DIR}/windeployqt.exe" --compiler-runtime --translations uk,fr
            --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler
            --exclude-plugins qsvgicon,qsvg,qgif,qicns,qtga,qtiff,qwbmp,qwebp
            --skip-plugin-types generic,networkinformation,tls
            "${PORTABLE_DIR}/XReader.exe"
    DEPENDS XReader
    VERBATIM
)

if(XREADER_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    qt_add_executable(tst_core tests/tst_core.cpp)
    target_link_libraries(tst_core PRIVATE xreader_core Qt::Test)
    target_compile_definitions(tst_core PRIVATE
        SOURCE_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    add_test(NAME tst_core COMMAND tst_core)
    set_tests_properties(tst_core PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_BIN_DIR};PATH=path_list_prepend:${COMPILER_DIR}")
endif()
