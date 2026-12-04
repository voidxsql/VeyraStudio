#include "RenderPlan.h"

#include "models/MediaBinModel.h"
#include "models/TimelineModel.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Veyra {
namespace {

qint64 transitionFrames(const TransitionDef &def, qint64 available)
{
    if (def.type.isEmpty() || def.durationFrames < 0.5 || available <= 0) {
        return 0;
    }
    return std::clamp<qint64>(static_cast<qint64>(std::llround(def.durationFrames)), 1, available);
}

RenderTransition makeTransition(const TransitionDef &def, qint64 start, qint64 duration,
                                const TimelineClip &partner, const Timeline &timeline,
                                bool animatePartner)
{
    RenderTransition transition;
    transition.def = def;
    transition.startFrame = start;
    transition.endFrame = start + duration;
    transition.hasPartner = true;
    transition.partnerClipId = partner.id;
    transition.partnerStartFrame = partner.startFrame;
    transition.partnerEndFrame = timeline.clipEndFrame(partner);
    transition.partnerSourceInUs = partner.sourceInUs;
    transition.partnerSourceOutUs = partner.sourceOutUs;
    transition.animatePartner = animatePartner;
    transition.partnerCreative = partner.creative;
    return transition;
}

} // namespace

QVector<const RenderLayer *> RenderPlan::layersAt(qint64 frame) const
{
    QVector<const RenderLayer *> result;
    result.reserve(layers.size());
    for (const RenderLayer &layer : layers) {
        if (layer.visual() && layer.activeAt(frame)) {
            result.append(&layer);
        }
    }
    return result;
}

const RenderLayer *RenderPlan::layerById(const QString &clipId) const
{
    for (const RenderLayer &layer : layers) {
        if (layer.clipId == clipId) {
            return &layer;
        }
    }
    return nullptr;
}

