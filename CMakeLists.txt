cmake_minimum_required(VERSION 3.21)

project(Vector2 VERSION 0.1.0 LANGUAGES CXX)

find_package(wxWidgets CONFIG QUIET COMPONENTS core base xml)
if(NOT wxWidgets_FOUND)
    find_package(wxWidgets REQUIRED COMPONENTS core base xml)
    include(${wxWidgets_USE_FILE})
endif()

add_library(vector2_document src/Document.cpp)
target_compile_features(vector2_document PUBLIC cxx_std_17)
target_include_directories(vector2_document PUBLIC src)

if(TARGET wx::core AND TARGET wx::base AND TARGET wx::xml)
    target_link_libraries(vector2_document PUBLIC wx::core wx::base wx::xml)
else()
    target_link_libraries(vector2_document PUBLIC ${wxWidgets_LIBRARIES})
endif()

add_executable(vector2 WIN32 src/vecMain.cpp src/Editor.cpp)
target_link_libraries(vector2 PRIVATE vector2_document)

include(CTest)
if(BUILD_TESTING)
    add_executable(vector2_tests tests/DocumentTests.cpp)
    target_link_libraries(vector2_tests PRIVATE vector2_document)
    add_test(NAME vector2_tests COMMAND vector2_tests)
    if(WIN32)
        add_executable(vector2_editor_tests tests/EditorTests.cpp src/Editor.cpp)
        target_link_libraries(vector2_editor_tests PRIVATE vector2_document)
        add_test(NAME vector2_editor_tests COMMAND vector2_editor_tests)
    endif()
endif()
