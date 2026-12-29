cmake_minimum_required(VERSION 3.20)
project(dtbe_pc C CXX ASM)

set(DECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../dtbe_decomp")
set(PATCHED_ROOT "${CMAKE_CURRENT_BINARY_DIR}/patched")
set(GEN_DATA_ASM "${CMAKE_CURRENT_BINARY_DIR}/generated/pc_game_data.S")

# Patch the source files that have small inline MIPS asm or stage symbol collisions
execute_process(
    COMMAND python "${CMAKE_CURRENT_SOURCE_DIR}/tools/prep_sources.py" "${DECOMP_ROOT}" "${PATCHED_ROOT}"
    RESULT_VARIABLE PREP_RES
)
if(NOT PREP_RES EQUAL 0)
    message(FATAL_ERROR "prep_sources.py failed")
endif()

# Extract unsplit .data / .bss tables from dtbe_decomp/asm/jp/main/data/
execute_process(
    COMMAND python "${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_game_data.py" "${DECOMP_ROOT}" "${GEN_DATA_ASM}"
    RESULT_VARIABLE GEN_RES
)
if(NOT GEN_RES EQUAL 0)
    message(FATAL_ERROR "gen_game_data.py failed")
endif()

# Collect all game sources from dtbe_decomp/src
file(GLOB_RECURSE ALL_GAME_C "${DECOMP_ROOT}/src/*.c")
file(GLOB_RECURSE ALL_GAME_CXX "${DECOMP_ROOT}/src/*.cpp")

# Files replaced by PC overrides or patched copies
set(REPLACED_REL
    "src/engine/cd/read.c"
    "src/engine/cd/file_load.c"
    "src/engine/gfx/camera.c"
    "src/engine/gfx/lights.c"
    "src/engine/system/main.c"
    "src/engine/system/memory.c"
    "src/engine/system/thread.c"
    "src/engine/system/ram_heap.c"
    "src/engine/system/break_stub.c"
    "src/engine/task/task.c"
    "src/engine/task/entity.c"
    "src/engine/game/character.cpp"
    "src/engine/game/game_state.cpp"
    "src/engine/game/sequencer.c"
    "src/movie/movie.cpp"
    "src/title/chara_select.cpp"
    "src/title/main_menu.c"
    "src/title/guide.cpp"
    "src/title/title_logo.cpp"
    "src/title/memory_card.cpp"
    "src/battle/battle_scene.c"
    "src/battle/cpu_input.c"
    "src/battle/fighter.c"
    "src/battle/game_0f.c"
    "src/battle/game_main.c"
    "src/battle/hud.c"
    "src/battle/side_hud.c"
    "src/battle/stages/st01/st01.cpp"
    "src/battle/stages/st02/st02.c"
    "src/battle/stages/st03/st03.c"
    "src/battle/stages/st04/st04.c"
    "src/battle/stages/st06/st06.c"
    "src/battle/stages/st09/st09.c"
)

set(GAME_SOURCES "")
foreach(f ${ALL_GAME_C} ${ALL_GAME_CXX})
    file(RELATIVE_PATH rel "${DECOMP_ROOT}" "${f}")
    list(FIND REPLACED_REL "${rel}" idx)
    if(idx EQUAL -1)
        list(APPEND GAME_SOURCES "${f}")
    endif()
endforeach()

# Add patched copies
list(APPEND GAME_SOURCES
    "${PATCHED_ROOT}/src/engine/cd/file_load.c"
    "${PATCHED_ROOT}/src/engine/gfx/camera.c"
    "${PATCHED_ROOT}/src/engine/gfx/lights.c"
    "${PATCHED_ROOT}/src/engine/system/main.c"
    "${PATCHED_ROOT}/src/engine/system/memory.c"
    "${PATCHED_ROOT}/src/engine/task/entity.c"
    "${PATCHED_ROOT}/src/engine/game/character.cpp"
    "${PATCHED_ROOT}/src/engine/game/game_state.cpp"
    "${PATCHED_ROOT}/src/engine/game/sequencer.c"
    "${PATCHED_ROOT}/src/movie/movie.cpp"
    "${PATCHED_ROOT}/src/title/chara_select.cpp"
    "${PATCHED_ROOT}/src/title/main_menu.c"
    "${PATCHED_ROOT}/src/title/guide.cpp"
    "${PATCHED_ROOT}/src/title/title_logo.cpp"
    "${PATCHED_ROOT}/src/title/memory_card.cpp"
    "${PATCHED_ROOT}/src/battle/battle_scene.c"
    "${PATCHED_ROOT}/src/battle/cpu_input.c"
    "${PATCHED_ROOT}/src/battle/fighter.c"
    "${PATCHED_ROOT}/src/battle/game_0f.c"
    "${PATCHED_ROOT}/src/battle/game_main.c"
    "${PATCHED_ROOT}/src/battle/hud.c"
    "${PATCHED_ROOT}/src/battle/side_hud.c"
    "${PATCHED_ROOT}/src/battle/stages/st01/st01.cpp"
    "${PATCHED_ROOT}/src/battle/stages/st02/st02.c"
    "${PATCHED_ROOT}/src/battle/stages/st03/st03.c"
    "${PATCHED_ROOT}/src/battle/stages/st04/st04.c"
    "${PATCHED_ROOT}/src/battle/stages/st06/st06.c"
    "${PATCHED_ROOT}/src/battle/stages/st09/st09.c"
)

# Add PC platform & stub sources
set(PC_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_platform.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_globals.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_gte.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_thread.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_task.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_cdfs.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_video.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_tmd.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_audio.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_memcard.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_mods.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_skullgreymon.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_psyq_stubs.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_cxx_bridges.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_main_menu_bridge.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_ctor_trampolines.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/pc_aliases.S"
    "${GEN_DATA_ASM}"
)

add_executable(dtbe ${GAME_SOURCES} ${PC_SOURCES})
set_target_properties(dtbe PROPERTIES OUTPUT_NAME "DigimonRumbleArena")

target_include_directories(dtbe BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${PATCHED_ROOT}/inc"
    "${DECOMP_ROOT}/include"
)

# Search PsyQ headers AFTER system headers (MinGW stdio/string/sys/types)
target_compile_options(dtbe PRIVATE
    "SHELL:-idirafter \"${DECOMP_ROOT}/external/psyq_headers/psyq_lib47/include\""
    "SHELL:-idirafter \"${DECOMP_ROOT}/external/psyq_headers/mw_lib43/include\""
    -DVERSION_US=1
    -DPLATFORM_PC=1
    -fsigned-char
    -g
    -Wno-everything
)

target_compile_options(dtbe PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-std=gnu99 -fgnu89-inline>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti -fno-exceptions -fpermissive>
)

target_link_options(dtbe PRIVATE -static -Wl,--no-dynamicbase -Wl,--image-base,0x00400000 -Wl,--error-limit=0)
target_link_libraries(dtbe PRIVATE gdi32 user32 winmm)

# Launcher: prepares assets/us and disks/us from the user's .cue/.bin, toggles mods/mods.ini and starts the game
add_executable(launcher WIN32
    "${CMAKE_CURRENT_SOURCE_DIR}/launcher/launcher.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/launcher/extract.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/launcher/inflate.c"
)
set_target_properties(launcher PROPERTIES OUTPUT_NAME "DigimonRumbleArenaLauncher")
target_compile_options(launcher PRIVATE -O2 -municode)
target_link_options(launcher PRIVATE -static -municode -mwindows)
target_link_libraries(launcher PRIVATE comctl32 comdlg32 shell32 user32 gdi32)

# dist/: what to share (no game files): both exes, mods/ and LEEME.txt
set(DIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dist")
add_custom_target(dist ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DIST_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:dtbe> $<TARGET_FILE:launcher> "${DIST_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/mods/skullgreymon/chara" "${DIST_DIR}/mods/skullgreymon/chara"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/mods/skullgreymon/effect" "${DIST_DIR}/mods/skullgreymon/effect"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/mods/skullgreymon/system" "${DIST_DIR}/mods/skullgreymon/system"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/mods/skullgreymon/title" "${DIST_DIR}/mods/skullgreymon/title"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LEEME.txt" "${DIST_DIR}"
    DEPENDS dtbe launcher
    VERBATIM
)
