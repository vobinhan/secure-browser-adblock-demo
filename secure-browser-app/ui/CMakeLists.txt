qt_add_executable(secure_browser_demo
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui)

target_link_libraries(secure_browser_demo PRIVATE Qt6::Widgets)
target_compile_features(secure_browser_demo PRIVATE cxx_std_20)
set_target_properties(secure_browser_demo PROPERTIES
    AUTOUIC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
