# app: start-up wiring, the UI loop and the executable.
app_module(app SOURCES Settings.cpp Bootstrap.cpp Document.cpp DevConsole.cpp EngineHost.cpp GuiHost.cpp
                      ModelParamSource.cpp SampleHost.cpp SettingsValues.cpp SurfaceHost.cpp UiRouter.cpp UiSync.cpp
                      MidiHost.cpp AudioBeatSync.cpp ExtAudioHost.cpp UtilitySync.cpp PluginHost.cpp PluginPresets.cpp FxPresetSource.cpp
                      ControllerHost.cpp ControllerProfiles.cpp
                      PowerHost.cpp TouchCalibrate.cpp SampleVolumes.cpp
                      views/FrameArea.cpp views/SystemArea.cpp views/TrackArea.cpp views/system/Controllers.cpp
                      views/frame/ProjectViews.cpp views/frame/RenderViews.cpp
                      views/frame/XfaderViews.cpp
                      views/track/Shared.cpp views/track/Sequence.cpp views/track/Effects.cpp views/track/FxKeys.cpp
                      views/track/Browse.cpp views/track/Motion.cpp views/track/Slices.cpp views/track/Lfo.cpp
                      views/track/TrackMisc.cpp views/track/Sampling.cpp views/track/Plugins.cpp
                      views/track/PluginPage.cpp views/track/PluginFx.cpp
           DEPS deck::platform deck::bootmenu deck::runtime app::services app::edit app::params app::domain app::surface app::gui app::engine
                app::midi app::sync app::audio app::plugin)
# The release version (project() in the top CMakeLists.txt): UTILITY › INFORMATION › Version No. and the start-up log.
target_compile_definitions(app_app PRIVATE APP_VERSION="${PROJECT_VERSION}")
add_executable(freesp16 Main.cpp)
target_link_libraries(freesp16 PRIVATE app::app app::plugin)

# The app-info ELF note (.note.appinfo): the name, version and 128 x 128 icon (resources/icons/app-icon.png) the boot
# menu shows without running the program (the boot menu's docs/apps.md). deck_app_info(): deck's cmake/DeckApp.cmake.
deck_app_info(freesp16 NAME freesp16 VERSION ${PROJECT_VERSION} ID org.freesp16.app
              ICON ${PROJECT_SOURCE_DIR}/resources/icons/app-icon.png)
app_target_defaults(freesp16)
deck_deliverable(freesp16)
