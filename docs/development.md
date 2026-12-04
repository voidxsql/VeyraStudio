# Development

## Prerequisites

Veyra Studio requires a C++20 compiler, CMake 3.21+, Ninja, Qt 6.4+ (Core, Gui,
Qml, Quick, Quick Controls 2, Concurrent, Test, SVG, plus the Qt5Compat
GraphicalEffects QML module), and FFmpeg development headers
for libavformat, libavcodec, libavutil, libswscale, and libswresample. Audio
output uses the ALSA runtime library, loaded dynamically, so ALSA development
headers are not required.

Fedora package names vary by release; the usual set is:

```sh
sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config \
    qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qt5compat \
    qt6-qtsvg-devel \
    ffmpeg-free-devel alsa-lib-devel
```

`ffmpeg-devel` from RPM Fusion is equivalent if that repository is enabled.

On Debian/Ubuntu the QML modules are split into separate packages:

```sh
sudo apt install build-essential cmake ninja-build pkg-config \
    qt6-base-dev qt6-declarative-dev libqt6svg6-dev \
    qml6-module-qtqml qml6-module-qtqml-models \
    qml6-module-qtqml-workerscript \
    qml6-module-qtquick qml6-module-qtquick-controls \
    qml6-module-qtquick-dialogs qml6-module-qtquick-layouts \
    qml6-module-qtquick-shapes qml6-module-qtquick-templates \
    qml6-module-qtquick-window \
    qml6-module-qt5compat-graphicaleffects \
    libavformat-dev libavcodec-dev libavutil-dev \
    libswscale-dev libswresample-dev libasound2-dev
```

Qt Quick Dialogs ships with the Qt Quick modules already required by the build.
If `find_package(Qt6 ... QuickControls2)` fails, confirm that the Quick Controls
2 development package is installed.

## Configure, build, run

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/veyra-studio
```

`build/compile_commands.json` is generated for clangd or other language servers.

For a release build, use `-DCMAKE_BUILD_TYPE=Release`. The executable is named
`veyra-studio`.

## Tests

```sh
ctest --test-dir build --output-on-failure
```

Every test suite links the real core library. The FFmpeg tests write their own
WAV, PNG, and MPEG-4 fixtures with the `ffmpeg` command and exercise real
probing, thumbnail, waveform, cache, and playback paths. There are no mocks of
the persistence, decode, or playback layers.

The seventeen suites are:

```text
test_project_settings      test_settings_service
test_project               test_recent_projects_model
test_project_service       test_timeline
test_media_bin_model       test_media_decode
test_media_cache           test_playback
test_ffmpeg_probe          test_application_controller
test_audio_mixer           test_creative
test_captions              test_render
test_export
```

`test_playback` asserts a real decoded frame on a 320 × 180 canvas at Full
quality and drives play, seek, quality changes, paused refresh, and repeated
seeks during playback against a generated timeline.

`test_audio_mixer` renders generated 440 Hz WAVs through the real mixer at
1×, 0.5× and 2× and checks pitch, continuity, clip bounds, and seek resets.

`test_render` builds plans from real timelines and checks bottom-first layer
order, overlay transforms, cross-dissolve midpoints, transition partner timing,
the frame-cache budget, and ripple delete.

`test_export` exports real timelines through FFmpeg and probes the result: a
video with audio, a playhead range, and a composited overlay. It also checks
that an empty timeline is refused.

To run a single suite directly:

```sh
./build/tests/test_project_service
```

Qt Test supports focused runs with `./build/tests/test_project_service testName`
or `-functions` to list test functions.

## Packaging

`install.sh` is the end-user installer. It detects dnf, apt, pacman or zypper,
installs the matching development packages, configures a Release build with
`-DBUILD_TESTING=OFF`, builds it, installs it through CMake's install target,
and refreshes the desktop and icon caches. `--user` keeps the files under
`~/.local`, `--uninstall` removes the known paths, and `--purge` also removes
the user preferences.

`packaging/veyra-studio.spec` is the Fedora/RHEL RPM definition.
`packaging/build-rpm.sh` creates a clean source tarball from the working tree,
runs `rpmbuild`, and prints the resulting RPM paths. Keep the spec `Version`
in sync with `project(VeyraStudio VERSION ...)` in `CMakeLists.txt`; the helper
refuses to build when they differ.

`packaging/build-appimage.sh` builds the release binary, downloads
`linuxdeploy`/`appimagetool` into `.tools/`, deploys Qt, QML and FFmpeg into an
`AppDir`, and writes `dist/VeyraStudio-<version>-<arch>.AppImage`. It caps the
compile job count from the available memory; set `VEYRA_JOBS=2` on a small
machine to force a lower value.
`packaging/build-portable.sh` turns the same `AppDir` into a relocatable
`dist/VeyraStudio-<version>-linux-<arch>.tar.gz` with a launcher script.

`.github/workflows/release.yml` builds the RPM, AppImage and portable bundle on
a tag and publishes them to the GitHub release with a `SHA256SUMS` file.
`.github/workflows/ci.yml` builds and runs the test suite on every push.

`packaging/Containerfile` defines a reusable Fedora 45 build image with every
dependency preinstalled. Building the image once is much faster than starting a
clean container for each artifact:

```sh
podman build -t veyra-builder:fedora45 -f packaging/Containerfile .
podman run --rm -v "$PWD:/src:Z" -w /src veyra-builder:fedora45 \
    ./packaging/build-all.sh
