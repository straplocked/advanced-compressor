# Headless unit tests. Links the plugin's shared-code static library so tests
# exercise exactly the code that ships in the plugin formats.
add_executable(AdvancedCompressorTests
    TestMain.cpp
    DSPTests.cpp
    ProcessorTests.cpp
    SidechainGraphTests.cpp
    ConformanceTests.cpp
    FeatureTests.cpp
    LatencyTransitionTests.cpp
    AutoReleaseTests.cpp
    TrueRatioTests.cpp
    AutomationTests.cpp
    LoudnessMeterTests.cpp
)

# The shared-code library links JUCE modules privately; borrow its include
# paths and definitions instead of re-adding the module sources here.
target_include_directories(AdvancedCompressorTests PRIVATE
    "${CMAKE_SOURCE_DIR}/source"
    $<TARGET_PROPERTY:AdvancedCompressor,INCLUDE_DIRECTORIES>)
target_compile_definitions(AdvancedCompressorTests PRIVATE
    $<TARGET_PROPERTY:AdvancedCompressor,COMPILE_DEFINITIONS>)

target_link_libraries(AdvancedCompressorTests
    PRIVATE
        AdvancedCompressor
        pfs_test
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

target_compile_definitions(AdvancedCompressorTests PRIVATE JUCE_UNIT_TESTS=1)

add_test(NAME AdvancedCompressorTests COMMAND AdvancedCompressorTests)

# Documentation screenshot host: opens the real editor in a window and runs the
# processor on a synthetic loop. Not a test; used by tools/capture_screenshots.sh.
add_executable(AdvancedCompressorDocShotHost DocShotHost.cpp)
target_include_directories(AdvancedCompressorDocShotHost PRIVATE
    $<TARGET_PROPERTY:AdvancedCompressor,INCLUDE_DIRECTORIES>)
target_compile_definitions(AdvancedCompressorDocShotHost PRIVATE
    $<TARGET_PROPERTY:AdvancedCompressor,COMPILE_DEFINITIONS>)
target_link_libraries(AdvancedCompressorDocShotHost PRIVATE AdvancedCompressor)
