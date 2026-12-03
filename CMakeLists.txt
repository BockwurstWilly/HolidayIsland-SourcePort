cmake_minimum_required(VERSION 3.20)
project(holiday_port LANGUAGES CXX)

# Statische C/C++-Laufzeit: das Spiel laeuft ohne Visual-C++-Redistributable (frisches Windows, Phase 9)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# SDL3 liegt unter third_party/ (tools/fetch_deps.ps1 laedt es), nicht im Repo
set(SDL3_ROOT "${CMAKE_SOURCE_DIR}/third_party/SDL3-3.4.20")
if(NOT EXISTS "${SDL3_ROOT}/cmake/SDL3Config.cmake")
  message(FATAL_ERROR "SDL3 fehlt. Bitte tools/fetch_deps.ps1 ausfuehren.")
endif()
find_package(SDL3 REQUIRED CONFIG PATHS "${SDL3_ROOT}/cmake" NO_DEFAULT_PATH)

# Alles ohne Fenster und ohne SDL: Daten, Spielstand, Spiel, Darstellung in den Puffer
add_library(holiday_core STATIC
  src/config.cpp
  src/data/files.cpp src/data/bmp.cpp src/data/dattable.cpp src/data/gamedata.cpp src/data/housedata.cpp
  src/save/mapfile.cpp src/save/savegame.cpp
  src/render/framebuffer.cpp src/render/maprender.cpp src/render/sprite_draw.cpp
  src/ui/font.cpp src/ui/hud.cpp src/ui/baumenue.cpp src/ui/infobox.cpp src/ui/geldmenue.cpp src/ui/uebersicht.cpp src/ui/optionen.cpp src/ui/gebaeude.cpp src/ui/startdialog.cpp src/ui/eingabe.cpp src/ui/dateimenue.cpp src/ui/meldung.cpp src/ui/ende.cpp src/ui/laden.cpp src/ui/sabotage.cpp src/ui/bestenliste.cpp src/ui/info.cpp src/ui/auktion.cpp src/ui/fensterlage.cpp src/ui/kompass.cpp src/ui/pause.cpp src/ui/regler.cpp src/ui/werkzeugmarken.cpp
  src/fixes/fixes.cpp src/game/build.cpp src/game/sim.cpp src/game/sprites.cpp src/game/demolish.cpp src/game/actions.cpp src/game/sabotage.cpp src/game/road.cpp src/game/specials.cpp src/game/terrain.cpp src/game/newisland.cpp src/game/auction.cpp src/game/ai.cpp
  src/audio/audio.cpp src/audio/midi.cpp src/video/cinepak.cpp src/video/avi.cpp src/video/player.cpp src/video/vorspann.cpp src/video/fernseher.cpp src/video/schluss.cpp)
target_include_directories(holiday_core PUBLIC src)

add_executable(holiday_port WIN32 src/main.cpp src/platform/platform_sdl.cpp src/audio/audio_sdl.cpp src/audio/midi_win.cpp)
target_link_libraries(holiday_port PRIVATE holiday_core SDL3::SDL3)
if(WIN32)
  target_link_libraries(holiday_port PRIVATE winmm)
endif()

# Werkzeug ohne Fenster und ohne SDL (Tests, Feldlisten)
add_executable(holiday_tool src/tool_main.cpp)
target_link_libraries(holiday_tool PRIVATE holiday_core)

# Pruefwerkzeug fuer Ton und Film (AVI/Cinepak, WAV, MIDI) ohne Fenster
add_executable(holiday_media src/video/media_tool.cpp src/audio/audio_sdl.cpp src/audio/midi_win.cpp)
target_link_libraries(holiday_media PRIVATE holiday_core SDL3::SDL3)
if(WIN32)
  target_link_libraries(holiday_media PRIVATE winmm)
endif()

if(MSVC)
  foreach(t holiday_core holiday_port holiday_tool holiday_media)
    target_compile_options(${t} PRIVATE /W3 /EHsc)
    target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  endforeach()
endif()

# Ausgabeordner; eine zweite Arbeitskopie des Baus (parallele Sitzungen) setzt -DHOLIDAY_BIN_DIR=<Ordner>
set(HOLIDAY_BIN_DIR "${CMAKE_SOURCE_DIR}/bin" CACHE PATH "Ausgabeordner der Programme")
set_target_properties(holiday_port holiday_tool holiday_media PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${HOLIDAY_BIN_DIR}")
add_custom_command(TARGET holiday_port POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SDL3_ROOT}/lib/x64/SDL3.dll" "${HOLIDAY_BIN_DIR}/SDL3.dll")
