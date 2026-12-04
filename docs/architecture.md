# Architecture

Veyra Studio separates the editing core from the QML interface. QML never
touches files or models directly; it talks to one facade, `ApplicationController`.
The only additional document object QML sees is `Timeline`, which is exposed as
a property of the controller.

## Layers

```text
main.cpp
  └─ ApplicationContext
       ├─ SettingsService        QSettings-backed application preferences
       ├─ ProjectService         owns the current Project and disk I/O
       ├─ MediaProbeService      bounded async FFmpeg probing queue
       ├─ MediaCacheService      bounded async thumbnail/waveform cache
       ├─ RecentProjectsModel    persisted MRU list
       └─ ApplicationController  the only object exposed to QML as `App`

Project (core)
  ├─ ProjectSettings            validated canvas/timing values
  ├─ MediaBinModel              authoritative list of MediaAsset references
  └─ Timeline                   tracks, clips, view state, QUndoStack
       └─ TimelineClipModel     per-track clip list model

Render core (shared by preview and export)
  ├─ RenderPlan                 pure snapshot of what a frame contains
  ├─ RenderPlanner              resolves tracks/clips/transitions into a plan
  ├─ RenderSession              decoders + bounded frame cache + compositor
  ├─ FrameDecoder               reusable sequential/seekable FFmpeg decoder
  └─ CreativeEvaluator          shared text/transform/mask/effect evaluation

PlaybackEngine
  ├─ VideoDecodeThread          submits plans to a RenderSession on a worker
  └─ AudioMixThread             mix + ALSA write on a worker
       └─ AudioMixer            per-clip decode + speed resampling

ExportService
  └─ ExportJob                  renders the same plan and encodes with FFmpeg

ApplicationController
  ├─ MediaFilterModel           search proxy over the media bin
  └─ ExportService              real FFmpeg export of the shared plan
```

### Core document

`Project` is a non-destructive document. It owns stable identity, timestamps,
canvas settings, a media bin, and a `Timeline`. Media is referenced by absolute
path plus a UUID; files are never copied or modified.

`MediaAsset` stores display metadata and an `extraFields` JSON object. Unknown
per-asset keys survive a round trip.

`ProjectSettings` validates all values atomically. A failed update leaves the
previous values untouched. Pixel dimensions must be even and between 16 and
7680; frame rate must be finite and between 1 and 240 fps; audio sample rate
must be between 8 kHz and 384 kHz.

### Timeline

`Timeline` is a `QAbstractListModel` of `TimelineTrack` rows. Each track owns a
`TimelineClipModel`, a child list model with the track's clips. QML renders one
lane per track without filtering or rebuilding the whole timeline on every
change.

Timing rules:

- Timeline positions are integer frames at the project frame rate.
- Clip source ranges are microseconds. This keeps footage at a different frame
  rate mapped without accumulating drift.
- Clip duration in frames is derived from `(sourceOut - sourceIn) / speed`
  with a one-frame minimum.
- Conversion helpers (`timeMsToFrame`, `frameToTimeMs`, `timecode`) are shared
  by the UI and the engines.

Editing rules:

- Mutations run inside a transaction that snapshots the timeline document
  before and after the operation.
- `QUndoStack` stores those snapshots; undo/redo restores the full document and
  rebuilds clip models.
- Edits on locked tracks, with unknown IDs, or with empty/negative ranges are
  rejected without mutating state.
- Snapping considers clip edges on all tracks, the playhead, and frame zero.
- Default tracks are `Overlay` (V2), `Video 1` (V1), `Audio 1` (A1).

### Persistence

`ProjectService` validates a complete candidate document before installing it.
A malformed or unreadable file therefore cannot damage the project currently
open in the editor. Saves use `QSaveFile`, which writes a temporary file and
atomically replaces the target on commit.

Project files are indented JSON with `format: "veyra-project"` and
`version: 3`:

