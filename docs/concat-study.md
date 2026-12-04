# Concat study and Veyra's independent implementation

Veyra's render core was designed after a close study of
[Concat](https://github.com/jub0t/Concat), a Rust/Slint editor licensed
AGPL-3.0-or-later. This document records what was learned, what was adopted as
an idea, and what was implemented independently. **No Concat source code was
copied into Veyra.** Concat is used as a technical reference only; Veyra remains
its own C++20/Qt/FFmpeg codebase under its existing license.

## Why Concat was worth studying

Concat separates the question "what is on screen" from "how pixels are
produced". Its `FramePlan` is a pure value description of a frame — layer media,
source timestamp, placement, opacity, blend, resolved effect chain, mask,
transition and treatment — built by the model and consumed by either a CPU or a
GPU compositor. Because the plan is pure data, preview, export, tests and the
GPU path all describe the same frame the same way.

That single idea is the largest architectural improvement available to Veyra.
Veyra previously had one playback path that decoded and composited inside
`PlaybackEngine`, and no export path at all. Any second consumer (export, a
future GPU compositor, a thumbnail strip) would have had to duplicate the
decode/composite logic and would eventually drift from the preview.

## Comparison

| System | Concat | Veyra before | Veyra now |
| --- | --- | --- | --- |
| Frame contract | `FramePlan`, pure data, CPU/GPU consumers | none; decode+composite inline | `RenderPlan`, pure data, shared by preview, export and tests |
| Compositor | CPU reference + wgpu GPU | single topmost video track | CPU multi-track alpha compositor over a plan |
| Decode reuse | media feed keeps decoders alive | one decoder per playback run | `FrameDecoder` keeps container/codec open, seeks only when needed |
| Frame memory | explicit GPU/CPU budgets, memory report | only the visible frame | bounded LRU raw-frame cache with byte budget and stats |
| Transitions | resolved into overlaps/opacity before rendering | preview-only, partly duplicated | resolved into plan transitions with partner clip data |
| Export | engine-owned, GPU/CPU, audio filtergraph | none | real FFmpeg H.264/AAC export from the same plan |
| Scheduling | `concat-sched` bounded work queues | generation counter, no shared scheduler | generation counter + one worker per consumer; plan is immutable |
| Audio | planned filtergraph, single pass | live ALSA mixer | live ALSA mixer and export mixer share `AudioMixSource` |
| Effects | catalogue + shader/CPU evaluators | CPU effects already present | one `CreativeEvaluator` used by preview and export |
| Project model | typed document + versioned format | typed document + versioned JSON | preserved; no format change required |

## What was adopted conceptually

- **A pure frame plan as the contract.** `RenderPlan` / `RenderLayer` /
  `RenderTransition` are plain structs. They contain no pointers to the live
  document, so a worker thread can render a snapshot without locks.
- **Bottom-first layer ordering.** Tracks are stored top-first in the document;
  the planner emits layers bottom-first so the compositor simply paints in
  order. This matches how Concat describes layer order.
- **Transitions as resolved data.** A transition becomes a frame range plus a
  partner clip snapshot (path, source range, creative state, timing). The
  compositor never looks up neighbouring clips. Incoming transitions map each
  transition frame onto the previous clip's last frames, so the outgoing side
  advances instead of freezing; outgoing transitions hold the next clip's
  first frame because that clip restarts at the cut.
- **Bounded raw-frame caching.** Concat reports and budgets memory; Veyra's
  `RenderSession` keeps a byte-budgeted LRU of composited-canvas frames and
  evicts the least recently used entry.
- **Export is another consumer of the plan.** The export job builds one plan on
  the document thread, then renders and encodes on a worker. Preview and export
  cannot disagree about ordering, transforms, effects or transitions.
- **Explicit encoder capability handling.** Concat probes hardware encoders and
  falls back. Veyra probes a candidate list (`libx264` → `libopenh264` → `h264`
  → `mpeg4`) and reports why each candidate was rejected instead of silently
  producing a broken file.

## What was deliberately done differently

- **C++/Qt value types instead of Rust ownership.** Plans are `QVector`-based
  value snapshots copied into worker jobs. This is idiomatic for Qt and keeps
  the threading model simple.
- **CPU compositor first.** Concat ships a CPU reference and a large wgpu
  backend. Veyra's current compositor is a correct CPU implementation using
  `QPainter`/`QImage`; the plan boundary leaves room for a GPU backend without
  changing callers. A GPU backend is not claimed until it exists.
- **No AGPL code, no shared crates.** The implementation was written against
  the same public FFmpeg and Qt APIs Veyra already used. Function names,
  structures and algorithms follow Veyra's own conventions.
- **Project compatibility.** The `.veyra` format is untouched. Render plans are
  derived at runtime, never persisted.

## Interface study

Concat's editor is a creation workspace rather than a settings dialog. The
parts that shaped Veyra's redesign:

| Surface | Concat | Veyra now |
| --- | --- | --- |
| Left panel | library rail (Media, Text, Transitions, Effects, Filters, Templates) over a media grid with category filters | `LibraryPanel` with the same six modes, a thumbnail card grid, type chips, drag/double-click insertion and draggable creative cards |
| Top bar | brand and text menus, centred project name with saved state, prominent Export | brand and File/Edit/View/Help menus, centred project name with saved/unsaved state, Import/Export and full screen |
| Preview | header with resolution/fps, large canvas, timecode and transport | same hierarchy plus safe-area guides, a scrub bar and click-to-play |
| Timeline | timeline tabs, grouped tools, colourful clips, track controls | "Main" tab with add-track, grouped tools, blue/teal/green clips with type stripes, existing fx/T/M/S badges, and a real clip context menu |
| Inspector | segmented text/effects tabs and collapsible groups | section chips that jump to Timing, Speed, Effects, Transform, Text, Mask, Beats and Keys |

Beyond layout, the interface adopts two interaction ideas: creative payloads
can be dragged from the library directly onto a clip (effects, filters,
transitions, text presets and templates), and a clip's right-click menu exposes
split, duplicate, enable/disable, add effect, add transition, add text, delete
and ripple delete. Both operate on the real document model, not on a preview
copy.

The implementation uses Veyra's existing `Theme` tokens and Qt Quick
components. Concat's screenshots were used as a layout reference only; no QML,
icons, colours or assets were copied.

## Implementation map

| File | Responsibility |
| --- | --- |
| `src/render/RenderPlan.h/.cpp` | Plan value types and `RenderPlanner::build` |
| `src/render/FrameDecoder.h/.cpp` | Reusable FFmpeg decoder with seek/sequential decode |
| `src/render/CreativeEvaluator.h/.cpp` | Shared text/transform/mask/effect evaluation |
| `src/render/TimelineRenderer.h/.cpp` | `RenderSession`, LRU cache, compositing |
| `src/services/PlaybackEngine.*` | Preview consumer: pacing, ALSA, plan submission |
| `src/services/ExportService.*` | Export consumer: render + encode + progress/cancel |
| `src/creative/TransitionProcessor.*` | Transition pixel math used by the compositor |

## Licence position

Concat is AGPL-3.0-or-later. Veyra studied its architecture and public
documentation and implemented equivalent mechanisms independently in C++. The
repository contains no Concat source, headers, generated files, or assets. If a
future change does incorporate any Concat-derived code, it must be marked and
the AGPL obligations must be satisfied; this document should be updated at that
time.