RenderPlan RenderPlanner::build(const Timeline &timeline, const MediaBinModel &mediaBin,
                                const QSize &canvas)
{
    RenderPlan plan;
    plan.canvas = canvas.isValid() && !canvas.isEmpty() ? canvas : QSize(1080, 1920);
    plan.fps = timeline.fps() > 0.0 ? timeline.fps() : 30.0;
    plan.durationFrames = timeline.durationFrames();

    const auto &tracks = timeline.tracks();
    for (int trackIndex = 0; trackIndex < tracks.size(); ++trackIndex) {
        const TimelineTrack &track = tracks.at(trackIndex);
        if (!track.clips) {
            continue;
        }
        QList<TimelineClip> clips = track.clips->clips();
        std::sort(clips.begin(), clips.end(), [](const TimelineClip &a, const TimelineClip &b) {
            if (a.startFrame != b.startFrame) {
                return a.startFrame < b.startFrame;
            }
            return a.id < b.id;
        });

        QVector<bool> hasIncoming(clips.size(), false);
        for (int i = 0; i < clips.size(); ++i) {
            const TimelineClip &clip = clips.at(i);
            const auto asset = mediaBin.assetById(clip.assetId);
            if (!asset.has_value() || !asset->fileExists || !clip.enabled) {
                continue;
            }
            if (clip.creative.transitionIn.type.isEmpty()
                || clip.creative.transitionIn.durationFrames < 0.5) {
                continue;
            }
            // Any clip may carry an incoming transition. Adjacency decides
            // whether it blends with the previous clip or from black, so a
            // transition after a gap still fades in.
            hasIncoming[i] = true;
        }

        for (int i = 0; i < clips.size(); ++i) {
            const TimelineClip &clip = clips.at(i);
            if (!clip.enabled) {
                continue;
            }
            const auto asset = mediaBin.assetById(clip.assetId);
            if (!asset.has_value()) {
                plan.warnings.append(
                    QStringLiteral("Clip %1 references missing media %2")
                        .arg(clip.id, clip.assetId));
                continue;
            }
            if (!asset->fileExists) {
                plan.warnings.append(QStringLiteral("Media file is missing: %1").arg(asset->filePath));
                continue;
            }

            const qint64 endFrame = timeline.clipEndFrame(clip);
            if (endFrame <= clip.startFrame) {
                continue;
            }
            const bool isImage = asset->type == MediaType::Image;
            const bool isVideo = asset->type == MediaType::Video || isImage;
            const double effectiveSpeed = timeline.effectiveClipSpeed(clip);

            if (isVideo && track.kind == TrackKind::Video) {
                RenderLayer layer;
                layer.clipId = clip.id;
                layer.assetId = clip.assetId;
                layer.name = asset->name;
                layer.path = asset->filePath;
                layer.mediaType = asset->type;
                layer.image = isImage;
                layer.hasAudio = asset->hasAudio;
                layer.trackIndex = trackIndex;
                layer.trackVisible = track.visible;
                layer.trackMuted = track.muted;
                layer.startFrame = clip.startFrame;
                layer.endFrame = endFrame;
                layer.sourceInUs = clip.sourceInUs;
                layer.sourceOutUs = clip.sourceOutUs;
                layer.speed = effectiveSpeed;
                layer.volume = clip.volume;
                layer.creative = clip.creative;

                const qint64 layerDuration = endFrame - clip.startFrame;

                // Incoming transition: the previous clip's last frames are
                // the outgoing side. It plays inside the incoming clip's
                // opening, so both pictures advance like a real overlap. The
                // first clip of a track has no partner, so it transitions
                // from black; the same path handles a gap before the clip.
                if (hasIncoming.at(i)) {
                    if (i == 0) {
                        const qint64 duration =
                            transitionFrames(clip.creative.transitionIn, layerDuration);
                        if (duration > 0) {
                            RenderTransition transition;
                            transition.def = clip.creative.transitionIn;
                            transition.startFrame = clip.startFrame;
                            transition.endFrame = clip.startFrame + duration;
                            layer.transitionIn = transition;
                        }
                    } else {
                        const TimelineClip &previous = clips.at(i - 1);
                        const auto previousAsset = mediaBin.assetById(previous.assetId);
                        const qint64 previousEnd = timeline.clipEndFrame(previous);
                        const bool adjacent = previousAsset.has_value()
                                              && previousAsset->fileExists
                                              && std::llabs(previousEnd - clip.startFrame) <= 1;
                        const qint64 available =
                            adjacent
                                ? std::min(layerDuration, timeline.clipDurationFrames(previous))
                                : layerDuration;
                        const qint64 duration =
                            transitionFrames(clip.creative.transitionIn, available);
                        if (duration > 0) {
                            if (adjacent) {
                                layer.transitionIn =
                                    makeTransition(clip.creative.transitionIn, clip.startFrame,
                                                   duration, previous, timeline, true);
                                if (previousAsset.has_value()) {
                                    layer.transitionIn->partnerPath = previousAsset->filePath;
                                    layer.transitionIn->partnerImage =
                                        previousAsset->type == MediaType::Image;
                                }
                            } else {
                                RenderTransition transition;
                                transition.def = clip.creative.transitionIn;
                                transition.startFrame = clip.startFrame;
                                transition.endFrame = clip.startFrame + duration;
                                layer.transitionIn = transition;
                            }
                        }
                    }
                }

                // Outgoing transition: the next clip's first frame is the
                // incoming side. When the next clip is adjacent and already
                // brings an incoming transition, that one owns the cut; a
                // gap means the two transitions are separate, so both play.
                if (clip.creative.transitionOut.type.isEmpty() == false
                    && clip.creative.transitionOut.durationFrames >= 0.5) {
                    const bool nextAdjacent =
                        i + 1 < clips.size()
                        && std::llabs(clips.at(i + 1).startFrame - endFrame) <= 1;
                    const bool nextOwnsCut = nextAdjacent && hasIncoming.at(i + 1);
                    if (!nextOwnsCut) {
                        const bool hasNext = i + 1 < clips.size();
                        qint64 available = layerDuration;
                        if (hasNext) {
                            const TimelineClip &next = clips.at(i + 1);
                            const qint64 nextStart = next.startFrame;
                            const bool adjacent = std::llabs(nextStart - endFrame) <= 1;
                            if (adjacent) {
                                available = std::min(layerDuration,
                                                     timeline.clipDurationFrames(next));
                            }
                        }
                        const qint64 duration =
                            transitionFrames(clip.creative.transitionOut, available);
                        if (duration > 0) {
                            if (hasNext
                                && std::llabs(clips.at(i + 1).startFrame - endFrame) <= 1) {
                                const TimelineClip &next = clips.at(i + 1);
                                layer.transitionOut =
                                    makeTransition(clip.creative.transitionOut,
                                                   endFrame - duration, duration, next, timeline,
                                                   false);
                                const auto nextAsset = mediaBin.assetById(next.assetId);
                                if (nextAsset.has_value()) {
                                    layer.transitionOut->partnerPath = nextAsset->filePath;
                                    layer.transitionOut->partnerImage =
                                        nextAsset->type == MediaType::Image;
                                }
                            } else {
                                RenderTransition transition;
                                transition.def = clip.creative.transitionOut;
                                transition.startFrame = endFrame - duration;
                                transition.endFrame = endFrame;
                                layer.transitionOut = transition;
                            }
                        }
                    }
                }

                plan.layers.append(layer);
            }

            const bool audible = asset->hasAudio || asset->type == MediaType::Audio;
            if (audible && !track.muted) {
                plan.audio.append({clip.id, asset->filePath, clip.startFrame, endFrame,
                                   clip.sourceInUs, clip.sourceOutUs, effectiveSpeed,
                                   clip.volume, clip.fadeInSeconds, clip.fadeOutSeconds,
                                   clip.noiseReduction});
            }
        }
    }

    // The document stores tracks top-first. Rendering paints bottom-first, so
    // the top track lands last. Within a track, later clips paint over earlier
    // ones when they overlap.
    std::stable_sort(plan.layers.begin(), plan.layers.end(),
                     [](const RenderLayer &a, const RenderLayer &b) {
                         if (a.trackIndex != b.trackIndex) {
                             return a.trackIndex > b.trackIndex;
                         }
                         return a.startFrame < b.startFrame;
                     });

    if (plan.durationFrames <= 0) {
        for (const RenderLayer &layer : plan.layers) {
            plan.durationFrames = std::max(plan.durationFrames, layer.endFrame);
        }
    }
    return plan;
}

} // namespace Veyra
