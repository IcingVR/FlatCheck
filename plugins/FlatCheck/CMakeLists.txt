if(APPLE)
    set(FLATCHECK_FORMATS VST3 AU)
else()
    set(FLATCHECK_FORMATS VST3)
endif()

juce_add_binary_data(FlatCheckData
    HEADER_NAME FlatCheckData.h
    NAMESPACE FlatCheckData
    SOURCES
        Resources/headphones.bin
        Resources/fonts/ZenMaruGothic-Bold.ttf
        Resources/fonts/ZenMaruGothic-Black.ttf
)

# Its own names and codes, so it installs next to Earware.
juce_add_plugin(FlatCheck
    PRODUCT_NAME "FlatCheck"
    COMPANY_NAME "FlatCheck"
    BUNDLE_ID com.flatcheck.plugin
    PLUGIN_MANUFACTURER_CODE Flck
    PLUGIN_CODE Fchk
    FORMATS ${FLATCHECK_FORMATS}
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD OFF
)

file(GLOB FLATCHECK_SOURCES CONFIGURE_DEPENDS Source/*.cpp Source/*.h)
target_sources(FlatCheck PRIVATE ${FLATCHECK_SOURCES})
target_include_directories(FlatCheck PRIVATE Source)

target_compile_definitions(FlatCheck PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    FLATCHECK_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    target_compile_options(FlatCheck PRIVATE /utf-8)
endif()

target_link_libraries(FlatCheck
    PRIVATE
        FlatCheckData
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

if(FLATCHECK_BUILD_TESTS)
    juce_add_console_app(FlatCheckTests PRODUCT_NAME "FlatCheckTests")
    file(GLOB FLATCHECK_TEST_SOURCES CONFIGURE_DEPENDS Tests/*.cpp Tests/*.h)
    target_sources(FlatCheckTests PRIVATE ${FLATCHECK_TEST_SOURCES})
    # Test the very same compiled code that goes into the plugin.
    target_include_directories(FlatCheckTests PRIVATE Source $<TARGET_PROPERTY:FlatCheck,INCLUDE_DIRECTORIES>)
    target_compile_definitions(FlatCheckTests PRIVATE $<TARGET_PROPERTY:FlatCheck,COMPILE_DEFINITIONS>)
    target_compile_definitions(FlatCheckTests PRIVATE FLATCHECK_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/Tests")
    target_link_libraries(FlatCheckTests PRIVATE FlatCheck FlatCheckData)
    if(MSVC)
        target_compile_options(FlatCheckTests PRIVATE /utf-8)
    endif()
endif()