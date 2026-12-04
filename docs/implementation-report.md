# Veyra Studio — Editing Release Report

Date: 2026-12-03
Scope: Prompt 2 of 5 — real media inspection, playback, multitrack timeline
editing, audio, command-based undo/redo, and versioned project persistence.

## Status

The foundation from Prompt 1 is preserved and extended into a working editor.
The application builds, runs on Wayland, plays real media with synchronized
audio, and edits clips on a real multitrack timeline. Thumbnails and waveforms
are decoded by FFmpeg; nothing is simulated or faked.

Verified end to end: media import, playback and seeking, split, trim, move,
duplicate, delete, volume, speed, mute/visibility/lock, snapping, zoom/scroll,
undo/redo, save/reopen, v1 → v2 migration, and missing-media relinking.

## Stack

- C++20, Qt 6.11.2 (Core, Gui, Qml, Quick, Quick Controls 2, Concurrent, Test)
- FFmpeg 9 libraries (libavformat 63, libavcodec 63, libavutil 61,
  libswscale 10, libswresample 7)
- ALSA output loaded dynamically at runtime (`libasound.so.2`); no Qt Multimedia
- CMake + Ninja
- QML front end loaded from `qrc:/ui/Main.qml`
- Fedora 45 / KDE Plasma / Wayland

## Architecture

```text
main.cpp
  └─ ApplicationContext
       ├─ SettingsService        QSettings-backed preferences
       ├─ ProjectService         owns the open Project, validation, atomic saves
       ├─ MediaProbeService      2-thread async FFmpeg probing queue
       ├─ MediaCacheService      bounded async thumbnail/waveform cache
       ├─ RecentProjectsModel    persisted most-recently-used list
       └─ ApplicationController  the single QML facade, exposed as `App`

Project (core)
  ├─ ProjectSettings            validated canvas and timing values
  ├─ MediaBinModel              stable UUID media references
  └─ Timeline                   authoritative multitrack document + QUndoStack
       └─ TimelineClipModel     per-track clip list model

Render core (shared by preview and export)
  ├─ RenderPlan                 pure snapshot of a frame
  ├─ RenderPlanner              resolves tracks, clips and transitions
  ├─ RenderSession              decoders + frame cache + compositor
  ├─ FrameDecoder               reusable FFmpeg decoder
  └─ CreativeEvaluator          shared text/transform/mask/effect stack

PlaybackEngine
  ├─ VideoDecodeThread          submits plans to a RenderSession worker
  └─ AudioMixThread             resample + mix + ALSA write

ExportService
  └─ ExportJob                  renders the same plan and encodes with FFmpeg
```

QML never touches files, FFmpeg, or document internals. Every command enters
through `ApplicationController` or `Timeline` and returns a `QVariantMap` with
`ok` and a human-readable `error`.

Targets:

- `veyra_core` — static core/models/services library
- `veyra_appcore` — controller plus application services, testable without a GUI
- `veyra-studio` — the desktop executable
- sixteen Qt Test executables

## Implemented behavior

### Timeline document model

`Timeline` is a `QAbstractListModel` of tracks and owns the edit history. Each
track owns a `TimelineClipModel`, so a lane repaints without rebuilding the
whole timeline.

- Default stack: `Overlay` (V2, video), `Video 1` (V1, video), `Audio 1` (A1,
  audio).
- Track state: name, kind, visible, muted, locked.
- Clip state: asset reference, start frame, source in/out in microseconds,
  speed, volume, enabled, and preserved unknown keys.
- Timeline positions are integer frames at the project frame rate. Source
  ranges are microseconds, so footage at a different rate maps without drift.
- Operations: add, move across tracks, trim start/end, split at a frame,
  duplicate, delete, set volume, set speed, enable/disable.
- Snapping is computed against real clip edges, the playhead, and zero, with a
  zoom-independent frame threshold; the UI snaps while dragging and trimming.
- Invalid edits (negative start, empty source range, locked track, unknown IDs)
  are rejected without mutating the document.
- Playhead, duration, zoom, and scroll are part of the document view state.

### Undo / redo

Every mutating operation runs inside a transaction that captures the full
timeline JSON before and after the change. `QUndoStack` stores these snapshots,
so undo/redo restores tracks, clips, selection-relevant state, and the clip
models in one step. `Ctrl+Z` and `Ctrl+Shift+Z` are wired in `Main.qml` and are
disabled while a text field has focus.

### Playback

`PlaybackEngine` decodes off the UI thread and presents real frames:

- Play, pause, stop, toggle, seek, and single-frame step.
- Video is rendered from an immutable `RenderPlan` on a dedicated worker:
  every active layer is decoded, its creative stack and transitions are
  applied, and the layers are composited bottom-first into the canvas.
- Audio is mixed from all audible audio sources (including audio carried by
  video clips), resampled with libswresample, and streamed to ALSA on a second
  worker.
- Preview quality is Full, Half, or Quarter resolution, applied on both decode
  and paused refreshes. Default is Half for modest hardware.
- Timeline edits and quality changes invalidate the paused frame immediately so
  the preview is never stale.
- Audio-device failures are reported as a non-fatal state; video keeps working.
- Position advances from a monotonic clock, and seeks/stops bump a generation
  counter so stale decoded frames are discarded.

### Media decode and cache

- `MediaDecode` extracts thumbnails (real decoded frames scaled with
  libswscale) and waveforms (decoded PCM reduced to peak buckets per channel).
