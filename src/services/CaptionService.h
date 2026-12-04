#pragma once

#include "creative/CreativeTypes.h"
#include "services/AudioMixer.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <atomic>
#include <functional>

namespace Veyra {

/// Local speech-to-text for captions. It renders the clip's audible range to a
/// temporary WAV, runs a locally installed Whisper engine (whisper.cpp or the
/// openai-whisper CLI) and returns timed cues. When no engine is installed the
/// service reports exactly what is missing instead of pretending to transcribe.
class CaptionService : public QObject
{
    Q_OBJECT

public:
    struct Request {
        AudioMixSource source;
        double fps = 30.0;
        int sampleRate = 48'000;
        QString language;
        QString engine;
        QString model;
    };

    explicit CaptionService(QObject *parent = nullptr);

    /// Describes the engine that would be used. `engine`/`model` may be empty
    /// to auto-detect an installation.
    static QVariantMap engineInfo(const QString &engine = QString(),
                                  const QString &model = QString());

    /// Parses SubRip text into clip-local frames at `fps`.
    static bool parseSrt(const QString &srt, double fps, QVector<CaptionCue> *cues,
                         QString *error = nullptr);

    /// Serialises clip-local cues back to SubRip.
    static QString toSrt(const QVector<CaptionCue> &cues, double fps);

    void start(const Request &request);
    void cancel();
    [[nodiscard]] bool running() const { return running_; }

signals:
    void progress(const QString &message);
    void finished(bool ok, const QString &error, const QVariantList &cues);

private:
    static bool transcribe(const Request &request, QVector<CaptionCue> *cues,
                           QString *error, const std::atomic_bool *cancelled,
                           const std::function<void(const QString &)> &progress);

    bool running_ = false;
    std::atomic_bool cancelled_{false};
};

} // namespace Veyra