```

## QML linting

If `qmllint` is installed, lint the interface sources before committing:

```sh
qmllint -I src/ui src/ui/Main.qml
```

The theme directory contains a `qmldir` that declares the `Theme` and `I18n`
singletons. Directory imports resolve the panels, dialogs, and components.

## Environment note

If the system lacks `-devel` packages, a local Qt/FFmpeg prefix can be used
without changing the project:

```sh
PKG_CONFIG_SYSROOT_DIR=/path/to/prefix \
CMAKE_PREFIX_PATH=/path/to/prefix/usr \
LIBRARY_PATH=/path/to/prefix/usr/lib64 \
cmake -S . -B build -G Ninja
```

The build-tree executable receives an RPATH to non-system Qt and FFmpeg
libraries, so it can run from the build directory. Installing the application
expects the normal system runtime packages.

## Code conventions

- C++20. The core library is `veyra_core`; the executable is `veyra-studio`.
- Keep QML free of file and model manipulation. Add operations to
  `ApplicationController` (or `Timeline` for editing commands) and return a
  result map with `ok` and `error`.
- Validate all persisted values in the core. UI validation is for feedback, not
  for correctness.
- Preserve unknown JSON keys when adding schema fields, and keep stable IDs
  stable.
- Timeline positions are frames at the project frame rate; source ranges are
  microseconds. Do not mix the two.
- Decode and audio mixing stay off the UI thread. Invalidate in-flight work
  with the playback generation counter when the timeline changes.
- Do not present an interface control as functional until its engine exists.
- Route user-facing colors, spacing, and typography through `Theme.qml`.
- Wrap user-facing strings in `I18n.t("...")` and add the Portuguese entry to
  `src/ui/theme/I18n.qml`. Keep English source strings as the fallback.
- Use `QSaveFile` for project writes and never overwrite a file that failed
  validation.

## Adding a creative effect, transition, preset, theme or language

- **Effect** — add a `makeEffect(...)` entry in
  `src/creative/EffectRegistry.cpp`, implement the pixel path in
  `EffectProcessor.cpp`, and add the id to any dispatch table that selects the
  implementation. Add a translation entry for its display name.
- **Transition** — add the type to `src/creative/TransitionProcessor.cpp`, make
  sure the inspector/library lists include it, and add a translation entry.
- **Preset** — add a `preset(...)` entry in
  `src/creative/CreativePresets.cpp`; looks, text, animation, speed and
  transition presets share the same payload shape.
- **Theme** — add the key to `SettingsService::availableThemes()` and extend the
  accent-family / light-dark selectors in `Theme.qml`. Verify both a light and a
  dark variant with the real UI, especially icon and muted-text contrast.
- **Language** — extend `I18n.qml` with the new dictionary and add the code to
  `SettingsService::availableLanguages()` and the first-run/preferences
  selectors.

## Drag-and-drop payloads

Library cards start a drag with `Drag.Automatic` and an invisible proxy item;
the proxy's `Drag.active` is bound to the card mouse area's `drag.active`, and
the card mouse area sets `preventStealing: true` so a parent `GridView` does not
take the gesture. Payloads are plain text with a prefix:

```text
veyra-asset:<assetId>
veyra-effect:<effectId>
veyra-transition:<type>|<in|out>
veyra-text:<json>
veyra-template:<presetId>
```

`TimelinePanel` handles them in its lane and clip `DropArea`s. Keep the clip
target above the move/trim handlers and accept only prefixes the panel knows.

## Adding a media format

1. Add the suffix to the appropriate list in `src/core/MediaAsset.cpp`.
2. If the format needs different FFmpeg handling, extend `FFmpegProbe.cpp` and
   `MediaDecode.cpp`.
3. Add a fixture or a generated sample to `tests/test_ffmpeg_probe.cpp` and,
   where decoding is involved, `tests/test_media_decode.cpp`.
4. Add the suffix to the import dialog filters in `src/ui/Main.qml`.

## Troubleshooting

- **`Could not load the Qt platform plugin "wayland"`** — run inside a Wayland
  session or set a valid `QT_QPA_PLATFORM` for testing.
- **Missing media in the bin** — the source moved or was deleted. The reference
  remains in the project and is flagged in the media bin and inspector; use
  “Relink source…” to point the asset at the new file without losing its clips.
- **No audio during playback** — check the preview's audio warning. ALSA is
  loaded at runtime; confirm `libasound.so.2` exists and a default PCM device is
  configured. Video playback continues without audio.
- **Preview looks soft** — the default preview quality is Half. Switch to Full
  in the preview toolbar; this costs more CPU.
- **Probe error on import** — read the inspector's media info. The container may
  be unsupported or corrupt; the item is retained so the project is not altered
  silently.
- **Project will not open** — the error dialog reports the failing validation
  step. The previously open project stays loaded.
