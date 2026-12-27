FetchContent_Declare(Catch2
    URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
    URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
    FIND_PACKAGE_ARGS 3
)
FetchContent_MakeAvailable(Catch2)
if(DEFINED catch2_SOURCE_DIR)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()

add_executable(rti-tests
    test_cli.cpp
    test_evaluation.cpp
    test_forward_model.cpp
    test_node.cpp
    test_reconstructor.cpp
    test_recording.cpp
    test_scene.cpp
    test_study.cpp
    test_tracker.cpp
    test_visualiser.cpp
    test_voxel_grid.cpp
    test_walk.cpp
)
target_link_libraries(rti-tests PRIVATE rti nlohmann_json::nlohmann_json Catch2::Catch2WithMain rti-flags)
target_compile_definitions(rti-tests PRIVATE PROJECT_DIR="${PROJECT_SOURCE_DIR}")

include(Catch)
# ADD_TAGS_AS_LABELS lets 'ctest -LE slow' skip the full accuracy study
catch_discover_tests(rti-tests ADD_TAGS_AS_LABELS)
