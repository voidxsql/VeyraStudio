#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>

#include <optional>

namespace Veyra {

enum class MediaType {
    Unknown,
    Video,
    Audio,
    Image,
};

/// A media reference owned by a project. The struct deliberately contains no
/// pixel or audio data: assets are referenced by stable identifiers and the
/// file path is only a locator.
struct MediaAsset {
    QString id;
    QString name;
    QString filePath;
    MediaType type = MediaType::Unknown;
    qint64 durationMs = -1;   // -1 means unknown / not applicable
    int width = 0;
    int height = 0;
    double frameRate = 0.0;
    bool hasAudio = false;
    qint64 fileSize = -1;
    QString videoCodec;
    QString audioCodec;
    int audioSampleRate = 0;
    int audioChannels = 0;
    QDateTime addedAt;
    bool metadataReady = false;
    QString probeError;
    bool fileExists = true;   // runtime hint, recomputed when loaded/imported
    QJsonObject extraFields;  // unknown keys are preserved on save

    static MediaType typeFromKey(const QString &key);
    static QString typeKey(MediaType type);
    static QString typeLabel(MediaType type);
    static QString makeId();

    [[nodiscard]] QString typeKey() const { return typeKey(type); }
    [[nodiscard]] QString typeLabel() const { return typeLabel(type); }
    [[nodiscard]] QString durationLabel() const;
    [[nodiscard]] QString resolutionLabel() const;
    [[nodiscard]] QString frameRateLabel() const;
    [[nodiscard]] QString fileSizeLabel() const;
    [[nodiscard]] QString audioLabel() const;

    [[nodiscard]] QJsonObject toJson() const;
    static std::optional<MediaAsset> fromJson(const QJsonObject &json, QString *error);
};

bool isSupportedMediaExtension(const QString &suffix);
bool isImageExtension(const QString &suffix);
MediaType mediaTypeFromExtension(const QString &suffix);

} // namespace Veyra
