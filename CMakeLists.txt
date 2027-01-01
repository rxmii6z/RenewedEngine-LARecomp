cmake_minimum_required(VERSION 3.25)
project(RenewedEngineLARecomp VERSION 0.3.0 LANGUAGES CXX)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "LARecomp is a 64-bit program: build this as 64-bit")
endif()

# RenewedEngine, a git submodule
set(UPSTREAM ${CMAKE_SOURCE_DIR}/external/RenewedEngine)
set(LARECOMP_SDK "C:/LARecomp/sdk" CACHE PATH "The SDK folder of a LARecomp install (headers only)")
if(NOT EXISTS ${UPSTREAM}/core/CMakeLists.txt)
  message(FATAL_ERROR "RenewedEngine is missing: git submodule update --init")
endif()

add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
# catalog.cpp uses std::sqrt without <cmath>, which only MSVC lets pass
add_compile_options(-include cmath)
add_link_options(-static)

add_subdirectory(${UPSTREAM}/core core)

# the simulation of the petrol engines. Every sample of every car goes through it, so it is built for speed (any 64-bit processor since 2009)
add_library(engine STATIC engine/engine.cpp engine/voice.cpp)
target_include_directories(engine PUBLIC engine)
target_compile_options(engine PRIVATE -O3 -ffast-math -fno-finite-math-only -march=x86-64-v2)
target_link_libraries(engine PUBLIC core)
set_target_properties(engine PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# the cars, with the parts of the garage
add_library(cars STATIC src/parts.cpp src/sheet.cpp)
target_include_directories(cars PUBLIC src)
target_link_libraries(cars PUBLIC engine)
set_target_properties(cars PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)

# the mod
add_library(RenewedEngine SHARED src/main.cpp src/output.cpp src/room.cpp ${UPSTREAM}/windows/audio_xaudio2.cpp)
# RenewedEngine's output asks AudioRender for its sound: here it gets it with the game's reverb (src/output.cpp)
set_source_files_properties(${UPSTREAM}/windows/audio_xaudio2.cpp PROPERTIES COMPILE_DEFINITIONS AudioRender=AudioRenderInRoom)
target_include_directories(RenewedEngine SYSTEM PRIVATE ${LARECOMP_SDK}/include)
target_compile_definitions(RenewedEngine PRIVATE PORT_VERSION="${PROJECT_VERSION}")
target_link_libraries(RenewedEngine PRIVATE cars ole32)
set_target_properties(RenewedEngine PROPERTIES PREFIX "" SUFFIX ".asi" CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)

# loads the mod: LARecomp has no plugin folder, but it imports MFReadWrite.dll, which Windows looks for beside the exe first
add_library(loader SHARED loader/mfreadwrite.cpp loader/mfreadwrite.def)
set_target_properties(loader PROPERTIES PREFIX "" OUTPUT_NAME MFReadWrite CXX_STANDARD 20)

# RenewedEngine's own offline check, on our pack
add_executable(RenewedEngineTest ${UPSTREAM}/tests/offline.cpp)
target_link_libraries(RenewedEngineTest PRIVATE core)
set_target_properties(RenewedEngineTest PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
target_compile_definitions(RenewedEngineTest PRIVATE _CRT_SECURE_NO_WARNINGS)

add_executable(RoomTest tests/room_test.cpp src/room.cpp)
target_include_directories(RoomTest PRIVATE src)
set_target_properties(RoomTest PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)

add_executable(NoGearboxTest tests/no_gearbox_test.cpp)
target_link_libraries(NoGearboxTest PRIVATE core)
set_target_properties(NoGearboxTest PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

foreach(test PartsTest DriveTest)
  string(REGEX REPLACE "Test" "_test.cpp" source ${test})
  string(TOLOWER ${source} source)
  add_executable(${test} tests/${source})
  target_link_libraries(${test} PRIVATE cars)
  set_target_properties(${test} PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
endforeach()

# dist/: what goes beside larecomp.exe
set(DIST ${CMAKE_BINARY_DIR}/dist)
add_custom_target(dist ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory ${DIST}
  COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:RenewedEngine> $<TARGET_FILE:loader> ${CMAKE_SOURCE_DIR}/data/RenewedEngine.ini "${CMAKE_SOURCE_DIR}/data/Play with RenewedEngine.bat" ${DIST}
  COMMAND ${CMAKE_COMMAND} -DUPSTREAM=${UPSTREAM}/data/Realistic -DOWN=${CMAKE_SOURCE_DIR}/data/Realistic -DOUT=${DIST}/RenewedEngine/Realistic -P ${CMAKE_SOURCE_DIR}/tools/make_pack.cmake
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/licenses ${DIST}/RenewedEngine/licenses
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/LICENSE ${DIST}/RenewedEngine/licenses/LICENSE.txt
  DEPENDS RenewedEngine loader VERBATIM)
