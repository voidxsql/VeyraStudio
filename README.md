# Veyra Studio

Veyra Studio is a native video editor for Linux, built with C++20, Qt 6, and
FFmpeg. It is designed for Fedora and Wayland and targets modest hardware: a
four-core CPU, integrated graphics, and 8 GB of RAM.

This repository contains the **editing and export release**: the foundation,
real playback, a multitrack timeline, clip editing, audio, command-based
undo/redo, a shared plan-based render core, real FFmpeg export, and a
Concat-inspired creation workspace with a creative library, nine themes, and
Portuguese (Brazil) / English interface languages. Media is decoded by FFmpeg;
nothing is simulated.

## What works

- **Native desktop application** — Qt Quick/QML over a C++20 core, no Electron,
  no web runtime, and no fake controls.
- **Project documents** — create, open, save, and save-as with a versioned JSON
  format (v3). Files are written atomically with `QSaveFile`, validated before
  they replace the open project, and named with stable UUIDs. Older v1/v2
  documents migrate on open.
- **Canvas settings** — resolution, frame rate, and audio sample rate with
  validation, aspect-ratio labels, and a default 1080 × 1920 portrait canvas at
  30 fps and 48 kHz.
- **Library** — a Concat-inspired creation rail with Media, Text, Transitions,
  Effects, Filters and Templates. Media is a thumbnail card grid with category
  filters, drag-to-timeline and double-click insert. Text, transition, effect,
  filter and template cards can be dragged straight onto a timeline clip to
  apply that creative payload to the exact clip; a click still applies it to the
  selected clip.
- **Creative catalog** — 55 real CPU effects (colour, blur, distortion, glitch,
  cinematic, retro), 20 transitions (fades, dissolves, wipes, slides, zooms,
  iris, blur, flash), 37 text/look/animation/speed presets, and clip text,
  transform, mask, speed curves and beat markers. All are evaluated by the same
  code in preview and export.
- **Media bin** — file selection and drag-and-drop import for common video,
  audio, and image formats. Metadata is extracted asynchronously with FFmpeg
  (duration, resolution, frame rate, codecs, sample rate, channels, file size),
  and real thumbnails and waveforms are generated in the background.
- **Playback** — play, pause, stop, seek, and single-frame step. Video is
  rendered from a shared `RenderPlan` off the UI thread with multi-track
  compositing, transforms, effects, text, masks and transitions; audio is mixed
  and sent to ALSA. The preview offers Full/Half/Quarter quality for modest
  hardware, a real full-screen video surface (button, `F11` or double-click),
  and a master output volume with mute. Text and enabled transforms can be
  dragged directly on the preview canvas, and an **Add text** action places a
  text layer on the selected clip without leaving the video.
- **Export** — real FFmpeg H.264/AAC export to MP4, MOV or MKV with resolution,
  frame rate, quality presets, range selection, progress, cancel and atomic
  output. Platform presets for YouTube, YouTube Shorts, TikTok, Instagram Reels
  and Instagram feed fill the correct resolution, frame rate and quality in one
  click. Export renders the same plan as the preview.
- **Audio cleanup** — per-clip fade in/out (in seconds from the timeline edges)
  and a 0–1 noise-reduction strength that combines a high-pass filter with a
  smoothed downward expander. The same DSP runs in preview and export, and the
  Inspector and clip context menu expose both controls.
- **Captions** — automatic captions via a locally installed Whisper engine
  (`whisper-cli`, `whisper` or `whisper-ctranslate2`), plus `.srt` import and
  export without any engine. Cues are stored clip-local, follow trim and move,
  and are rendered by the same evaluator used by the preview and export. Cue
  text, timing, size, position and background box are editable in the caption
  workbench.
- **Music library** — scans the configured or system music folder, searches by
  name or folder, imports files, and adds a track to the audio timeline in one
  action. It appends instead of covering an existing clip when the playhead is
  already occupied. No copyrighted music is bundled.