- Thumbnails and waveforms are cached under
  `QStandardPaths::CacheLocation`, keyed by asset ID and source fingerprint.
- `MediaCacheService` uses a bounded two-thread pool; identical requests are
  coalesced, and cancellation is generation-based.
- Timeline clips render the representative thumbnail of their asset and a real
  waveform for audio clips.

### Timeline interface

`TimelinePanel.qml` is a real editor surface:

- Ruler with timecode ticks and click/drag scrubbing.
- Track headers with name, kind, visibility, mute, and lock toggles.
- Clips positioned from frame timing, with thumbnail or waveform content.
- Click to select, Ctrl-click to extend selection, drag to move (including
  across compatible tracks), edge handles to trim, and live snapping.
- Split (`S`), duplicate (`Ctrl+D`), delete (`Delete`), and context actions.
- Horizontal zoom (buttons and wheel) and scroll that stay anchored.
- Playhead follows playback and can be positioned by clicking the ruler.
- Accessible names/actions on clips and track controls for automated and
  assistive verification.

### Media insertion

- Drag from the media bin onto a lane, choose “Insert at playhead”, or append.
- `ApplicationController` resolves the target track (by kind when not
  specified), inserts at the playhead or after the last clip, and refuses to
  silently discard audio: video assets with audio remain audible from the video
  track.
- Missing or unreadable sources produce an actionable error instead of a
  silent no-op.

### Project persistence (format v2)

- `kProjectFormatVersion = 2`, minimum supported version `1`.
- `kTimelineFormatVersion = 2`.
- Saved documents contain real `tracks`, `clips`, `playheadFrame`, and `view`
  state.
- A v1 timeline is migrated on open: the opaque empty container is replaced by
  the default track stack, and view zoom is carried forward where valid.
- Newer format versions are refused with a clear message.
- Unknown keys at project, settings, media, asset-extra, track-extra, and
  timeline levels survive a round trip.
- Missing media references are retained, flagged, and can be relinked to a new
  local file; relinking updates the asset and keeps existing clips.

### Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Play / pause |
| `Delete` | Delete selected clips |
| `Ctrl+Z` | Undo |
| `Ctrl+Shift+Z` | Redo |
| `S` | Split selected clips at playhead |
| `Ctrl+D` | Duplicate selected clips |
| `Home` / `End` | Jump to start / end |
| `Left` / `Right` | Step one frame |
| `Ctrl+I` | Import media |

Shortcuts are suppressed while a text field has focus.

## Verification

### Build

Configured and built from a clean build directory with CMake/Ninja. This
machine lacks the system `-devel` packages, so the build used a temporary
dependency prefix (`/tmp/opencode/veyra-deps`) and linked the system Qt/FFmpeg
runtime libraries.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Result: success; no compiler warnings or errors; `build/veyra-studio` produced.

### Tests

```sh
ctest --test-dir build --output-on-failure
```

Result:

```text
 1/13 test_project_settings ............ Passed
 2/13 test_project ..................... Passed
 3/13 test_project_service ............. Passed
 4/13 test_media_bin_model ............. Passed
 5/13 test_settings_service ............ Passed
 6/13 test_recent_projects_model ....... Passed
 7/13 test_timeline .................... Passed
 8/13 test_audio_mixer ................. Passed
 9/13 test_media_decode ................ Passed
10/13 test_media_cache ................. Passed
11/13 test_playback .................... Passed
12/13 test_ffmpeg_probe ................ Passed
13/13 test_application_controller ...... Passed

100% tests passed, 0 tests failed out of 13
```

Coverage highlights:

- `test_timeline`: default tracks, frame/source math, add/move/trim/split,
  duplicate/delete, snapping, v1 → v2 migration, snapshot undo/redo, and
  rejection of invalid edits.
- `test_media_decode` / `test_media_cache`: real generated media, real decoded
  thumbnail pixels, decoded PCM waveforms, cache reuse, graceful failure.
- `test_playback`: decodes a real timeline frame onto the asserted 320 × 180
  canvas at Full quality, seek/present ordering, play advancement, paused
  refresh, quality-change repaint, and audio source planning.
- `test_project` / `test_application_controller`: v2 round trip, unknown-key
  preservation, timeline validation, and missing-media retention/relink.

Fixtures are generated with the FFmpeg CLI when available; persistence and
decoding are exercised against the real libraries, not mocks.

### Manual end-to-end checks on Wayland

- Launched the built binary against a demo project containing a 6 s MPEG-4
  clip, an 8 s WAV, and a PNG.
- Media bin showed real thumbnails; audio clip showed a real waveform.
- Playback advanced the timecode and presented real moving frames; pause,
  frame-step, and ruler seeks landed on the expected frames.
- Split changed the clip count 4 → 5; duplicate 4 → 5; undo/redo toggled the
  count 5 ↔ 4; delete returned to 4.
- “Insert at playhead” from the media bin changed the count 4 → 5.
- Opening a project with a deleted source kept the clips, flagged the media,
  and offered “Relink source…”; relinking restored playback.
- Saved and reopened the project; the v2 timeline, playhead, and view state
  round-tripped.
- Runtime logs contained no QML `TypeError`, `ReferenceError`, or image
  provider errors.

Verification screenshot: `/tmp/opencode/veyra-final.png` (real preview frame,
thumbnails, timeline clips, waveform, playhead, v2 project).

### Re-validation of the documented release

A clean rebuild (`--clean-first`) and the full suite were rerun after the final
documentation pass, then the interface was driven through AT-SPI on Wayland:

