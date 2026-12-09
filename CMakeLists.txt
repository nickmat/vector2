cmake_minimum_required(VERSION 3.21)

project(Vector2 VERSION 0.1.0 LANGUAGES CXX)

find_package(wxWidgets CONFIG QUIET COMPONENTS core base)
if(NOT wxWidgets_FOUND)
    find_package(wxWidgets REQUIRED COMPONENTS core base)
    include(${wxWidgets_USE_FILE})
endif()

add_executable(vector2 WIN32 src/vecMain.cpp)
target_compile_features(vector2 PRIVATE cxx_std_17)

if(TARGET wx::core AND TARGET wx::base)
    target_link_libraries(vector2 PRIVATE wx::core wx::base)
else()
    target_link_libraries(vector2 PRIVATE ${wxWidgets_LIBRARIES})
endif()
