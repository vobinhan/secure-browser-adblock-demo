qt_add_executable(secure_browser_demo
    main.cpp
    mainwindow.h
    mainwindow.cpp
    mainwindow.ui)

target_compile_features(secure_browser_demo PRIVATE cxx_std_17)
target_include_directories(secure_browser_demo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(secure_browser_demo PRIVATE Qt6::Widgets SecureBrowser::static)
set_target_properties(secure_browser_demo PROPERTIES
    AUTOUIC ON
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/../bin")