- **Multitrack timeline** — `Overlay`, `Video 1`, and `Audio 1` tracks with
  add/move/trim/split/duplicate/delete, ripple delete that closes the gap,
  cross-track moves, snapping, zoom, scroll, playhead scrubbing, and per-track
  visibility, mute, and lock. Clips show a sharp tiled filmstrip or waveform
  instead of a stretched thumbnail. Right-clicking a clip opens a real context
  menu for split, duplicate, enable/disable, add effect, add transition, add
  text, quick volume (mute/50/100/150/200%), delete and ripple delete.
- **Undo / redo** — every timeline edit is command-based and reversible with
  `Ctrl+Z` / `Ctrl+Shift+Z`.
- **Clip controls** — volume, speed (video and audio retime together, with
  pitch-following audio resampling), enable/disable, and track state, with a
  real waveform or representative thumbnail per clip.
- **Missing media handling** — references are retained, flagged, and relinkable
  instead of being dropped when a source file disappears.
- **Preferences** — language, nine themes (violet dark and midnight, pink
  light/dark, blue light/dark, red light/dark, and green dark), interface
  density, default project folder, reopen behavior, metadata probing, and
  unsaved-change confirmation, persisted with `QSettings`.
- **Languages** — Portuguese (Brazil) is the default; English is the secondary
  language. The first launch asks which language to use, and the choice can be
  changed later in Preferences. The UI translates menus, dialogs, panels,
  library names, tooltips and toasts at runtime.
- **Workspace** — resizable library, preview, inspector, and timeline panels
  with a centralized design-token system, a centred project identity bar,
  safe-area guides, a full transport and a "Main" timeline tab. Icons are tinted
  from theme tokens so they stay legible in light and dark themes. Bundled Inter
  and JetBrains Mono fonts.
- **Tests** — Qt Test coverage for the project format and migration, timeline
  editing and undo, FFmpeg decode/cache, playback and audio mixing, the shared
  render plan and compositor, real MP4 export, settings, project service, media
  models, preferences, recent projects, real probing, caption parsing and
  rendering, and the music/caption controller flows.

## Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Play / pause |
| `Delete` | Delete selected clips |
| `Shift+Delete` | Ripple delete and close the gap |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |
| `S` | Split selected clips at playhead |
| `Ctrl+D` | Duplicate selected clips |
| `Home` / `End` | Jump to start / end |
| `Left` / `Right` | Step one frame |
| `Ctrl+I` | Import media |
| `Ctrl+E` | Export video |

Shortcuts do not fire while a text field has focus.

## What this release does not do

GPU-accelerated compositing and hardware-encoder selection are not implemented;
the compositor is CPU-based and export uses the best available software
encoder. Multi-frame filmstrips and non-normal blend modes are outside this
release. Clip thumbnails use a single representative frame. WebM export is
refused until an Opus encoder is available. Automatic captions require a local
Whisper installation and model; Veyra does not bundle or download models, and
`.srt` import/export remains available without one.

## Requirements

- Fedora Linux (or a compatible distribution) on Wayland
- CMake 3.21+ and Ninja
- A C++20 compiler
- Qt 6.4+ with Quick, Quick Controls 2, Dialogs, SVG, Test and Qt5Compat
- FFmpeg development headers for libavformat, libavcodec, libavutil,
  libswscale, and libswresample
- ALSA runtime (`libasound.so.2`) for audio output

On Fedora, install the development packages (package names can vary slightly by
release):

```sh
sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config \
    qt6-qtbase-devel qt6-qtdeclarative-devel \
    ffmpeg-free-devel alsa-lib-devel
```

`ffmpeg-devel` from RPM Fusion works as well; `ffmpeg-free-devel` is the
Fedora repository equivalent. ALSA is loaded dynamically, so the development
headers are not required at runtime.

## Install

The repository includes a one-command installer for Fedora/RHEL,
Debian/Ubuntu, Arch and openSUSE. It installs the build and runtime
dependencies with the distribution package manager, builds a release binary,
installs it with desktop integration, and refreshes the desktop/icon caches.

```sh
./install.sh                 # system-wide install in /usr/local (uses sudo)
./install.sh --user          # install in ~/.local, no root for the files
./install.sh --no-deps       # skip package installation
./install.sh --test          # run the test suite before installing
```

Uninstall with the same prefix:

