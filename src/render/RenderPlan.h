#pragma once

#include "core/MediaAsset.h"
#include "creative/CreativeTypes.h"
#include "services/AudioMixer.h"

#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>

#include <algorithm>
#include <optional>

namespace Veyra {

class MediaBinModel;
class Timeline;

/// One transition resolved onto the timeline. The partner is the clip that
/// supplies the other side of the picture. Keeping the partner as plain data
/// makes a plan a value snapshot: a render thread never touches the document.
struct RenderTransition {
    TransitionDef def;
    qint64 startFrame = 0;
    qint64 endFrame = 0; // exclusive
    bool hasPartner = false;
    QString partnerClipId;
    QString partnerPath;
    bool partnerImage = false;
    qint64 partnerStartFrame = 0;
    qint64 partnerEndFrame = 0; // exclusive
    qint64 partnerSourceInUs = 0;
    qint64 partnerSourceOutUs = 0;
    /// Incoming transitions replay the previous clip's last frames, which is
    /// what a true overlap would show. Outgoing transitions keep the next
    /// clip's first frame still, because that clip restarts at the cut.
    bool animatePartner = false;
    CreativeClip partnerCreative;

    /// Timeline frame of the partner shown at `frame`.
    [[nodiscard]] qint64 partnerFrameAt(qint64 frame) const
    {
        if (!hasPartner) {
            return 0;
        }
        if (!animatePartner) {
            return partnerStartFrame;
        }
        const qint64 span = std::max<qint64>(1, endFrame - startFrame);
        const qint64 partnerFrame = partnerEndFrame - span + (frame - startFrame);
        return std::clamp(partnerFrame, partnerStartFrame,
                          std::max(partnerStartFrame, partnerEndFrame - 1));
    }

    /// Clip-local frame for the partner's own creative animations.
    [[nodiscard]] double partnerLocalFrameAt(qint64 frame) const
    {
        return static_cast<double>(partnerFrameAt(frame) - partnerStartFrame);
    }

    [[nodiscard]] bool activeAt(qint64 frame) const
    {
        return !def.type.isEmpty() && def.durationFrames > 0.0 && frame >= startFrame
               && frame < endFrame;
    }
    [[nodiscard]] double progressAt(qint64 frame) const
    {
        const qint64 span = endFrame - startFrame;
        if (span <= 0) {
            return 1.0;
        }
        return std::clamp(static_cast<double>(frame - startFrame + 1) / span, 0.0, 1.0);
    }
};

/// One visual or audible clip, resolved from the document for rendering.
struct RenderLayer {
    QString clipId;
    QString assetId;
    QString name;
    QString path;
    MediaType mediaType = MediaType::Unknown;
    bool image = false;
    bool hasAudio = false;
    int trackIndex = 0;
    bool trackVisible = true;
    bool trackMuted = false;
    qint64 startFrame = 0;
    qint64 endFrame = 0; // exclusive
    qint64 sourceInUs = 0;
    qint64 sourceOutUs = 0;
    double speed = 1.0;
    double volume = 1.0;
    CreativeClip creative;
    std::optional<RenderTransition> transitionIn;
    std::optional<RenderTransition> transitionOut;

    [[nodiscard]] bool visual() const
    {
        return trackVisible && (mediaType == MediaType::Video || mediaType == MediaType::Image);
    }
    [[nodiscard]] bool activeAt(qint64 frame) const
    {
        return frame >= startFrame && frame < endFrame;
    }
    [[nodiscard]] qint64 durationFrames() const { return std::max<qint64>(1, endFrame - startFrame); }
};

/// A complete, immutable description of what a timeline renders. It is the
/// contract between the document and every consumer (preview, export, tests),
/// so the picture cannot drift between them.
struct RenderPlan {
    QSize canvas{1080, 1920};
    double fps = 30.0;
    qint64 durationFrames = 0;
    /// Visual layers in paint order: bottom-most first, top-most last.
    QVector<RenderLayer> layers;
    /// Every audible clip at the output sample rate.
    QVector<AudioMixSource> audio;
    QStringList warnings;

    [[nodiscard]] bool isEmpty() const { return layers.isEmpty() && audio.isEmpty(); }
    [[nodiscard]] QVector<const RenderLayer *> layersAt(qint64 frame) const;
    [[nodiscard]] const RenderLayer *layerById(const QString &clipId) const;
};

/// Resolves the live timeline into a value snapshot. It performs no decoding
/// and touches no pixels, so it is cheap enough to run on every edit.
class RenderPlanner
{
public:
    static RenderPlan build(const Timeline &timeline, const MediaBinModel &mediaBin,
                            const QSize &canvas);
};

} // namespace Veyra