- Clean build: 84/84 targets, zero `warning:` or `error:` lines.
- `ctest`: 13/13 suites passed. Focused verbose runs also passed every
  function: `test_timeline` 9/9, `test_project` 9/9, `test_playback` 7/7, and
  `test_application_controller` 6/6.
- `qmllint` over every QML file exits 0. Remaining diagnostics are 364
  `unqualified` notices for the C++-registered `App` singleton and 8 `import`
  notices for the C++-registered `Veyra` module; there are no syntax, type, or
  deprecated-API errors.
- Playback: activating Play advanced the preview and timeline from
  `00:00:00:00` to `00:00:08:10` at 30 fps, moved the playhead, and showed new
  decoded frames. Activating Pause after roughly two seconds held the position
  at `00:00:02:02` and restored the play icon. Screenshots:
  `/tmp/opencode/validate-playing.png` and `/tmp/opencode/validate-pause.png`.
- Editing: selecting a clip and duplicating changed the timeline from 4 to 5
  clips; Undo returned to 4 and disabled itself; Redo returned to 5; Delete
  returned to 4; Undo of the delete returned to 5. Screenshot:
  `/tmp/opencode/validate-undoredo2.png`.
- Persistence: duplicating and saving through the app wrote `version: 2`,
  timeline version `2`, three tracks, and five clips to disk; relaunching
  reopened the five clips, the 12 s duration, and no dirty marker. Screenshot:
  `/tmp/opencode/validate-reopen.png`.
- Migration: opening a hand-written v1 project produced the default three
  tracks, the empty-timeline state, the retained media bin, and reported
  “Veyra project · v2”. Screenshot: `/tmp/opencode/validate-v1.png`.
- Missing media: opening a project whose video path was deleted retained all
  four clips, flagged the asset as “Missing file” in the bin, and marked both
  affected timeline clips `MISSING`. Screenshot:
  `/tmp/opencode/validate-missing.png`.
- Runtime logs for every launch contained no QML `TypeError`,
  `ReferenceError`, or provider errors.

### Defects found and fixed during verification

1. **Transport `TypeError` in QML** — `play/pause/toggle/stop/seek/step/
   refresh` lacked `Q_INVOKABLE`, so transport buttons silently failed. They
   are now invokable and covered by the playback test.
2. **Stale paused preview after edits** — trimming or changing quality left the
   old frame on screen. Edits now invalidate and re-decode the paused frame.
3. **Duplicate linked audio** — inserting a video with audio could create a
   second audio clip for the same sound. Audio is now mixed from the video
   clip directly.
4. **Undo restoring partial state** — operation-level undo left track models
   inconsistent. Undo now restores a full timeline snapshot and rebuilds the
   affected models.
5. **Relink did not refresh clips** — relinked assets kept the missing flag.
   Relinking now refreshes asset roles across every track.

### Follow-up correctness pass (audio, frame rate, media removal, seek, undo, trim)

After the documented release, the priority defects from the audit were fixed
and covered by executable tests:

1. **Audio at speed ≠ 1** — the old mixer copied only N samples from an
   N × speed read, so 2× alternated sound/silence and 0.5× inserted gaps. A new
   `AudioMixer` decodes every audible clip through FFmpeg, converts to stereo
   float, and resamples by the clip speed, so duration and pitch both follow
   the retime. A clip that starts or ends mid-block is mixed partially instead
   of being dropped for a whole block. `test_audio_mixer` renders generated
   440 Hz WAVs at 1×, 0.5× and 2× and asserts the measured frequency, the RMS
   in every quarter (no gaps), clip bounds, and seek behaviour.
2. **Project frame-rate changes** — `Timeline::setFps` now rescales every clip
   start and the playhead by `newFps / oldFps`, preserving wall-clock time,
   refreshes clip roles, and clears the undo stack because snapshots do not
   store the frame rate. `Project::setSettings` marks the document dirty when
   resolution, rate, or sample rate actually changes.
3. **Removing used media** — `ApplicationController::removeMedia` refuses to
   delete an asset referenced by clips and reports how many clips use it, so
   the timeline can no longer contain orphaned, unrelinkable clips.
4. **Seek during playback** — the ALSA device now stays open for the lifetime
   of `AudioMixThread`. `PlaybackEngine::startPlaybackAt` calls `updateJob` +
   `seek` on the live thread instead of stopping it and reopening the device.
   A seek drops the device buffer (`snd_pcm_drop` + `snd_pcm_prepare`) and the
   mixer resets resampler state. Playback position is derived from the audio
   clock minus `snd_pcm_delay`, so video follows what is actually audible.
   `test_playback::seekWhilePlayingKeepsPlaying` performs repeated seeks while
   playing and asserts that playback survives and advances from the new frame.
5. **Undo and unknown fields** — `Timeline::restoreDocument` now restores
   `extraFields` on both tracks and clips, matching `fromJson`. The new
   `undoPreservesUnknownFields` test performs an edit, undoes it, serializes,
   and asserts that unknown track, clip, and timeline keys survive.
6. **Trim and source bounds** — `trimClipEnd` limits the end to the asset
   duration at every speed (not only 1×), while still allowing stills to be
   extended freely. `addClipRange` clamps `sourceOutUs` to the real source
   length. `trimEndRespectsSourceAtAnySpeed` covers 0.5×, 2×, and an
   out-of-range `addClipRange`.

Smaller corrections in the same pass:

- Relink rejects a replacement whose media kind differs from the asset, so a
  video cannot be relinked to an audio file or still.
