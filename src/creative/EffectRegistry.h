#pragma once

#include "CreativeTypes.h"

#include <QVariantList>

namespace Veyra {

/// Stable catalogue of every effect the creative engine can process. The
/// identifiers are persisted in projects, so they must never change.
class EffectRegistry
{
public:
    static const QVector<EffectDefinition> &effects();
    static const EffectDefinition *find(const QString &effectId);
    static QStringList categories();
    static QVector<EffectDefinition> byCategory(const QString &category);
    static QVariantList catalog();

    /// Creates an instance with every parameter at its declared default.
    static EffectInstance create(const QString &effectId);
};

/// Parameter factories shared by the catalogue.
EffectParameterDef floatParameter(const QString &id, const QString &label,
                                  const QString &description, double minimum, double maximum,
                                  double defaultValue, double step = 0.01);
EffectParameterDef intParameter(const QString &id, const QString &label,
                                const QString &description, int minimum, int maximum,
                                int defaultValue);
EffectParameterDef boolParameter(const QString &id, const QString &label,
                                 const QString &description, bool defaultValue);
EffectParameterDef colorParameter(const QString &id, const QString &label,
                                  const QString &description, const QColor &defaultValue);
EffectParameterDef enumParameter(const QString &id, const QString &label,
                                 const QString &description, const QStringList &options,
                                 const QString &defaultValue);
EffectParameterDef pointParameter(const QString &id, const QString &label,
                                  const QString &description, double defaultX,
                                  double defaultY);

} // namespace Veyra
