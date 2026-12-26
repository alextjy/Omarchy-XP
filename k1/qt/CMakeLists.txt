cmake_minimum_required(VERSION 3.21)
project(k1-widgets LANGUAGES CXX)

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)
add_library(k1_widgets STATIC widgets.cpp)
add_library(K1::Widgets ALIAS k1_widgets)
target_compile_features(k1_widgets PUBLIC cxx_std_17)
target_include_directories(k1_widgets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(k1_widgets PUBLIC Qt6::Widgets)

file(GLOB controls CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../controls/*.png")
qt_add_resources(k1_widgets "k1_controls" PREFIX "/k1" BASE ".." FILES
    ${controls} ../icons/standard/info.png ../icons/standard/warning.png
    ../icons/standard/remove.png ../icons/standard/help.png
    ../fonts/families.json ../fonts/inter.ttf ../fonts/jetbrains_mono.ttf ../fonts/noto_serif.ttf)

if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
    if(BUILD_TESTING)
        find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
        add_executable(k1_widgets_test ../tests/widgets.cpp)
        set_target_properties(k1_widgets_test PROPERTIES AUTOMOC ON)
        target_link_libraries(k1_widgets_test PRIVATE K1::Widgets Qt6::Test)
        add_test(NAME k1_widgets COMMAND k1_widgets_test)
        set_tests_properties(k1_widgets PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
