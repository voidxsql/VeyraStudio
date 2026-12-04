#pragma once

#include "CreativeTypes.h"

#include <QVector>

namespace Veyra {

/// Versioned library of built-in creative presets. Presets are pure JSON so
/// user presets can live next to them in the same format; payload is a partial
/// CreativeClip document that is merged onto an existing clip.
class CreativePresets
{
public:
    static const QVector<CreativePreset> &builtIn();
    static QVector<CreativePreset> userPresets();
    static QVector<CreativePreset> all();
    static const CreativePreset *find(const QString &presetId);
    /// Merges the preset payload onto `creative` in place. Effects are appended
    /// (never duplicated by effect id), animation channels are merged, and
    /// whole-struct presets (speed/text/transform) replace their target.
    static void apply(CreativeClip &creative, const CreativePreset &preset);

    /// User presets are stored as one versioned JSON file per preset inside the
    /// application data directory, so they survive project changes and can be
    /// exported or imported as ordinary files.
    static QString userPresetDirectory();
    static bool saveUserPreset(const QString &name, const QString &category,
                               const QJsonObject &payload, QString *error = nullptr,
                               QString *createdId = nullptr);
    static bool deleteUserPreset(const QString &presetId, QString *error = nullptr);
    static bool exportPreset(const QString &presetId, const QString &filePath,
                             QString *error = nullptr);
    static bool importPreset(const QString &filePath, QString *error = nullptr,
                             QString *createdId = nullptr);
};

} // namespace Veyra
