cmake_minimum_required(VERSION 3.20)
project(WorkshopDownloader VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)

include(CTest)
enable_testing()

add_library(libSteam SHARED IMPORTED)
set_target_properties(libSteam 
    PROPERTIES IMPORTED_LOCATION ${CMAKE_SOURCE_DIR}/steam/redistributable_bin/linux64/libsteam_api.so)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-invalid-offsetof")

add_executable(${PROJECT_NAME} SteamDownloader.cpp)
target_link_libraries(${PROJECT_NAME} PUBLIC libSteam)

set(CPACK_PROJECT_NAME ${PROJECT_NAME})
set(CPACK_PROJECT_VERSION ${PROJECT_VERSION})
include(CPack)
