#include "ProjectSettings.h"

#include <QJsonValue>
#include <QSet>

#include <cmath>
#include <numeric>

namespace Veyra {
namespace {

struct CommonRatio {
    double value;
    const char *label;
};

constexpr CommonRatio kCommonRatios[] = {
    {16.0 / 9.0, "16:9"}, {9.0 / 16.0, "9:16"}, {4.0 / 3.0, "4:3"},
    {3.0 / 4.0, "3:4"},   {1.0, "1:1"},         {21.0 / 9.0, "21:9"},
    {2.39, "2.39:1"},     {4.0 / 5.0, "4:5"},   {5.0 / 4.0, "5:4"},
    {2.0, "2:1"},         {1.0 / 2.0, "1:2"},
};

QString formatFrameRate(double value)
{
    QString text = QString::number(value, 'f', 3);
    while (text.endsWith(QLatin1Char('0'))) {
        text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    return text;
}

} // namespace

ProjectSettings::ProjectSettings(QObject *parent)
    : QObject(parent)
{
}

QString ProjectSettings::resolutionLabel() const
{
    return QStringLiteral("%1 × %2").arg(width_).arg(height_);
}

QString ProjectSettings::aspectRatioLabel() const
{
    if (width_ <= 0 || height_ <= 0) {
        return QStringLiteral("—");
    }
    const double ratio = static_cast<double>(width_) / static_cast<double>(height_);
    for (const auto &common : kCommonRatios) {
        if (std::abs(ratio - common.value) / common.value <= 0.015) {
            return QString::fromLatin1(common.label);
        }
    }
    const int divisor = std::gcd(width_, height_);
    if (divisor > 1) {
        return QStringLiteral("%1:%2").arg(width_ / divisor).arg(height_ / divisor);
    }
    return QStringLiteral("%1:1").arg(QString::number(ratio, 'f', 2));
}

QString ProjectSettings::frameRateLabel() const
{
    return formatFrameRate(frameRate_) + QStringLiteral(" fps");
}

QString ProjectSettings::audioSampleRateLabel() const
{
    return QStringLiteral("%1 kHz").arg(audioSampleRate_ / 1000.0, 0, 'f', 1);
}

QString ProjectSettings::summary() const
{
    return QStringLiteral("%1 · %2 · %3")
        .arg(resolutionLabel(), frameRateLabel(), audioSampleRateLabel());
}

bool ProjectSettings::validateValues(int width, int height, double frameRate, int audioSampleRate,
                                     QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (width < 16 || width > 7680 || height < 16 || height > 7680) {
        return fail(QStringLiteral("Resolution must be between 16 and 7680 pixels per side."));
    }
    if ((width % 2) != 0 || (height % 2) != 0) {
        return fail(QStringLiteral("Resolution width and height must be even numbers."));
    }
    if (!std::isfinite(frameRate) || frameRate < 1.0 || frameRate > 240.0) {
        return fail(QStringLiteral("Frame rate must be between 1 and 240 fps."));
    }
    if (audioSampleRate < 8000 || audioSampleRate > 384000) {
        return fail(QStringLiteral("Audio sample rate must be between 8 kHz and 384 kHz."));
    }
    return true;
}

bool ProjectSettings::apply(int width, int height, double frameRate, int audioSampleRate,
                            QString *error)
{
    if (!validateValues(width, height, frameRate, audioSampleRate, error)) {
        return false;
    }
    if (width == width_ && height == height_ && qFuzzyCompare(frameRate_, frameRate)
        && audioSampleRate == audioSampleRate_) {
        return true;
    }

    width_ = width;
    height_ = height;
    frameRate_ = frameRate;
    audioSampleRate_ = audioSampleRate;
    emit changed();
    return true;
}

QJsonObject ProjectSettings::toJson() const
{
    QJsonObject json = extraFields_;
    json.insert(QStringLiteral("width"), width_);
    json.insert(QStringLiteral("height"), height_);
    json.insert(QStringLiteral("frameRate"), frameRate_);
    json.insert(QStringLiteral("audioSampleRate"), audioSampleRate_);
    return json;
}

bool ProjectSettings::applyJson(const QJsonObject &json, QString *error)
{
    const QJsonValue widthValue = json.value(QStringLiteral("width"));
    const QJsonValue heightValue = json.value(QStringLiteral("height"));
    const QJsonValue frameRateValue = json.value(QStringLiteral("frameRate"));
    const QJsonValue sampleRateValue = json.value(QStringLiteral("audioSampleRate"));

    if (!widthValue.isDouble() || !heightValue.isDouble() || !frameRateValue.isDouble()
        || !sampleRateValue.isDouble()) {
        if (error) {
            *error = QStringLiteral("Project settings are missing a resolution, frame rate, "
                                    "or audio sample rate.");
        }
        return false;
    }

    const int width = widthValue.toInt();
    const int height = heightValue.toInt();
    const double frameRate = frameRateValue.toDouble();
    const int sampleRate = sampleRateValue.toInt();

    if (widthValue.toDouble() != width || heightValue.toDouble() != height
        || sampleRateValue.toDouble() != sampleRate) {
        if (error) {
            *error = QStringLiteral("Project settings contain non-integer pixel or sample values.");
        }
        return false;
    }

    if (!apply(width, height, frameRate, sampleRate, error)) {
        return false;
    }

    static const QSet<QString> knownKeys = {
        QStringLiteral("width"),
        QStringLiteral("height"),
        QStringLiteral("frameRate"),
        QStringLiteral("audioSampleRate"),
    };
    QJsonObject extra;
    for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
        if (!knownKeys.contains(it.key())) {
            extra.insert(it.key(), it.value());
        }
    }
    extraFields_ = extra;
    return true;
}

} // namespace Veyra
