add_executable(nu_tests
    src/main.cpp
    src/test_handles.cpp
    src/test_keyvalues.cpp
    src/test_math.cpp
    src/test_culling.cpp
    src/test_skinning.cpp
    src/test_enemy_anim.cpp
    src/test_finisher.cpp
    src/test_toll_break.cpp
    src/test_snare.cpp
    src/test_swarm.cpp
    src/test_walking_sludge.cpp
    src/test_velmora.cpp
    src/test_footing.cpp
    src/test_camera_feel.cpp
    src/test_cloth.cpp
    src/test_cutscene.cpp
    src/test_den_chains.cpp
    src/test_bridge_chain.cpp
    src/test_time.cpp
    src/test_bindings.cpp
    src/test_tuning.cpp
    src/test_terrain.cpp
    src/test_collision.cpp
    src/test_footholds.cpp
    src/test_body_contact.cpp
    src/test_breakables.cpp
    src/test_navigation.cpp
    src/test_kit.cpp
    src/test_progression.cpp
    src/test_skill_tree.cpp
    src/test_curses.cpp
    src/test_xp_trails.cpp
)

target_link_libraries(nu_tests PRIVATE nu::engine NineUnderLogic doctest::doctest)
# Tests read shipped data files (tuning.json, BALANCE.md) from the source tree.
target_compile_definitions(nu_tests PRIVATE NU_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME nu_tests COMMAND nu_tests)
