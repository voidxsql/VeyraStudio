# ---------------------------------------------------------------------------
# Tests exercise the real core: documents, persistence, models, settings, and
# FFmpeg metadata probing. They run headless and touch only temporary files.
# ---------------------------------------------------------------------------
function(veyra_add_test target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE veyra_core Qt6::Test)
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 60
    )
endfunction()

veyra_add_test(test_project_settings test_project_settings.cpp)
veyra_add_test(test_project test_project.cpp)
veyra_add_test(test_project_service test_project_service.cpp)
veyra_add_test(test_media_bin_model test_media_bin_model.cpp)
veyra_add_test(test_settings_service test_settings_service.cpp)
veyra_add_test(test_recent_projects_model test_recent_projects_model.cpp)
veyra_add_test(test_timeline test_timeline.cpp)
veyra_add_test(test_audio_mixer test_audio_mixer.cpp)
veyra_add_test(test_captions test_captions.cpp)
veyra_add_test(test_media_decode test_media_decode.cpp)
veyra_add_test(test_media_cache test_media_cache.cpp)
veyra_add_test(test_playback test_playback.cpp)
veyra_add_test(test_ffmpeg_probe test_ffmpeg_probe.cpp)
veyra_add_test(test_creative test_creative.cpp)
veyra_add_test(test_render test_render.cpp)
veyra_add_test(test_export test_export.cpp)

add_executable(test_application_controller test_application_controller.cpp)
target_link_libraries(test_application_controller PRIVATE veyra_appcore Qt6::Test)
add_test(NAME test_application_controller COMMAND test_application_controller)
set_tests_properties(test_application_controller PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 60
)

# The probe test links FFmpeg directly as well, so the static core library's
# private dependency is explicit at the final link step.
target_link_libraries(test_ffmpeg_probe PRIVATE PkgConfig::FFMPEG)
