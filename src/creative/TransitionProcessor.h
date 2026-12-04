#pragma once

#include "CreativeTypes.h"

#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>

namespace Veyra {

/// Real frame compositing for every transition type. Both preview and export
/// call composite(); the transition is never a decorative overlay.
class TransitionProcessor
{
public:
    static QStringList types();
    static QString label(const QString &type);
    /// `progress` is 0 at the start of the transition and 1 at the end.
    /// `previous` may be null when there is no outgoing clip; fade/dip types
    /// then use a black or white base.
    static QImage composite(const QImage &current, const QImage &previous,
                            const TransitionDef &transition, double progress,
                            const QSize &canvas);

    /// The same transition seen from the outgoing side: progress 0 is the
    /// outgoing clip and progress 1 is the incoming clip (or black when there
    /// is none). Fade types keep their authored direction.
    static QImage compositeOutgoing(const QImage &outgoing, const QImage &incoming,
                                    const TransitionDef &transition, double progress,
                                    const QSize &canvas);
};

} // namespace Veyra
