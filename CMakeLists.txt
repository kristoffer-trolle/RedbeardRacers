cmake_minimum_required(VERSION 3.16)
project(RedbeardRacers C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# PC build: SDL2 + OpenGL fixed function. Wii build: see Makefile.wii (devkitPro).
set(SDL2_ROOT "${CMAKE_SOURCE_DIR}/third_party/SDL2-2.30.9/x86_64-w64-mingw32" CACHE PATH "SDL2 mingw dev root")

# the game's sources, shared by the PC and the Android TV build (each adds its renderer and platform layer)
set(BRW_SOURCES
  src/core/arena.c
  src/asset/model.c
  src/asset/arttex.c
  src/asset/signfont.c
  src/render/font.c
  src/platform/jpeg_pc.c
  src/world/world.c
  src/world/worldgen.c
  src/asset/meshbuild.c
  src/asset/shapes.c
  src/asset/skeleton.c
  src/game/car.c
  src/game/heli.c
  src/game/taximode.c
  src/game/kaijudung.c
  src/game/parrot.c
  src/game/jetpack.c src/game/housefire.c
  src/game/nitro.c
  src/game/dragon.c
  src/game/spaceship.c
  src/game/iceplanet.c
  src/game/spacebase.c
  src/game/police.c
  src/game/builds.c
  src/game/lang.c
  src/game/basefence.c
  src/game/boostpad.c
  src/game/bank.c
  src/game/dungeon.c
  src/game/mine.c
  src/game/crusher.c
    src/game/kindergarten.c
  src/game/title.c
  src/game/turret.c
  src/game/designer.c
  src/game/carbuild.c
  src/game/signboard.c
  src/game/blocktext.c
  src/game/paintsign.c
    src/game/party.c
    src/game/dj.c
  src/game/chatter.c
  src/game/speech.c
  src/game/trophies.c
  src/game/raids.c
  src/game/shadow.c
  src/game/brine.c src/game/radiostation.c src/game/burger.c src/game/armor.c src/game/mathclass.c src/game/ambulance.c src/game/army.c src/game/plate.c src/game/toilet.c src/game/gym.c src/game/bossarrow.c src/game/chief.c src/game/mutant.c src/game/goblin.c src/game/race.c src/game/gunn.c src/game/tornado.c src/game/zombie.c src/game/taco.c src/game/fish.c src/game/noob.c src/game/kaiju.c src/game/kaijufoe.c src/game/rescue.c src/game/shopping.c src/game/taxi.c src/game/safe.c
    src/game/statue.c
    src/game/weather.c
    src/game/governor.c src/game/sawcar.c src/game/military.c src/game/outbreak.c
  src/game/volcano.c
  src/game/foley.c
  src/game/giga.c
  src/game/portal.c
  src/game/radio.c
  src/game/save.c
  src/game/traffic.c
  src/game/peds.c
  src/game/atmos.c
  src/game/combat.c
  src/game/keys.c
  src/game/icons.c
  src/game/figsheet.c
  src/game/modelsheet.c
  src/game/worldcheck.c
  src/audio/sound_load.c
  src/audio/voicebank.c
  src/audio/mixer_sdl.c
  src/audio/stream.c
  src/audio/vorbis.c
  src/game/actor.c
  src/game/carvis.c
  src/game/viewer.c
  src/game/drive.c
  src/net/https.c
  src/net/update.c
  src/game/main.c)

# TLS for the game's update (src/net): the part of BearSSL 0.6 it needs (MIT licence, src/vendor/bearssl)
file(GLOB BEARSSL_SOURCES src/vendor/bearssl/*.c)
add_library(bearssl STATIC ${BEARSSL_SOURCES})
target_compile_options(bearssl PRIVATE -O2 -w)
target_include_directories(bearssl PRIVATE src/vendor/bearssl)
set_target_properties(bearssl PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ANDROID)
  # Android TV build (tools/make_android.py: NDK toolchain, then packed into an APK): a NativeActivity library,
  # OpenGL ES 2.0, AAudio; the shared code's few SDL calls come from src/platform/sdl_android.c
  set(GLUE "${ANDROID_NDK}/sources/android/native_app_glue")
  add_library(brw SHARED ${BRW_SOURCES}
    src/rip/rip.c
    src/render/render_gles.c
    src/platform/platform_android.c
    src/platform/sdl_android.c
    "${GLUE}/android_native_app_glue.c")
  target_include_directories(brw PRIVATE src/platform/android src/vendor/bearssl "${GLUE}")
  # (the ripper must give the same bytes as tools/ripper/rip.py: exact floating point)
  set_source_files_properties(src/rip/rip.c PROPERTIES COMPILE_OPTIONS "-fno-fast-math")
  target_compile_options(brw PRIVATE -Wall -Wextra -Wno-unused-parameter -O2 -ffast-math)
  target_link_libraries(brw PRIVATE bearssl android log EGL GLESv2 aaudio m)
  # (the glue's ANativeActivity_onCreate must not be thrown away by the linker)
  target_link_options(brw PRIVATE "-u" "ANativeActivity_onCreate")
  return()
endif()

add_executable(brw ${BRW_SOURCES}
  src/render/render_gl.c
  src/render/gfx_pc.c
  src/game/gfxmenu.c
  src/platform/platform_sdl.c)
target_compile_definitions(brw PRIVATE BRW_GFX) # the graphics menu
target_include_directories(brw PRIVATE "$<$<COMPILE_LANGUAGE:C>:${CMAKE_SOURCE_DIR}/src/vendor/bearssl>")

# the ripper in C (the Android TV build makes its data with it) as a PC tool, to check it against tools/ripper/rip.py
add_executable(brw_rip EXCLUDE_FROM_ALL src/rip/rip.c src/rip/rip_main.c)
target_compile_options(brw_rip PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(brw_rip PRIVATE m)

target_compile_options(brw PRIVATE -Wall -Wextra -Wno-unused-parameter -O2 -ffast-math)
# the local dev build (build-dev, build-test): -DBRW_DEV=ON shows the position readout (X Y Z) on screen - never in other builds
option(BRW_DEV "local dev build: position readout on screen" OFF)
if(BRW_DEV)
  target_compile_definitions(brw PRIVATE BRW_DEV)
endif()
if(WIN32)
  # the Windows icon (win/brw.ico): SDL takes the window's icon from the exe's first icon too
  enable_language(RC)
  target_sources(brw PRIVATE win/brw.rc win/steam.rc src/platform/steam_pc.c)
  target_compile_definitions(brw PRIVATE BRW_STEAM) # our pictures in the player's Steam library
  target_include_directories(brw PRIVATE "$<$<COMPILE_LANGUAGE:C>:${SDL2_ROOT}/include>") # (not for windres: its preprocessor breaks on the spaces in the path)
  target_link_directories(brw PRIVATE "${SDL2_ROOT}/lib")
  # (the compiler's own libraries built in: a PC without it does not have their DLLs - only SDL2.dll goes along)
  target_link_libraries(brw PRIVATE mingw32 SDL2main "${SDL2_ROOT}/lib/libSDL2.dll.a" opengl32 bearssl ws2_32 advapi32 m)
  target_link_options(brw PRIVATE -static)
  add_custom_command(TARGET brw POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${SDL2_ROOT}/bin/SDL2.dll" $<TARGET_FILE_DIR:brw>)
  # "Redbeard Racers.exe" in the project folder (instead of play.bat): starts build-dev/brw.exe (else build/), passes the arguments on
  add_executable(launcher WIN32 win/launcher.c win/brw.rc)
  set_target_properties(launcher PROPERTIES OUTPUT_NAME "Redbeard Racers")
  target_compile_options(launcher PRIVATE -Wall -O2 -Wno-format-truncation)
  add_custom_command(TARGET launcher POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    $<TARGET_FILE:launcher> "${CMAKE_SOURCE_DIR}/Redbeard Racers.exe")
else()
  find_package(SDL2 REQUIRED)
  find_package(OpenGL REQUIRED)
  target_link_libraries(brw PRIVATE SDL2::SDL2 OpenGL::GL bearssl pthread m)
endif()
