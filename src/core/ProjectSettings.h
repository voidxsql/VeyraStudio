#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>

namespace Veyra {

/// Validated, project-specific canvas and timing settings. Instances are owned
/// by a Project; QML reads them through read-only properties.
class ProjectSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int width READ width NOTIFY changed)
    Q_PROPERTY(int height READ height NOTIFY changed)
    Q_PROPERTY(double frameRate READ frameRate NOTIFY changed)
    Q_PROPERTY(int audioSampleRate READ audioSampleRate NOTIFY changed)
    Q_PROPERTY(QString resolutionLabel READ resolutionLabel NOTIFY changed)
    Q_PROPERTY(QString aspectRatioLabel READ aspectRatioLabel NOTIFY changed)
    Q_PROPERTY(QString frameRateLabel READ frameRateLabel NOTIFY changed)
    Q_PROPERTY(QString audioSampleRateLabel READ audioSampleRateLabel NOTIFY changed)
    Q_PROPERTY(QString summary READ summary NOTIFY changed)

public:
    explicit ProjectSettings(QObject *parent = nullptr);

    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }
    [[nodiscard]] double frameRate() const { return frameRate_; }
    [[nodiscard]] int audioSampleRate() const { return audioSampleRate_; }

    [[nodiscard]] QString resolutionLabel() const;
    [[nodiscard]] QString aspectRatioLabel() const;
    [[nodiscard]] QString frameRateLabel() const;
    [[nodiscard]] QString audioSampleRateLabel() const;
    [[nodiscard]] QString summary() const;

    /// Applies all settings atomically. On failure nothing is changed.
    bool apply(int width, int height, double frameRate, int audioSampleRate, QString *error);

    [[nodiscard]] QJsonObject toJson() const;
    bool applyJson(const QJsonObject &json, QString *error);

    static bool validateValues(int width, int height, double frameRate, int audioSampleRate,
                               QString *error);

signals:
    void changed();

private:
    int width_ = 1080;
    int height_ = 1920;
    double frameRate_ = 30.0;
    int audioSampleRate_ = 48000;
    QJsonObject extraFields_;
};

} // namespace Veyra