```json
{
  "format": "veyra-project",
  "version": 3,
  "project": {
    "id": "uuid",
    "name": "Untitled Project",
    "createdAt": "2026-12-03T12:00:00.000Z",
    "modifiedAt": "2026-12-03T12:00:00.000Z",
    "settings": {
      "width": 1080,
      "height": 1920,
      "frameRate": 30,
      "audioSampleRate": 48000
    },
    "media": [
      {
        "id": "uuid",
        "name": "clip.mp4",
        "path": "/absolute/path/clip.mp4",
        "mediaType": "video",
        "durationMs": 12500,
        "metadataReady": true
      }
    ],
    "timeline": {
      "version": 3,
      "playheadFrame": 0,
      "view": { "pixelsPerSecond": 80.0, "scrollX": 0.0 },
      "tracks": [
        {
          "id": "uuid",
          "name": "Video 1",
          "kind": "video",
          "visible": true,
          "muted": false,
          "locked": false,
          "clips": [
            {
              "id": "uuid",
              "assetId": "uuid",
              "startFrame": 0,
              "sourceInUs": 0,
              "sourceOutUs": 6000000,
              "speed": 1.0,
              "volume": 1.0,
              "enabled": true
            }
          ]
        }
      ]
    }
  }
}
```

The default project is a 1080 × 1920 portrait canvas at 30 fps with 48 kHz
audio, chosen for short-form editing.

Version rules:

- `kProjectFormatVersion = 3`, `kMinSupportedProjectFormatVersion = 1`.
- `kTimelineFormatVersion = 3`.
- A version 1 timeline is migrated on open: its opaque, empty container is
  replaced by the default track stack, and valid view zoom is carried forward.
  Version 2 documents are accepted and upgraded to the current version.
- A timeline or project newer than version 3 is refused with a clear error
  rather than partially interpreted.

Preservation rules:

- Unknown keys at the root, project, settings, media, asset-extra, track-extra,
  and timeline levels are retained on save.
- Media entries are retained even when the source file is missing; the runtime
  `fileExists` hint is recomputed and used to flag the item in the UI. A
  missing asset can be relinked to a new path without losing its clips.
- Media with audio that is placed on a video track is mixed from that video
  clip; no duplicate linked audio clip is created.

### Media probing and decoding

`FFmpegProbe` uses libavformat/libavcodec/libavutil directly. It opens the
container, reads stream metadata, and closes. It never decodes frames or loads
media payloads into memory. `MediaProbeService` runs probes on a two-thread
pool and emits results back on the owning thread.

`MediaDecode` extracts:

- a thumbnail from a representative frame, decoded and scaled with libswscale;
- a waveform from decoded PCM, reduced to peak buckets with libswresample.

`MediaCacheService` caches both under `QStandardPaths::CacheLocation`, keyed by
asset ID and a source fingerprint. It uses a bounded two-thread pool, coalesces
duplicate requests, and cancels stale work by generation. Failures are
non-fatal and reported to the UI.

### Playback

`PlaybackEngine` is the real-time playback path. It is constructed once by
`ApplicationContext`, bound to the open timeline and media bin, and exposed to
QML as `App.playback`.

- The timeline is resolved into a `RenderPlan` on the document thread. The
  video worker submits that immutable plan to a `RenderSession`, which decodes
  each active layer, applies its creative stack, resolves transitions, and
  composites bottom-first into the project canvas. Frames are emitted back to
  the UI thread; only the visible result is retained by the interface.
- The plan is shared with export, so the preview and the file draw the same
  layers, transitions, transforms, masks, text and effects.
- `RenderSession` keeps a byte-budgeted LRU cache of raw composited frames and
  one open `FrameDecoder` per source. Sequential playback reuses the decoder;
  seeks only reopen when the requested timestamp moves backwards or jumps far
  ahead.
- An audio worker owns an `AudioMixer` that mixes every audible source at the
  position — audio tracks and audio carried by video clips — decodes through
  FFmpeg, converts to stereo float, resamples clip speed, and writes to ALSA.
  ALSA is loaded at runtime (`libasound.so.2`), so builds do not require ALSA
  headers. The device stays open while playing: seeks update the live mixer
  and drop the queued device buffer instead of reopening ALSA.
- Queues are bounded by the playback position and a generation counter. Seek,
  stop, timeline edits, and quality changes invalidate in-flight work.
- Quality is Full, Half, or Quarter. Half is the default. Decode scale and
  composited canvas both follow the setting; paused refreshes use it too.
- While audio is active, position follows the sample the device is presenting
  (written samples minus `snd_pcm_delay`), so video follows the audible clock.
  Without audio it falls back to a monotonic elapsed-time clock.
