cmake_minimum_required(VERSION 3.24)
project(tarzan_wrapper C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "The game is 32-bit: configure with -A Win32")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Our winmm.dll: goes next to TARZAN.EXE, which imports winmm.dll and so loads it from its own folder. It passes
# winmm on to the system DLL, hooks the exe's imports and is the game's DirectDraw + Direct3D 5.
# No winmm.lib: this DLL is winmm.dll; it takes what it needs from the system's with GetProcAddress.
add_library(winmm SHARED src/main.c src/winmm_fwd.c src/game.c src/texpack.c src/cdaudio.c src/dsound.c src/ddraw.c src/surface.c src/d3d.c
            src/raster.c src/gpu.c src/present.c src/input.c src/log.c src/hook.c src/winmm.def)
set_target_properties(winmm PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/winmm ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/winmm)
target_compile_definitions(winmm PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(winmm PRIVATE /W3 /utf-8 /fp:fast)
target_link_libraries(winmm PRIVATE dxguid psapi d3d11 ole32 windowscodecs)

# Test tool: runs a program on a hidden desktop of its own (tools/run_test.ps1).
add_executable(deskrun ../tools/deskrun.c)
target_compile_definitions(deskrun PRIVATE _CRT_SECURE_NO_WARNINGS)
target_link_libraries(deskrun PRIVATE user32 gdi32)

# The language launcher Tarzan.exe: goes in game\, starts it\TARZAN.EXE or en\TARZAN.EXE.
add_executable(launcher WIN32 ../launcher/launcher.c ../launcher/launcher.manifest)
set_target_properties(launcher PROPERTIES OUTPUT_NAME Tarzan RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/launcher)
target_compile_definitions(launcher PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
target_compile_options(launcher PRIVATE /W3 /utf-8)
target_link_libraries(launcher PRIVATE comctl32 shell32)