```sh
./install.sh --uninstall
./install.sh --user --uninstall
./install.sh --user --uninstall --purge   # also remove preferences
```

On Fedora, `ffmpeg-devel` comes from RPM Fusion. The installer reports the
missing package instead of guessing if the repository is not enabled.

### Release artifacts

Every tagged release publishes three Linux artifacts:

| Artifact | Use |
| --- | --- |
| `veyra-studio-<version>-1.fc*.x86_64.rpm` | Fedora/RHEL install with dependency resolution |
| `VeyraStudio-<version>-x86_64.AppImage` | single-file portable executable |
| `VeyraStudio-<version>-linux-x86_64.tar.gz` | portable directory with launcher, Qt/FFmpeg libraries and QML modules |

```sh
chmod +x VeyraStudio-*.AppImage
./VeyraStudio-*.AppImage

tar -xzf VeyraStudio-*-linux-x86_64.tar.gz
./VeyraStudio-*-linux-x86_64/veyra-studio
```

The AppImage bundles Qt, QML and FFmpeg. On distributions without FUSE 2, run
it with `APPIMAGE_EXTRACT_AND_RUN=1 ./VeyraStudio-*.AppImage`. The portable
tarball has no FUSE requirement at all.

Release builds run on GitHub Actions from
<https://github.com/voidxsql/VeyraStudio>; the workflow is
`.github/workflows/release.yml`. To build every artifact on a Fedora machine
in one command, use `./packaging/build-all.sh`; the files are written to
`dist/` with a `SHA256SUMS` file.

### Fedora RPM

A native RPM spec and build helper are included:

```sh
sudo dnf install rpm-build dnf-plugins-core
sudo dnf builddep packaging/veyra-studio.spec
./packaging/build-rpm.sh
sudo dnf install build-rpm/RPMS/x86_64/veyra-studio-*.rpm
```

The spec declares the Qt 6, FFmpeg, ALSA and icon-theme runtime dependencies,
installs the desktop entry, AppStream metadata and icon, and validates the
desktop file during the build.

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Run the application:

```sh
./build/veyra-studio
```

## Test

```sh
ctest --test-dir build --output-on-failure
```

The decode, cache, and playback suites generate real media with the `ffmpeg`
command and exercise the real libraries rather than mocks.

## Project files

Veyra Studio projects use the `.veyra` extension and are indented JSON documents
with the format identifier `veyra-project`, version `3`, and a `project` object
containing settings, media references, and the timeline. Version 1 and 2
timelines are migrated automatically on open. Unknown keys at every level are
preserved when a project is opened and saved again.

See [docs/architecture.md](docs/architecture.md) for the schema, migration
rules, and guarantees.

## Repository layout

```text
src/core/            project document, settings, media assets
src/models/          timeline, media bin, filtered media, recent projects
src/services/        persistence, probing, media cache, playback, preferences
src/infrastructure/  FFmpeg probing and decoding
src/app/             application context and the QML-facing controller
src/ui/              QML shell, panels, dialogs, components, design tokens
tests/               Qt Test suites
packaging/           installer helpers, RPM spec, desktop entry and AppStream metadata
resources/           icons and bundled OFL fonts
```

## Documentation

- [docs/architecture.md](docs/architecture.md)
- [docs/development.md](docs/development.md)
- [docs/implementation-report.md](docs/implementation-report.md)

## License

Veyra Studio is free software under the **GNU Affero General Public License,
version 3 only (AGPL-3.0-only)**. The full text is in [`LICENSE`](LICENSE).

The AGPL keeps the project open: anyone who distributes a modified Veyra Studio,
or runs one as a network service, must release the corresponding source under
the same license. It does **not** forbid copying; no open-source license can.
For organisations that need to use or distribute Veyra Studio in a proprietary
product without the AGPL's source-release obligations, a separate
[commercial license](LICENSE-COMMERCIAL.md) is available.

The Veyra name, logo and application identifier are protected by the
[trademark policy](TRADEMARK.md). Forks must rename and rebrand.

The bundled Inter and JetBrains Mono fonts are distributed under the SIL Open
Font License; their license files are included in `resources/fonts/`.