- Audio-device failures set a visible non-fatal state; video continues.
- Frames are delivered through a Qt image provider (`image://preview`), not
  through a filesystem round trip.

#### Audio cleanup

`TimelineClip` carries `fadeInSeconds`, `fadeOutSeconds` and a 0–1
`noiseReduction` value. `RenderPlanner` copies them into every `AudioMixSource`,
so both `PlaybackEngine` and `ExportService` feed the same `AudioMixer`. The
mixer applies a second-order high-pass filter plus a smoothed downward
expander for noise reduction, then a linear fade envelope measured from the
clip's timeline edges. Because the envelope is computed from timeline frames,
trimming or moving a clip keeps the fades anchored to its visible start and end.
`Timeline::setClipFade` and `setClipNoiseReduction` are undoable transactions.

#### Captions

Captions live inside `CreativeClip`: a `QVector<CaptionCue>` with clip-local
frame ranges and a shared `TextLayer captionStyle`. `CreativeEvaluator` selects
the cue active at the current local frame and renders it through
`TextRenderer`, so captions follow trim, move, speed and export exactly like
other creative state. `CaptionService` extracts the clip's audible range to a
temporary WAV, runs a locally installed Whisper engine, and parses its SubRip
output. The same parser imports `.srt` files and the serializer exports them,
neither of which needs an engine. Engine discovery and missing-model messages
are explicit; no network download or fake transcription path exists.

### QML facade

`ApplicationController` exposes:

- `project`, `timelineModel`, `playback`, `exportService`, `settings`,
  `recentProjects`, and `mediaModel` objects
- read-only state such as `dirty`, `filePath`, `windowTitle`, `mediaCount`,
  `activeProbes`, `activeCacheJobs`, `previewRevision`, and `previewSource`
- invokable operations that return `QVariantMap` results containing `ok` and a
  human-readable `error` when applicable

Timeline commands are invoked on `Timeline` directly. Media insertion,
relinking, playback, caching, and export go through the controller so QML keeps
a single entry point. Export is exposed as `exportDefaults()`, `startExport()`
and `cancelExport()`; the service itself reports progress and completion.

Signals drive the interface: `projectChanged`, `dirtyChanged`,
`toastRequested`, `mediaCacheRevisionChanged`, `previewRevisionChanged`, and
the model notification signals. The controller is registered as the `App`
singleton; no service or file API leaks into QML.

### Rendering core

`RenderPlanner::build` is a pure function of the document and media bin. It
performs no decoding and no pixel work, so it is cheap enough to rebuild after
every edit. It emits:

- `RenderLayer` values in paint order, bottom-most first. Track index ordering
  follows the document (top track paints last).
- Resolved `RenderTransition` values inside the clip bounds. An incoming
  transition replays the previous clip's last frames as the outgoing side, so
  both pictures advance like a true overlap. An outgoing transition uses the
  next clip's first frame, because that clip restarts at the cut. When both
  sides define a transition at an adjacent cut, the incoming side owns it.
- `AudioMixSource` values for every audible clip, including audio carried by
  video clips.

`RenderSession::render(plan, frame, outputSize)` is the only compositor entry
point. It scales the plan canvas to the requested output size, draws each active
layer with `CreativeEvaluator`, applies transitions, and returns the frame. One
session belongs to one thread; the plan is immutable, so a second session can
render the same plan concurrently.

### Export

`ExportService` snapshots the document into a plan and hands it to an
`ExportJob` worker. The worker:

- opens a real FFmpeg output context and picks the first usable video encoder
  (`libx264`, `libopenh264`, `h264`, then `mpeg4`), reporting rejected
  candidates;
- encodes H.264 video and AAC audio, buffering audio into exact encoder frame
  sizes;
- writes to a temporary `*.veyra-part` file and renames atomically on success;
- reports progress, frame counts, encoding FPS and estimated remaining time;
- cancels cooperatively through an atomic flag and removes the partial file.

Export ranges (`startFrame`/`endFrame`), resolution, frame rate, quality
(CRF presets) and audio inclusion are validated before the worker starts.
MP4, MOV and MKV are supported; WebM requires an Opus encoder that this build
does not provide, so the service refuses it explicitly instead of writing a
broken file.

