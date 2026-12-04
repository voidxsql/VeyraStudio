cmake_minimum_required(VERSION 3.21)

project(VeyraStudio VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Concurrent Test Svg)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
    libswscale
    libswresample
)

qt_standard_project_setup()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Core library: project document, models, services, FFmpeg probing.
# ---------------------------------------------------------------------------
set(VEYRA_CORE_SOURCES
    src/core/MediaAsset.cpp
    src/core/Project.cpp
    src/core/ProjectSettings.cpp
    src/creative/BeatAnalyzer.cpp
    src/creative/CreativePresets.cpp
    src/creative/CreativeTypes.cpp
    src/creative/EffectProcessor.cpp
    src/creative/EffectRegistry.cpp
    src/creative/TextRenderer.cpp
    src/creative/TransitionProcessor.cpp
    src/infrastructure/ffmpeg/FFmpegProbe.cpp
    src/infrastructure/ffmpeg/MediaDecode.cpp
    src/render/CreativeEvaluator.cpp
    src/render/FrameDecoder.cpp
    src/render/RenderPlan.cpp
    src/render/TimelineRenderer.cpp
    src/models/MediaBinModel.cpp
    src/models/MediaFilterModel.cpp
    src/models/RecentProjectsModel.cpp
    src/models/TimelineModel.cpp
    src/services/AudioMixer.cpp
    src/services/MediaCacheService.cpp
    src/services/PlaybackEngine.cpp
    src/services/MediaProbeService.cpp
    src/services/ExportService.cpp
    src/services/CaptionService.cpp
    src/services/ProjectService.cpp
    src/services/SettingsService.cpp
)

set(VEYRA_CORE_HEADERS
    src/core/MediaAsset.h
    src/core/Project.h
    src/core/ProjectSettings.h
    src/core/Version.h
    src/creative/BeatAnalyzer.h
    src/creative/CreativePresets.h
    src/creative/CreativeTypes.h
    src/creative/EffectProcessor.h
    src/creative/EffectRegistry.h
    src/creative/TextRenderer.h
    src/creative/TransitionProcessor.h
    src/infrastructure/ffmpeg/FFmpegProbe.h
    src/infrastructure/ffmpeg/MediaDecode.h
    src/render/CreativeEvaluator.h
    src/render/FrameDecoder.h
    src/render/RenderPlan.h
    src/render/TimelineRenderer.h
    src/models/MediaBinModel.h
    src/models/MediaFilterModel.h
    src/models/RecentProjectsModel.h
    src/models/TimelineModel.h
    src/services/AudioMixer.h
    src/services/MediaCacheService.h
    src/services/PlaybackEngine.h
    src/services/MediaProbeService.h
    src/services/ExportService.h
    src/services/CaptionService.h
    src/services/ProjectService.h
    src/services/SettingsService.h
)

