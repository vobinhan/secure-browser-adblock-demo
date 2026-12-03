target_sources(secure_browser_demo PRIVATE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui)

target_link_libraries(secure_browser_demo PRIVATE Qt6::Widgets)
set_target_properties(secure_browser_demo PROPERTIES
    AUTOMOC ON
    AUTOUIC ON)
