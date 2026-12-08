cmake_minimum_required(VERSION 3.16)
project(dokoro LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

#------------------------------------------------------------------------------
# Third-party dependencies (fetched at configure time).
#------------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(
    cpp-httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.11.0
)
FetchContent_MakeAvailable(cpp-httplib)

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.2
)
FetchContent_MakeAvailable(nlohmann_json)

#------------------------------------------------------------------------------
# System dependencies.
#------------------------------------------------------------------------------
find_package(OpenCV REQUIRED COMPONENTS core imgproc dnn videoio)

find_library(LGPIO_LIBRARY NAMES lgpio)
if(LGPIO_LIBRARY)
    message(STATUS "Found liblgpio: ${LGPIO_LIBRARY}")
    target_compile_definitions(dokoro PRIVATE HAVE_LGPIO=1)
else()
    message(STATUS "liblgpio not found; servo code compiles to a stub "
                   "(install liblgpio-dev on the Pi for real PWM)")
endif()

find_package(Threads REQUIRED)

#------------------------------------------------------------------------------
# Executable.
#------------------------------------------------------------------------------
add_executable(dokoro
    src/main.cpp
    src/card.cpp
    src/config.cpp
    src/hw_controller.cpp
    src/vision.cpp
    src/doko_rules.cpp
    src/web_server.cpp
)

target_include_directories(dokoro PRIVATE include)

target_link_libraries(dokoro PRIVATE
    httplib
    nlohmann_json::nlohmann_json
    ${OpenCV_LIBS}
    Threads::Threads
)

if(LGPIO_LIBRARY)
    target_link_libraries(dokoro PRIVATE ${LGPIO_LIBRARY})
endif()

# Install rules.
install(TARGETS dokoro RUNTIME DESTINATION bin)
install(DIRECTORY web/ DESTINATION share/dokoro/web)