add_library(veyra_core STATIC ${VEYRA_CORE_SOURCES} ${VEYRA_CORE_HEADERS})
target_include_directories(veyra_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(veyra_core
    PUBLIC Qt6::Core Qt6::Gui Qt6::Concurrent
    PRIVATE PkgConfig::FFMPEG
)
set_target_properties(veyra_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# Application facade shared by the executable and the controller tests.
# ---------------------------------------------------------------------------
set(VEYRA_APPCORE_SOURCES
    src/app/ApplicationController.cpp
)

set(VEYRA_APPCORE_HEADERS
    src/app/ApplicationController.h
)

add_library(veyra_appcore STATIC ${VEYRA_APPCORE_SOURCES} ${VEYRA_APPCORE_HEADERS})
target_include_directories(veyra_appcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(veyra_appcore PUBLIC veyra_core Qt6::Core Qt6::Gui)
set_target_properties(veyra_appcore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
set(VEYRA_APP_SOURCES
    src/main.cpp
    src/app/ApplicationContext.cpp
)

set(VEYRA_APP_HEADERS
    src/app/ApplicationContext.h
    src/app/PreviewImageProvider.h
)

set(VEYRA_QML_FILES
    src/ui/Main.qml
    src/ui/PreviewFullscreen.qml
    src/ui/theme/Theme.qml
    src/ui/theme/I18n.qml
    src/ui/theme/qmldir
    src/ui/components/Icon.qml
    src/ui/components/AppLogo.qml
    src/ui/components/VButton.qml
    src/ui/components/VIconButton.qml
    src/ui/components/VTextField.qml
    src/ui/components/VComboBox.qml
    src/ui/components/VSwitch.qml
    src/ui/components/VSlider.qml
    src/ui/components/VScrollBar.qml
    src/ui/components/PanelHeader.qml
    src/ui/components/SectionLabel.qml
    src/ui/components/EmptyState.qml
    src/ui/components/MetaRow.qml
    src/ui/components/Badge.qml
    src/ui/components/SearchField.qml
    src/ui/components/Toast.qml
    src/ui/components/VMenu.qml
    src/ui/components/VMenuItem.qml
    src/ui/components/VMenuSeparator.qml
    src/ui/components/DialogHeader.qml
    src/ui/components/FormLabel.qml
    src/ui/components/FormError.qml
    src/ui/panels/TopBar.qml
    src/ui/panels/LibraryPanel.qml
    src/ui/panels/MediaPanel.qml
    src/ui/panels/PreviewPanel.qml
    src/ui/panels/InspectorPanel.qml
    src/ui/panels/TimelinePanel.qml
    src/ui/panels/StatusBar.qml
    src/ui/dialogs/NewProjectDialog.qml
    src/ui/dialogs/ProjectSettingsDialog.qml
    src/ui/dialogs/PreferencesDialog.qml
    src/ui/dialogs/LanguageDialog.qml
    src/ui/dialogs/AboutDialog.qml
    src/ui/dialogs/UnsavedChangesDialog.qml
    src/ui/dialogs/ErrorDialog.qml
    src/ui/dialogs/ExportDialog.qml
    src/ui/dialogs/MusicDialog.qml
    src/ui/dialogs/CaptionsDialog.qml
)

set(VEYRA_ASSETS
    resources/icons/veyra-studio.svg
    resources/icons/veyra-mark.svg
    resources/icons/media.svg
    resources/icons/video.svg
    resources/icons/audio.svg
    resources/icons/image.svg
    resources/icons/import.svg
    resources/icons/new.svg
    resources/icons/open.svg
    resources/icons/save.svg
    resources/icons/settings.svg
    resources/icons/menu.svg
    resources/icons/search.svg
    resources/icons/close.svg
    resources/icons/plus.svg
    resources/icons/minus.svg
    resources/icons/trash.svg
    resources/icons/folder.svg
    resources/icons/reveal.svg
    resources/icons/export.svg
    resources/icons/ripple-delete.svg
    resources/icons/info.svg
    resources/icons/warning.svg
    resources/icons/check.svg
    resources/icons/sparkles.svg
    resources/icons/chevron-down.svg
    resources/icons/chevron-right.svg
    resources/icons/clock.svg
    resources/icons/layers.svg
    resources/icons/volume.svg
    resources/icons/play.svg
    resources/icons/pause.svg
    resources/icons/stop.svg
    resources/icons/undo.svg
    resources/icons/redo.svg
    resources/icons/scissors.svg
    resources/icons/copy.svg
    resources/icons/eye.svg
    resources/icons/eye-off.svg
    resources/icons/lock.svg
    resources/icons/unlock.svg
    resources/icons/mute.svg
    resources/icons/timeline.svg
    resources/icons/sliders.svg
    resources/icons/palette.svg
    resources/icons/density.svg
    resources/icons/project.svg
    resources/icons/alert.svg
    resources/icons/camera.svg
    resources/icons/file.svg
    resources/icons/text.svg
    resources/icons/transitions.svg
    resources/icons/effects.svg
    resources/icons/filters.svg
    resources/icons/templates.svg
    resources/icons/fullscreen.svg
    resources/icons/skip-back.svg
    resources/icons/skip-forward.svg
    resources/icons/fit.svg
    resources/icons/safe-area.svg
    resources/icons/magnet.svg
    resources/icons/library.svg
    resources/fonts/Inter-Regular.ttf
    resources/fonts/Inter-Medium.ttf
    resources/fonts/Inter-SemiBold.ttf
    resources/fonts/Inter-Bold.ttf
    resources/fonts/JetBrainsMono-Regular.ttf
)

qt_add_executable(veyra-studio
    ${VEYRA_APP_SOURCES}
    ${VEYRA_APP_HEADERS}
)

target_link_libraries(veyra-studio
    PRIVATE
        veyra_appcore
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        # The interface renders its icons with Qt's SVG image plugin. Linking
        # QtSvg makes the dependency explicit so deployment tools (linuxdeploy,
        # rpm) include the plugin instead of leaving every icon blank.
        Qt6::Svg
)

# QML source tree is embedded under qrc:/ui/... and assets under qrc:/...
qt_add_resources(veyra-studio "veyra_qml"
    PREFIX "/"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src"
    FILES ${VEYRA_QML_FILES}
)
qt_add_resources(veyra-studio "veyra_assets"
    PREFIX "/"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    FILES ${VEYRA_ASSETS}
)

set_target_properties(veyra-studio PROPERTIES
    OUTPUT_NAME "veyra-studio"
    WIN32_EXECUTABLE FALSE
    MACOSX_BUNDLE FALSE
)

# ---------------------------------------------------------------------------
# Installation (Fedora / freedesktop)
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS veyra-studio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/com.veyra.Studio.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/com.veyra.Studio.metainfo.xml
        DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES resources/icons/veyra-studio.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME com.veyra.Studio.svg)
install(FILES LICENSE
              LICENSE-COMMERCIAL.md
              TRADEMARK.md
              resources/fonts/OFL-Inter.txt
              resources/fonts/OFL-JetBrainsMono.txt
        DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/veyra-studio)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
