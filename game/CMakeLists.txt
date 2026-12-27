# Game logic with no GPU / window dependency, shared with nu_tests.
add_library(NineUnderLogic STATIC
    src/body_contact.cpp
    src/breakables.cpp
    src/bridge_chain.cpp
    src/camera_feel.cpp
    src/cloth_sim.cpp
    src/cutscene.cpp
    src/den_chains.cpp
    src/encounter.cpp
    src/enemy_clips.cpp
    src/finisher.cpp
    src/input_actions.cpp
    src/kit_math.cpp
    src/level_ground.cpp
    src/map_data.cpp
    src/navigation.cpp
    src/player_footing.cpp
    src/progression.cpp
    src/prop_shapes.cpp
    src/skill_tree.cpp
    src/swarm.cpp
    src/nest_holes.cpp
    src/terrain.cpp
    src/tuning.cpp
    src/curses.cpp
    src/velmora.cpp
    src/walking_sludge.cpp
    src/xp_trails.cpp
)
target_include_directories(NineUnderLogic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(NineUnderLogic PUBLIC nu::engine nlohmann_json::nlohmann_json)
if(MSVC)
    target_compile_options(NineUnderLogic PRIVATE /W4)
endif()

add_executable(NineUnder
    src/main.cpp
    src/game_app.cpp
    src/game_abilities.cpp
    src/game_bodies.cpp
    src/game_breakables.cpp
    src/game_combat.cpp
    src/game_cutscene.cpp
    src/game_death.cpp
    src/game_editor.cpp
    src/game_enemies.cpp
    src/game_enemy_ai.cpp
    src/game_scavenger.cpp
    src/game_wardens.cpp
    src/game_swarm.cpp
    src/game_velmora.cpp
    src/game_walking_sludge.cpp
    src/game_snare.cpp
    src/game_snare_fx.cpp
    src/game_finisher.cpp
    src/game_toll_break.cpp
    src/game_menus.cpp
    src/game_render.cpp
    src/game_skills.cpp
    src/game_curses.cpp
    src/game_xp.cpp
    src/game_curse_fx.cpp
    src/game_curse_screen.cpp
    src/arena_dressing.cpp
    src/arena_fx.cpp
    src/arena_greybox.cpp
    src/vale.cpp
    src/comb.cpp
    src/game_comb.cpp
    src/arena_terrain.cpp
    src/env_art.cpp
    src/mesh_builder.cpp
    src/props.cpp
    src/ambient_fx.cpp
    src/barrier_fx.cpp
    src/steel_fx.cpp
    src/body_fire.cpp
    src/sludge_fx.cpp
    src/hive_fx.cpp
    src/sludge_rig.cpp
    src/velmora_rig.cpp
    src/bile_fx.cpp
    src/ink_fx.cpp
    src/impact_fx.cpp
    src/fissures.cpp
    src/ability_fx.cpp
    src/game_journey.cpp
    src/game_encounter.cpp
    src/game_probe.cpp
    src/game_audio.cpp
    src/game_player.cpp
    src/clip_file.cpp
    src/player_animator.cpp
    src/enemy_animator.cpp
    src/sound_bank.cpp
    src/settings_io.cpp
    src/ui/theme.cpp
    src/ui/hud.cpp
    src/ui/menus.cpp
    src/ui/curse_art.cpp
)

target_include_directories(NineUnder PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(NineUnder PRIVATE nu::engine NineUnderLogic)

# Non-release builds read/write authored data (e.g. the map editor's arena JSON) in the
# source tree, so edits survive the POST_BUILD staging copy that overwrites data/.
target_compile_definitions(NineUnder PRIVATE
    NU_GAME_ASSET_SOURCE_DIR="${NU_ASSET_SOURCE_DIR}"
    NU_GAME_EDIT_SOURCE_ASSETS=$<IF:$<CONFIG:Release>,0,1>
)

if(MSVC)
    target_compile_options(NineUnder PRIVATE /W4)
endif()

set_target_properties(NineUnder PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:NineUnder>"
    OUTPUT_NAME "NineUnder"
)

nu_stage_runtime_data(NineUnder)

# Re-stage shaders on every build so shader-only edits reach the exe dir (and hot reload).
add_custom_target(NineUnderStageShaders ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${NU_SHADER_SOURCE_DIR} $<TARGET_FILE_DIR:NineUnder>/shaders
    COMMENT "Staging shaders for NineUnder"
)
add_dependencies(NineUnderStageShaders NineUnder)

# Same for sounds: dropping a file into assets/audio reaches data/audio on the next build.
add_custom_target(NineUnderStageAudio ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${NU_ASSET_SOURCE_DIR}/audio $<TARGET_FILE_DIR:NineUnder>/data/audio
    COMMENT "Staging audio for NineUnder"
)
add_dependencies(NineUnderStageAudio NineUnder)

# And for the models and arena textures (rebuilt by the scripts in assets/source).
add_custom_target(NineUnderStageEnvArt ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${NU_ASSET_SOURCE_DIR}/models $<TARGET_FILE_DIR:NineUnder>/data/models
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${NU_ASSET_SOURCE_DIR}/textures/env $<TARGET_FILE_DIR:NineUnder>/data/textures/env
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${NU_ASSET_SOURCE_DIR}/maps/arena_ii.json ${NU_ASSET_SOURCE_DIR}/maps/arena_ii.ground
            ${NU_ASSET_SOURCE_DIR}/maps/arena_ii.air $<TARGET_FILE_DIR:NineUnder>/data/maps
    COMMENT "Staging models and arena art for NineUnder"
)
add_dependencies(NineUnderStageEnvArt NineUnder)
if(TARGET nu_shaders)
    add_dependencies(NineUnder nu_shaders)
endif()