`ExportService::platformPresets()` is the single source of truth for the
YouTube, YouTube Shorts, TikTok, Instagram Reels and Instagram feed presets.
Each entry supplies a label, a human-readable detail line, width, height, frame
rate and quality. The export dialog applies the preset to the real fields and
falls back to Custom as soon as the user edits one of them, so a preset is a
shortcut rather than a separate export path.

#### Music library

`ApplicationController::musicLibrary()` scans the configured music directory
and the system music locations for audio files, returning name, path, folder
and size. `addMusicToTimeline()` imports the file if needed, probes its header
synchronously when the asynchronous probe has not finished yet, and places it
on the preferred audio track. If the playhead is inside an existing clip, the
new track is appended after that clip instead of silently covering it.

## Interface

The QML tree lives under `src/ui`:

- `Main.qml` composes the shell and owns application-level flows:
  unsaved-change prompts, file dialogs, global shortcuts, clip selection,
  startup restore, and the preview image source.
- `panels/` contains the top bar, media bin, preview, inspector, timeline, and
  status bar.
- `dialogs/` contains project creation, project settings, preferences, language,
  export, captions, music library, about, unsaved changes, and error
  presentation.
- `components/` contains reusable controls.
- `theme/Theme.qml` is a QML singleton with all design tokens: colors, spacing,
  radii, typography, control heights, and motion durations. Components do not
  hardcode colors. Nine theme keys select an accent family (violet, pink, blue,
  red or green) and a light or dark neutral palette; green currently ships a
  dark variant.
- `theme/I18n.qml` is a QML singleton that translates UI strings at runtime.
  Portuguese (Brazil) is the default language and English source strings are the
  fallback; the choice is stored in `SettingsService`.

### Library drag-and-drop and clip menus

`LibraryPanel` cards are drag sources. Media cards emit
`veyra-asset:<assetId>`; effects and filters emit `veyra-effect:<effectId>`;
transitions emit `veyra-transition:<type>|<in|out>`; text presets emit
`veyra-text:<json>`; templates emit `veyra-template:<presetId>`. Cards use
`Drag.Automatic` with an invisible proxy item as the drag target and
`preventStealing: true`, because a `DragHandler` inside a `GridView` loses the
gesture to the flickable.

`TimelinePanel` installs a lane-level `DropArea` for media insertion and a
clip-level `DropArea` for creative payloads. The clip target only accepts the
creative prefixes and routes them through `handleClipDrop`, so effects,
transitions, text and templates apply to the exact clip under the pointer.
Right-clicking a clip opens a context menu; effect, transition and text
submenus are separate menus positioned beside the parent item.

The UI uses bundled Inter and JetBrains Mono fonts from `resources/fonts`, and
all icons are original SVG assets in `resources/icons`. `Icon` tints the
monochrome SVGs at runtime with `Theme.iconColor` (via `ColorOverlay` from
Qt5Compat), so the
same assets are legible on both light and dark surfaces; icons placed on
accent-filled controls use `Theme.textOnAccent`.

### Preview interaction, full screen and audio

`PreviewPanel` receives the current `selectedClipId` from `Main.qml`. A canvas
`MouseArea` maps pointer positions to normalised project coordinates and calls
`App.setClipText` or `App.setClipTransform` on release, so text and transformed
layers can be placed by dragging on the video. The panel also exposes an
`Add text` action that enables a text layer on the selected clip. Single clicks
toggle playback and double-clicks request the full-screen surface.

`PreviewFullscreen.qml` is a separate `Window` bound to `App.previewSource`. It
owns its own auto-hiding transport, seek bar, master volume and exit shortcuts,
so full-screen playback does not disturb the editor layout.

`PlaybackEngine` owns `masterVolume` and forwards it to the audio thread, where
it is applied after the per-clip mix. Per-clip volume remains a timeline model
property and is exposed both in the inspector and in the clip context menu.
Timeline clips tile their cached thumbnail horizontally at the clip height
instead of stretching it, which keeps long clips sharp.

## Deliberate boundaries

The compositor is CPU-based (`QPainter`/`QImage`); the plan boundary is ready
for a GPU backend but no GPU backend is claimed. Timeline clips display one
representative thumbnail rather than a filmstrip. Blend modes beyond normal
alpha compositing are not implemented. WebM export is refused until an Opus
encoder is available. Paid or simulated features are not presented as working.
