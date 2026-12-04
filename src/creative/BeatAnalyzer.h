#pragma once

#include "CreativeTypes.h"

#include <QString>

namespace Veyra {

/// Offline audio analysis. Decodes the real audio stream and detects transient
/// onsets, then estimates a tempo from the onset envelope. It runs on a worker
/// thread owned by the controller, never on the UI thread.
class BeatAnalyzer
{
public:
    static BeatAnalysis analyze(const QString &filePath, double sensitivity,
                                QString *error = nullptr);
};

} // namespace Veyra