- Undo is capped at 200 whole-document snapshots to bound memory use.
- Zoom and scroll changes now mark the project dirty without triggering a
  playback refresh.
- The Space shortcut no longer steals activation from a focused button or
  combo box.
- Trim handles and media drop use the same snapping threshold as clip moves.
- Insert/append at the playhead chooses the base Video/Audio track instead of
  the first track of that kind, which used to be the Overlay track.

Validation after these changes:

- Clean rebuild (`--clean-first`): 84/84 targets, zero `warning:` or `error:`
  lines.
- `ctest`: 13/13 suites passed, including the new `test_audio_mixer`.
- `qmllint -I src/ui src/ui/Main.qml`: exit 0; only the existing unqualified
  `App` notices remain.
- The rebuilt binary opened the demo project on Wayland and rendered the
  preview, thumbnails, waveform, clips, and 30 fps project settings correctly.
  Final re-run after the documentation pass: build up to date, `ctest` 13/13,
  `qmllint` exit 0, screenshot `/tmp/opencode/veyra-final.png`.

## Launch

From the repository root:

```sh
cd /home/voidxsql/Projetos/Applications/VeyraStudio
./build/veyra-studio
```

On a machine with the Fedora development packages installed:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/veyra-studio
```

## Known limitations

- ALSA output is implemented and mixes real audio, but was verified on a
  headless/virtual setup without a physical output device; audible playback
  still needs confirmation on real hardware. Video playback is fully verified.
- Decoding and compositing are CPU-only. There is no hardware acceleration and
  no claim of it.
- Timeline clips show one representative thumbnail, not a multi-frame
  filmstrip.
- Drag-and-drop from the media bin is implemented and wired; pointer-level
  drag was not physically re-verified after the environment reset. Insert-at-
  playhead and append were verified through the same controller path.
- Compositing is CPU-based (`QPainter`/`QImage`); there is no GPU compositor.
  Normal alpha compositing is supported; non-normal blend modes are not.
- Video rotation metadata and non-square pixel aspect ratios are applied when
  frames are decoded.
- Waveforms are generated per source file and stretched over the clip, so a
  trimmed or split clip does not redraw only its own source segment.
- Preview quality reduces the output canvas but still decodes at full source
  resolution, and frames are not cached across seeks.
- The timeline scrolls horizontally only; a very tall track stack needs more
  window height.
- Media paths are absolute; moving a project or its media folder requires
  relinking. There is no autosave, single-instance lock, or external-change
  detection.
- Export/rendering was not part of the editing release; it is implemented in
  the later Render Core Evolution section below.
- Single-instance behavior is not enforced.
- This machine has no system Qt/FFmpeg development packages; builds here
  require the temporary dependency prefix described above.

---

# Render Core Evolution — Concat-Inspired Architecture

Date: 2026-12-03
Scope: shared plan-based render core, real FFmpeg export, ripple delete.

## What changed

The preview no longer owns a private decode/composite implementation. The
timeline is resolved into an immutable `RenderPlan`, and both preview and
export render that plan through the same `RenderSession`. This removes the
main architectural limit of the previous release: there was exactly one
consumer of the picture, and adding a second would have duplicated the logic.

- **`src/render/RenderPlan.*`** — pure frame description (`RenderLayer`,
  `RenderTransition`, `RenderPlan`) and `RenderPlanner::build`. No decoding,
  no pixels, no document pointers in the plan.
- **`src/render/FrameDecoder.*`** — reusable FFmpeg decoder that keeps the
  container and codec open, seeks only when the requested timestamp moves
  backwards or jumps far ahead, honours rotation and sample aspect ratio, and
  handles still images.
- **`src/render/CreativeEvaluator.*`** — one evaluation of text, transform,
  mask and effect keyframes, shared by preview and export.
- **`src/render/TimelineRenderer.*`** — `RenderSession`: bottom-first
  multi-track alpha compositing, transition application, byte-budgeted LRU
  frame cache, and decoder reuse with statistics.
- **`src/services/PlaybackEngine.*`** — now a plan consumer. It keeps pacing,
  generation cancellation, quality scaling and ALSA synchronization, and
  submits `RenderPlan` jobs to a worker-owned `RenderSession`.
- **`src/services/ExportService.*`** — real FFmpeg export. It snapshots the
  document into a plan, renders frames on a worker, encodes H.264 + AAC,
  writes atomically through a temporary part file, reports progress/FPS/ETA,
  and cancels cooperatively. Encoder fallback is explicit:
  `libx264` → `libopenh264` → `h264` → `mpeg4`.
- **`Timeline::removeClipsRipple`** — ripple delete closes the gap on the
  affected track, exposed as `Shift+Delete` and a timeline toolbar action.
- **Keyframe fix** — moving a keyframe onto another frame now replaces the
  destination key instead of leaving two keys at the same time.

## Verified

- `test_render`: layer ordering, overlay transform, cross-dissolve midpoint,
  cache budget, ripple delete.
- `test_export`: real 320×180 MP4 with AAC audio, non-black decoded frame,
  duration and stream checks, empty-timeline refusal.
- `test_playback`, `test_creative`, `test_timeline`, `test_audio_mixer`,
  `test_media_decode`, `test_application_controller`: all passing.
- Application builds and launches; the Export button and dialog are wired to
  `Ctrl+E`.

## Licensing

Concat was studied for architecture only. No Concat source was copied. See
`docs/concat-study.md` for the comparison, adopted ideas, deliberate
differences and the licence position.

## Performance and consistency details

- The preview renderer and export renderer both apply pixel-denominated effect
  parameters (blur radius, displacement distance, pixelate size, wave
  amplitude) through the render scale, so a half-resolution preview is not a
  visually different effect stack from the full-resolution export.
- `RenderSession` closes decoders that have been idle for 240 rendered frames
  and caps the pool at 12, so a long session with many clips cannot accumulate
  one FFmpeg context per clip ever opened.
- Export uses a 64 MB frame cache instead of the preview's 96 MB because export
  is strictly sequential; a 4K export therefore does not pin hundreds of
  megabytes of frames.
- Range exports mix audio from the sample that corresponds to the first
  exported frame, not from zero. The playhead-range test verifies the resulting
  duration and audio stream.
- Incoming transitions replay the previous clip's last frames while the
  incoming clip advances, matching a true overlap. Outgoing transitions hold
  the next clip's first frame, because that clip restarts at the cut.
- Closing a project now clears the playback and export source pointers before
  the old document is destroyed, removing a use-after-free window.

---

# Workspace and Library Evolution — Concat-Inspired Interface

Date: 2026-12-03
Scope: visible UI/UX redesign; the editor should feel like a creation tool,
not only render correctly.

## What changed

The previous interface was a functional three-pane editor whose media bin was a
plain list. The workspace now follows Concat's information architecture while
keeping Veyra's identity, tokens and Qt Quick implementation.

- **Library rail** — the left panel is a creation surface with six modes:
  Media, Text, Transitions, Effects, Filters and Templates. The active mode is
  a violet pill in a compact icon rail, like Concat's library header.
- **Media grid** — the bin is a two-column card grid with real thumbnails,
  duration badges, type icons, hover actions and drag-to-timeline. Double-click
  inserts at the playhead. Category chips (All / Video / Audio / Images) filter
  in the model layer via `MediaFilterModel::mediaType`, so the same filter is
  shared by every view.
- **Creative cards** — text presets apply the real `CreativePresets` payload;
  transitions place the selected type on the in/out/both side with a duration
  derived from project fps; effects and filters add real `EffectInstance`s;
  templates apply the full creative preset.
- **Top bar** — brand and text menus (File, Edit, View, Help) on the left, the
  project name and saved/unsaved state centred, and Import, Export, full screen,
  save and the application menu on the right. Edit actions operate on the real
  timeline selection.
- **Preview** — a larger canvas, title/action-safe guides, click-to-play,
  a draggable scrub bar, timecode pill, start/step/play/stop/end transport,
  quality selector and full screen.
- **Timeline** — a "Main" timeline tab with an add-track button, grouped edit
  controls, and Concat-style clip colours: blue video, teal stills, green audio,
  with a type stripe and the existing fx/T/M/S badges.
- **Inspector** — section chips (Timing, Speed, Effects, Transform, Text, Mask,
  Beats, Keys) scroll the clip inspector directly to the relevant section.
- **Adaptive window** — the window now sizes itself to the available desktop
  instead of opening larger than a 1366 × 768 screen.

## Verified

- The application builds and launches with no QML errors on the Wayland
  session.
- `test_media_bin_model` now covers media-type filtering and its combination
  with text search.
- All 16 suites pass (153 tests) with the new library and theme.

## Boundaries

- The timeline still has one document timeline; the "Main" tab is a visible
  anchor for future multi-timeline work, not a claim that multiple timelines
  exist.
- Text, transition and effect cards apply real document state; they do not
  preview a rendered thumbnail on the card yet.
- No Concat assets, colours or QML were copied. The layout and interaction
  ideas were implemented independently with Veyra's own tokens and components.

---

# Creative Interaction, Themes and Localisation Pass

Date: 2026-12-03
Scope: drag creative payloads onto clips, richer clip context menus, a larger
effect/transition/preset catalogue, nine complete themes, and a Portuguese
(Brazil) default interface with English as the secondary language.

## What changed

### Drag and drop from the library onto a clip

Every library mode is now a drag source, and timeline clips are real drop
targets:

- Media cards emit `veyra-asset:<assetId>`.
- Effects and filters emit `veyra-effect:<effectId>`.
- Transitions emit `veyra-transition:<type>|<in|out>`.
- Text presets emit `veyra-text:<json>` with the chosen font and sample text.
- Templates emit `veyra-template:<presetId>`.

Dropping on a clip applies the payload to that exact clip through
`TimelinePanel::handleClipDrop`; dropping a media card on empty lane space keeps
the existing insert-at-position behaviour. A clip-level `DropArea` sits above
the move/trim handlers and only accepts payloads it understands, so ordinary
clip dragging is unaffected.

The drag source uses Qt's `Drag.Automatic` attached type with a small invisible
proxy item as the drag target and `preventStealing: true` on the card mouse
area. This avoids the two failure modes found during implementation: a
`DragHandler` inside a `GridView` never received the gesture because the
flickable took the grab, and `Drag.startDrag()` requires the attached drag to be
active first. Binding the proxy's `Drag.active` to the mouse area's
`drag.active` starts the drag automatically and produces normal `DropArea`
enter/move/drop events.

### Clip context menu

Right-clicking a clip opens a Veyra menu with Split at Playhead, Duplicate,
Enable/Disable, Add effect, Transition, Add text, Delete and Ripple Delete.
Effect, transition and text submenus open as separate menus beside the parent
item; nested `VMenu` instances are not reliably registered as submenus by the
custom menu item. All actions target the clip that was right-clicked and run
through the same controller/timeline commands as the toolbar.

### Catalogue expansion

- Effects: 55 total, including new Grayscale, Sepia, Threshold, Duotone,
  Scanlines, Mirror and Swirl effects with real CPU implementations.
- Transitions: 20 total, including Slide Up/Down, Iris and Diagonal Wipe.
- Presets: 37 total, including Teal & Orange, Warm Sunset, Cold Night, Retro
  80s, Soft Pastel, Neon Title, Quote, News Ticker, Chapter and Credits.

### Themes and icon legibility

`SettingsService` exposes nine themes: `dark`, `midnight`, `pink-light`,
`pink-dark`, `blue-light`, `blue-dark`, `red-light`, `red-dark` and
`green-dark`. `Theme.qml` selects an accent family and a light/dark neutral
palette. The SVG icons are tinted at runtime with a `ColorOverlay` from the
Qt5Compat GraphicalEffects module, driven by the new `Theme.iconColor` token,
so the previously white icons remain
visible on light surfaces; icons on accent-filled buttons and the preview play
button explicitly use `Theme.textOnAccent`.

### Languages

`I18n.qml` is a QML singleton with a Portuguese (Brazil) dictionary and English
source strings as the fallback. `SettingsService` persists `language` and
`languageChosen`; the default is `pt_BR`. On first launch `LanguageDialog`
offers Portuguese and English cards, and Preferences exposes the same choice.
Menus, dialogs, panel titles, library tab/category names, effect/preset names,
badges, tooltips, toasts and status text are translated at runtime.

### Timeline drag correctness

Clip move/trim handlers now use absolute coordinates mapped into
`lanesContent`, and the move handler ignores right-button presses. Moving a clip
to the right and then back to the left keeps the clip under the pointer instead
of teleporting, and the same coordinate path feeds snapping.

## Verification

- `ninja -C build -j4` succeeds.
- All test binaries pass with `QT_QPA_PLATFORM=offscreen`.
- Runtime, on the Wayland session:
  - Dragging Brightness from Effects onto a clip produced the `fx 1` badge.
  - Dragging a transition card entered the clip drop area and applied the
    transition.
  - Dragging a text preset produced the `T` badge.
  - Dragging a template produced `fx 3` and `T` badges.
  - Dragging Brilho from Filters onto a clip produced `fx 1`.
  - Dragging a media card onto empty lane space added a fifth clip.
  - Right-clicking a media card still opens its context menu.
- English mode was verified by launching with `language=en`: the whole shell,
  library, inspector, timeline and transport rendered in English.
- Light and dark themes were verified visually for pink, blue, red and green
  families; icons, text and clip labels remained legible.

## Boundaries

- The library cards do not yet render a live preview of the effect/text result
  before dropping.
- Drag-and-drop is intra-window; dragging a clip out to the desktop or between
  application windows is not implemented.
- The `Main` timeline tab remains a visible anchor for future multi-timeline
  work; there is still one document timeline.
- Theme families change accents and neutral surfaces; they do not provide
  per-component colour overrides.

---

# Direct Manipulation, Full-Screen and Audio Pass

Date: 2026-12-03
Scope: make the editor faster to use without the timeline for every action:
direct canvas editing, a real full-screen video surface, master output volume,
quick clip volume, and sharp timeline thumbnails.

## What changed

### Direct manipulation on the preview

- Selecting a clip now exposes an **Add text** action directly on the canvas.
  It enables the clip's text layer with a localised sample, moves the playhead
  onto the clip so the result is visible immediately, and shows a toast.
- When the selected clip has text enabled, dragging on the canvas moves the text
  layer in normalised canvas coordinates. When the clip has a transform enabled,
  the same gesture moves the transformed layer. A live ghost label follows the
  pointer, and the edit is committed once on release as a single undo step.
- A single click on the canvas still toggles playback; a double-click opens the
  full-screen preview. The click is delayed by 220 ms so it can be distinguished
  from a double-click.

### Full-screen video

`PreviewFullscreen.qml` is a separate full-screen `Window` bound to the same
`App.previewSource`. It shows the video with no editor chrome, auto-hiding
transport controls, a seek bar, frame stepping, master volume and an exit
button. It opens from the preview button, `F11` or a canvas double-click, and
closes with `Esc`, `F11`, the close button or a double-click. It is independent
of the editor window, so the layout is untouched.

### Audio

- `PlaybackEngine` now exposes `masterVolume` (0–2×). The value is applied to the
  mixed samples inside the audio thread, so it changes live without rebuilding
  the mixer or reopening ALSA.
- The preview transport has a speaker button with a volume popup (slider, mute
  and 100% reset). The full-screen surface also exposes the master slider.
- The clip context menu gained a quick **Volume** submenu: mute, 50%, 100%,
  150% and 200%, applied through `Timeline::setClipVolume` and shown as the
  current percentage in the menu.

### Sharper timeline thumbnails

The single cached thumbnail used to be stretched across the whole clip, which
produced the blurry blobs visible on long clips. It is now tiled horizontally at
the clip's height and 16:9 aspect, so each tile is sharp and the clip reads as a
filmstrip. The existing gradient and type badges are unchanged.

## Verification

- `ninja -C build -j4` succeeds and all 16 test binaries pass.
- Runtime: added text from the preview, dragged it to a new position, opened the
  full-screen surface (video filled the screen, controls auto-hid and returned
  on pointer movement), opened the output-volume popup, muted to 0% and restored
  it, and confirmed the tiled filmstrip renders sharply.
- No QML errors in the runtime log.

## Boundaries

- The filmstrip repeats one decoded frame; a true multi-frame strip still needs
  a filmstrip cache.
- Master volume is session-scoped, not yet persisted in preferences.
- Dragging on the canvas edits the selected clip only; multi-clip group
  transforms are not implemented.

# Audio Cleanup, Captions, Platform Presets and Music Pass

Date: 2026-12-03
Scope: close the five most-requested gaps found while researching CapCut,
iMovie, Premiere, Resolve and Clipchamp — fades, automatic captions, noise
reduction, platform export presets and a local music library — without adding a
parallel render path or a simulated feature.

## What changed

### Fade in/out and noise reduction

- `TimelineClip` now stores `fadeInSeconds`, `fadeOutSeconds` and
  `noiseReduction`. The fields survive JSON save/load, are exposed as model
  roles, and are returned by `clipInfo`.
- `Timeline::setClipFade` and `setClipNoiseReduction` are undoable. The Inspector
  Audio section and the clip context menu (**Audio fade & cleanup**) both drive
  them.
- `RenderPlanner` passes the values into every `AudioMixSource`.
  `AudioMixer` applies a high-pass filter plus a smoothed downward expander for
  noise reduction and a linear envelope from the clip's timeline edges for the
  fades. Preview and export therefore share one DSP implementation.

### Automatic captions and SubRip

- `CaptionCue` lives in `CreativeTypes`; `CreativeClip` holds the cue list and a
  shared caption `TextLayer`. `CreativeEvaluator` draws the cue active at the
  current local frame, so captions follow trim, move, speed and export.
- `CaptionService` detects `whisper-cli`, `whisper` and
  `whisper-ctranslate2`, extracts the clip's audible range to a temporary WAV,
  runs the engine off the UI thread, and parses its SubRip output. It reports the
  exact missing component when no engine or model is installed.
- `CaptionsDialog.qml` provides engine status, language selection,
  transcribe/cancel, `.srt` import/export, show/hide, cue editing/removal and
  size/position/background style controls. The Text library tab has an
  **Automatic captions** shortcut for the selected clip.

### Platform export presets

- `ExportService::platformPresets()` defines YouTube, YouTube Shorts, TikTok,
  Instagram Reels and Instagram feed with real resolution, frame rate and
  quality values.
- The export dialog shows a **Platform preset** combo and a detail line. Choosing
  a preset fills the real fields; manually changing a field returns the combo to
  **Custom / manual**. A 720 × 1280 vertical resolution option was added.

### Music library

- `SettingsService::musicDirectory` persists the chosen folder.
  `ApplicationController::musicLibrary()` scans it plus the system music
  locations and returns name, path, folder and size.
- `MusicDialog.qml` offers search, folder selection, file import, refresh,
  reveal-in-folder and one-click add. `addMusicToTimeline()` imports the file,
  synchronously probes the header if the asynchronous probe has not finished,
  and appends instead of covering a clip already under the playhead.

### Localisation and tests

- Added PT-BR translations for every new string (fades, noise, captions, music,
  presets, dialogs and status text).
- Added `tests/test_captions.cpp` for SubRip parsing/serialisation and caption
  JSON round-tripping, a caption-rendering test in `test_creative`, and
  controller tests for caption import/export/toggle plus immediate music
  insertion and append-on-overlap.

## Verification

- `ninja -C build -j4` succeeds.
- All 17 test binaries pass headless with `QT_QPA_PLATFORM=offscreen`, including
  `test_captions` (6 assertions), the new `CreativeTest::captionsRenderAtTheirCue`
  and the two new controller cases.
- Runtime on Wayland: opened **Legendas automáticas**, confirmed the missing
  engine message and disabled Transcribe state, imported an `.srt` through the
  controller path, confirmed the cue list and preview rendering, and checked the
  PT-BR labels.
- Runtime: pointed the music folder at a folder with real WAV files, saw both
  tracks listed, added one and confirmed the media count, timeline clip and toast;
  adding a second track while the playhead was occupied appended it after the
  first instead of covering it.
- Runtime: selected a platform preset in the export dialog and confirmed the
  resolution, frame rate and quality fields updated together.
- No QML errors in the runtime log after the caption layout fix.

## Boundaries

- Automatic transcription needs a local Whisper engine and model. No model is
  bundled or downloaded, so `.srt` import/export is the always-available path.
- The noise reducer is a lightweight real-time expander, not spectral
  denoising; it targets steady hiss and room noise.
- Music is scanned from local folders only; there is no streaming catalogue and
  no copyrighted content is included.
- Platform presets set resolution, frame rate and quality; bitrate targets are
  left to the encoder's CRF preset.

# Distribution and Installer Pass

Date: 2026-12-03
Scope: make the editor installable without hand-copying build commands.

## What changed

- `install.sh` detects Fedora/RHEL, Debian/Ubuntu, Arch and openSUSE package
  managers, installs the matching build dependencies, configures a Release
  build, builds, installs through CMake, and refreshes the desktop and icon
  caches. It supports `--user`, `--prefix`, `--no-deps`, `--test`,
  `--uninstall` and `--purge`.
- `packaging/veyra-studio.spec` declares the Qt 6, FFmpeg, ALSA and
  hicolor-icon-theme runtime dependencies, installs the binary, desktop entry,
  AppStream metadata, icon and licences, and validates the desktop file.
- `packaging/build-rpm.sh` builds a clean source tarball from the working tree,
  checks the spec version against CMake, and runs `rpmbuild` in a local tree.
- The AppStream metadata now describes the current feature set instead of the
  original foundation release.
- README and development docs explain the installer, RPM workflow and the new
  test suite count.

## Verification

- `bash -n` passes for both scripts.
- Installer argument handling, absolute path normalization, dependency-manager
  detection, uninstall and `--purge` were exercised against temporary prefixes
  and a temporary `HOME`.
- The CMake install rules were verified with a staged `ninja install`: the
  binary, desktop entry, metainfo, icon and licence files land in the expected
  `bin/` and `share/` locations.
- The RPM helper's version check and tarball staging were reviewed; producing
  an RPM itself requires `rpmbuild`, which is not installed in this
  environment.

## Boundaries

- The installer builds from source. A prebuilt binary/AppImage bundle is not
  produced yet.
- Automatic dependency installation assumes the distribution repositories are
  configured; on Fedora, FFmpeg development packages come from RPM Fusion.
- The RPM spec targets Fedora/RHEL package names.

# Licensing and Release Artifacts

Date: 2026-12-04
Scope: publish the project under a real license and produce installable Linux
release artifacts.

## License

- `LICENSE` is now the full GNU Affero General Public License v3.0 only
  (`AGPL-3.0-only`).
- `LICENSE-COMMERCIAL.md` is an optional commercial-license template for
  organisations that need to distribute Veyra Studio in a proprietary product
  without the AGPL source-release obligations.
- `TRADEMARK.md` protects the Veyra name, logo and application identifier; forks
  must rename and rebrand.
- The RPM spec, AppStream metadata and README now declare `AGPL-3.0-only`.
- The install rules copy all three license/trademark files into
  `share/doc/veyra-studio`.

The AGPL is an open-source license and therefore permits copying. What it
prevents is copying the code into a proprietary product without releasing the
corresponding source. A license that forbids copying altogether would not be
open source; that is what the separate commercial license is for.

## Release artifacts

- `packaging/build-appimage.sh` builds a release binary, deploys Qt, QML and
  FFmpeg into an `AppDir`, and writes a single-file
  `VeyraStudio-<version>-<arch>.AppImage`.
- `packaging/build-portable.sh` turns the same `AppDir` into a relocatable
  `VeyraStudio-<version>-linux-<arch>.tar.gz` with a launcher script.
- `packaging/build-all.sh` builds the RPM, AppImage and portable tarball,
  copies them to `dist/`, and writes `SHA256SUMS`.
- `.github/workflows/release.yml` builds the RPM on Fedora and the
  AppImage/portable bundle on Ubuntu, then publishes them to the GitHub release
  for a `v*` tag.
- `.github/workflows/ci.yml` builds and runs the test suite on pushes and pull
  requests.

## Verification

- The RPM was built in a Fedora 45 container: `veyra-studio-0.1.0-1.fc45.x86_64.rpm`
  reports `AGPL-3.0-only` and contains the binary, desktop entry, metainfo,
  icon and all licence files.
- The release build was compiled in a clean Fedora 45 container with
  `ffmpeg-free-devel`.
- The AppImage and portable bundle were built from the same release binary and
  run on a real desktop session:
  - `VeyraStudio-0.1.0-x86_64.AppImage` (98 MB) started with
    `APPIMAGE_EXTRACT_AND_RUN=1`, loaded the QML interface and produced a
    1318x672 screenshot.
  - `VeyraStudio-0.1.0-linux-x86_64.tar.gz` (106 MB) was extracted outside the
    project tree and its `veyra-studio` launcher did the same.
  - `SHA256SUMS` lists all three artifacts.
- `packaging/build-appimage.sh` passes `NO_STRIP=1` because the binutils bundled
  in linuxdeploy cannot read `.relr.dyn` sections, names the staged icon after
  `Icon=com.veyra.Studio`, downloads the AppImage runtime explicitly and passes
  an absolute `--runtime-file`.
- Both packaging scripts read `VEYRA_APPDIR` instead of `APPDIR`; AppImage
  runtimes export `APPDIR`, which would otherwise point the build at the
  runtime mount point.
- The release workflow builds the AppImage on Ubuntu 24.04 with its Qt 6.4
  packages, keeping the glibc 2.39 baseline. The only Qt 6.5-only feature,
  `QtQuick.Effects`/`MultiEffect`, was replaced with `ColorOverlay` from the
  Qt5Compat GraphicalEffects module; the RPM declares `qt6-qt5compat` and the
  AppImage bundles the module. `build-appimage.sh` still honours `QT_ROOT_DIR`
  for CMake and `qmake` when a standalone Qt tree is used.
- `BeatAnalyzer.cpp` now casts the decoded frame planes to `const uint8_t **`
  for `swr_convert`, matching FFmpeg 6.1's signature and keeping the build
  portable across FFmpeg 6 and 9.
- The interface renders its icons with Qt's SVG image plugin. The executable
  links `Qt6::Svg` and `build-appimage.sh` copies `imageformats/libqsvg.so`
  into the bundle, because deployment tools only ship plugins that are linked
  or discovered explicitly and every icon was blank without it. The RPM and
  the source install list the matching `qt6-qtsvg`/`libqt6svg6` packages.

## Boundaries

- Release artifacts are x86_64 Linux only for now.
- AppImage builds need FUSE 2 to run on the target machine; the portable tarball
  and `APPIMAGE_EXTRACT_AND_RUN=1` cover systems without it.
- The commercial license is a template and must be signed before it replaces
  the AGPL for a customer.

