#include "MediaAsset.h"

#include <QFileInfo>
#include <QJsonValue>
#include <QLocale>
#include <QSet>
#include <QUuid>

#include <cmath>

namespace Veyra {
namespace {

const QStringList kVideoSuffixes = {
    QStringLiteral("mp4"),  QStringLiteral("mov"),  QStringLiteral("mkv"),
    QStringLiteral("webm"), QStringLiteral("avi"),  QStringLiteral("m4v"),
    QStringLiteral("mpg"),  QStringLiteral("mpeg"), QStringLiteral("mts"),
    QStringLiteral("m2ts"), QStringLiteral("3gp"),  QStringLiteral("ogv"),
    QStringLiteral("flv"),  QStringLiteral("wmv"),  QStringLiteral("ts"),
};

const QStringList kAudioSuffixes = {
    QStringLiteral("mp3"),  QStringLiteral("wav"),  QStringLiteral("flac"),
    QStringLiteral("aac"),  QStringLiteral("m4a"),  QStringLiteral("ogg"),
    QStringLiteral("opus"), QStringLiteral("wma"),  QStringLiteral("aiff"),
    QStringLiteral("aif"),  QStringLiteral("alac"), QStringLiteral("oga"),
};

const QStringList kImageSuffixes = {
    QStringLiteral("png"),  QStringLiteral("jpg"),  QStringLiteral("jpeg"),
    QStringLiteral("webp"), QStringLiteral("bmp"),  QStringLiteral("tif"),
    QStringLiteral("tiff"), QStringLiteral("avif"), QStringLiteral("heic"),
    QStringLiteral("heif"), QStringLiteral("gif"),
};

QString trimTrailingZeros(QString value)
{
    while (value.endsWith(QLatin1Char('0'))) {
        value.chop(1);
    }
    if (value.endsWith(QLatin1Char('.'))) {
        value.chop(1);
    }
    return value;
}

QJsonObject withoutKeys(const QJsonObject &source, const QSet<QString> &known)
{
    QJsonObject result;
    for (auto it = source.constBegin(); it != source.constEnd(); ++it) {
        if (!known.contains(it.key())) {
            result.insert(it.key(), it.value());
        }
    }
    return result;
}

} // namespace

MediaType MediaAsset::typeFromKey(const QString &key)
{
    if (key == QLatin1String("video")) {
        return MediaType::Video;
    }
    if (key == QLatin1String("audio")) {
        return MediaType::Audio;
    }
    if (key == QLatin1String("image")) {
        return MediaType::Image;
    }
    return MediaType::Unknown;
}

QString MediaAsset::typeKey(MediaType type)
{
    switch (type) {
    case MediaType::Video:
        return QStringLiteral("video");
    case MediaType::Audio:
        return QStringLiteral("audio");
    case MediaType::Image:
        return QStringLiteral("image");
    case MediaType::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

QString MediaAsset::typeLabel(MediaType type)
{
    switch (type) {
    case MediaType::Video:
        return QStringLiteral("Video");
    case MediaType::Audio:
        return QStringLiteral("Audio");
    case MediaType::Image:
        return QStringLiteral("Image");
    case MediaType::Unknown:
        break;
    }
    return QStringLiteral("Media");
}

QString MediaAsset::makeId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString MediaAsset::durationLabel() const
{
    if (type == MediaType::Image) {
        return QStringLiteral("Still");
    }
    if (durationMs < 0) {
        return QStringLiteral("—");
    }
    qint64 total = durationMs;
    const int milliseconds = static_cast<int>(total % 1000);
    total /= 1000;
    const int seconds = static_cast<int>(total % 60);
    total /= 60;
    const int minutes = static_cast<int>(total % 60);
    const qint64 hours = total / 60;

    if (hours > 0) {
        return QStringLiteral("%1:%2:%3.%4")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'))
            .arg(milliseconds, 3, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2.%3")
        .arg(minutes)
        .arg(seconds, 2, 10, QLatin1Char('0'))
        .arg(milliseconds, 3, 10, QLatin1Char('0'));
}

QString MediaAsset::resolutionLabel() const
{
    if (width <= 0 || height <= 0) {
        return QStringLiteral("—");
    }
    return QStringLiteral("%1 × %2").arg(width).arg(height);
}

QString MediaAsset::frameRateLabel() const
{
    if (frameRate <= 0.0) {
        return QStringLiteral("—");
    }
    const double rounded = std::round(frameRate * 1000.0) / 1000.0;
    QString number = QString::number(rounded, 'f', 3);
    number = trimTrailingZeros(number);
    return number + QStringLiteral(" fps");
}

QString MediaAsset::fileSizeLabel() const
{
    if (fileSize < 0) {
        return QStringLiteral("—");
    }
    return QLocale::system().formattedDataSize(fileSize, 2, QLocale::DataSizeTraditionalFormat);
}

QString MediaAsset::audioLabel() const
{
    if (!hasAudio) {
        return QStringLiteral("None");
    }
    QString label = audioCodec.isEmpty() ? QStringLiteral("Audio") : audioCodec;
    if (audioSampleRate > 0) {
        label += QStringLiteral(" · %1 kHz").arg(audioSampleRate / 1000.0, 0, 'f', 1);
    }
    if (audioChannels == 1) {
        label += QStringLiteral(" · Mono");
    } else if (audioChannels == 2) {
        label += QStringLiteral(" · Stereo");
    }
    return label;
}

QJsonObject MediaAsset::toJson() const
{
    QJsonObject json = extraFields;
    json.insert(QStringLiteral("id"), id);
    json.insert(QStringLiteral("name"), name);
    json.insert(QStringLiteral("path"), filePath);
    json.insert(QStringLiteral("mediaType"), typeKey());
    json.insert(QStringLiteral("durationMs"), durationMs);
    json.insert(QStringLiteral("width"), width);
    json.insert(QStringLiteral("height"), height);
    json.insert(QStringLiteral("frameRate"), frameRate);
    json.insert(QStringLiteral("hasAudio"), hasAudio);
    json.insert(QStringLiteral("fileSize"), fileSize);
    json.insert(QStringLiteral("videoCodec"), videoCodec);
    json.insert(QStringLiteral("audioCodec"), audioCodec);
    json.insert(QStringLiteral("audioSampleRate"), audioSampleRate);
    json.insert(QStringLiteral("audioChannels"), audioChannels);
    json.insert(QStringLiteral("addedAt"),
                addedAt.isValid() ? addedAt.toUTC().toString(Qt::ISODateWithMs)
                                  : QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    json.insert(QStringLiteral("metadataReady"), metadataReady);
    json.insert(QStringLiteral("probeError"), probeError);
    return json;
}

std::optional<MediaAsset> MediaAsset::fromJson(const QJsonObject &json, QString *error)
{
    auto fail = [error](const QString &message) -> std::optional<MediaAsset> {
        if (error) {
            *error = message;
        }
        return std::nullopt;
    };

    const QString id = json.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) {
        return fail(QStringLiteral("A media asset is missing its stable identifier."));
    }
    if (QUuid::fromString(id).isNull()) {
        return fail(QStringLiteral("Media asset identifier “%1” is not a valid UUID.").arg(id));
    }

    const QString name = json.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty()) {
        return fail(QStringLiteral("Media asset “%1” has an empty name.").arg(id));
    }

    const QString path = json.value(QStringLiteral("path")).toString();
    if (path.isEmpty()) {
        return fail(QStringLiteral("Media asset “%1” has no file path.").arg(name));
    }

    const QString typeValue = json.value(QStringLiteral("mediaType")).toString();
    const MediaType type = typeFromKey(typeValue);
    if (!typeValue.isEmpty() && type == MediaType::Unknown
        && typeValue != QLatin1String("unknown")) {
        return fail(QStringLiteral("Media asset “%1” has an unsupported media type “%2”.")
                        .arg(name, typeValue));
    }

    const auto integer = [&json](const QString &key, qint64 fallback) -> qint64 {
        const QJsonValue value = json.value(key);
        return value.isDouble() ? static_cast<qint64>(value.toDouble()) : fallback;
    };

    MediaAsset asset;
    asset.id = id;
    asset.name = name;
    asset.filePath = path;
    asset.type = type;
    asset.durationMs = integer(QStringLiteral("durationMs"), -1);
    asset.width = static_cast<int>(integer(QStringLiteral("width"), 0));
    asset.height = static_cast<int>(integer(QStringLiteral("height"), 0));
    asset.frameRate = json.value(QStringLiteral("frameRate")).toDouble(0.0);
    asset.hasAudio = json.value(QStringLiteral("hasAudio")).toBool(false);
    asset.fileSize = integer(QStringLiteral("fileSize"), -1);
    asset.videoCodec = json.value(QStringLiteral("videoCodec")).toString();
    asset.audioCodec = json.value(QStringLiteral("audioCodec")).toString();
    asset.audioSampleRate = static_cast<int>(integer(QStringLiteral("audioSampleRate"), 0));
    asset.audioChannels = static_cast<int>(integer(QStringLiteral("audioChannels"), 0));
    asset.metadataReady = json.value(QStringLiteral("metadataReady")).toBool(false);
    asset.probeError = json.value(QStringLiteral("probeError")).toString();
    asset.fileExists = QFileInfo::exists(path);

    if (asset.durationMs < -1) {
        return fail(QStringLiteral("Media asset “%1” has an invalid duration.").arg(name));
    }
    if (asset.width < 0 || asset.height < 0) {
        return fail(QStringLiteral("Media asset “%1” has invalid dimensions.").arg(name));
    }
    if (asset.frameRate < 0.0 || !std::isfinite(asset.frameRate)) {
        return fail(QStringLiteral("Media asset “%1” has an invalid frame rate.").arg(name));
    }
    if (asset.fileSize < -1) {
        return fail(QStringLiteral("Media asset “%1” has an invalid file size.").arg(name));
    }

    const QString addedAtValue = json.value(QStringLiteral("addedAt")).toString();
    if (!addedAtValue.isEmpty()) {
        asset.addedAt = QDateTime::fromString(addedAtValue, Qt::ISODateWithMs);
        if (!asset.addedAt.isValid()) {
            return fail(QStringLiteral("Media asset “%1” has an invalid added-at timestamp.")
                            .arg(name));
        }
    }

    static const QSet<QString> knownKeys = {
        QStringLiteral("id"),            QStringLiteral("name"),
        QStringLiteral("path"),          QStringLiteral("mediaType"),
        QStringLiteral("durationMs"),    QStringLiteral("width"),
        QStringLiteral("height"),        QStringLiteral("frameRate"),
        QStringLiteral("hasAudio"),      QStringLiteral("fileSize"),
        QStringLiteral("videoCodec"),    QStringLiteral("audioCodec"),
        QStringLiteral("audioSampleRate"), QStringLiteral("audioChannels"),
        QStringLiteral("addedAt"),       QStringLiteral("metadataReady"),
        QStringLiteral("probeError"),
    };
    asset.extraFields = withoutKeys(json, knownKeys);
    return asset;
}

bool isSupportedMediaExtension(const QString &suffix)
{
    const QString normalized = suffix.toLower();
    return kVideoSuffixes.contains(normalized) || kAudioSuffixes.contains(normalized)
        || kImageSuffixes.contains(normalized);
}

bool isImageExtension(const QString &suffix)
{
    return kImageSuffixes.contains(suffix.toLower());
}

MediaType mediaTypeFromExtension(const QString &suffix)
{
    const QString normalized = suffix.toLower();
    if (kImageSuffixes.contains(normalized)) {
        return MediaType::Image;
    }
    if (kAudioSuffixes.contains(normalized)) {
        return MediaType::Audio;
    }
    if (kVideoSuffixes.contains(normalized)) {
        return MediaType::Video;
    }
    return MediaType::Unknown;
}

} // namespace Veyra
