cmake_minimum_required(VERSION 3.5)

project(TdxTwoStepAttest)

set(CMAKE_PROJECT_TARGET TdxTwoStepAttest)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DPLATFORM_UNIX)

include_directories(
    /usr/include/azguestattestation1
    src/
)

link_directories(
    /usr/lib
    /usr/lib/x86_64-linux-gnu
)

add_executable(${CMAKE_PROJECT_TARGET}
    main.cpp
    src/HttpClient.cpp)

target_link_libraries(${CMAKE_PROJECT_TARGET} azguestattestation)
target_link_libraries(${CMAKE_PROJECT_TARGET} curl)

