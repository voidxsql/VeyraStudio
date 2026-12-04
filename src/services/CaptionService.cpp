#include "CaptionService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>
#include <QThread>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Veyra {
namespace {

struct Engine {
    QString program;
    QString kind;
    QString model;
    QString message;
    bool available = false;
};

QString findModel(const QString &requested)
{
    if (!requested.trimmed().isEmpty()) {
        const QFileInfo info(requested.trimmed());
        if (info.exists() && info.isFile()) {
            return info.absoluteFilePath();
        }
    }
    QStringList candidates;
    const QString env = qEnvironmentVariable("WHISPER_MODEL");
    if (!env.isEmpty()) {
        candidates.append(env);
    }
    const QStringList names = {QStringLiteral("ggml-base.bin"), QStringLiteral("ggml-small.bin"),
                               QStringLiteral("ggml-tiny.bin"),
                               QStringLiteral("ggml-medium.bin")};
    const QStringList roots = {
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + QStringLiteral("/whisper/models"),
        QDir::homePath() + QStringLiteral("/.local/share/whisper.cpp/models"),
        QDir::homePath() + QStringLiteral("/.cache/whisper.cpp/models"),
        QStringLiteral("/usr/share/whisper.cpp/models"),
        QStringLiteral("/usr/local/share/whisper.cpp/models"),
        QStringLiteral("/usr/share/whisper/models"),
    };
    for (const QString &root : roots) {
        for (const QString &name : names) {
            candidates.append(QDir(root).filePath(name));
        }
    }
    for (const QString &candidate : candidates) {
        const QFileInfo info(candidate);
        if (info.exists() && info.isFile()) {
            return info.absoluteFilePath();
        }
    }
    return {};
}

QString resolveProgram(const QString &requested)
{
    const QString trimmed = requested.trimmed();
    if (!trimmed.isEmpty()) {
        const QFileInfo info(trimmed);
        if (info.exists() && info.isExecutable()) {
            return info.absoluteFilePath();
        }
        return QStandardPaths::findExecutable(trimmed);
    }
    for (const QString &name : {QStringLiteral("whisper-cli"), QStringLiteral("whisper"),
                                QStringLiteral("whisper-ctranslate2")}) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            return found;
        }
    }
    return {};
}

Engine resolveEngine(const QString &requestedEngine, const QString &requestedModel)
{
    Engine engine;
    engine.program = resolveProgram(requestedEngine);
    if (engine.program.isEmpty()) {
        engine.message =
            QStringLiteral("No speech engine was found. Install whisper.cpp (whisper-cli) or "
                           "openai-whisper, or import an .srt file.");
        return engine;
    }
    const QString base = QFileInfo(engine.program).completeBaseName().toLower();
    engine.kind = base.contains(QStringLiteral("whisper-cli"))
                      ? QStringLiteral("whispercpp")
                      : QStringLiteral("openai");
    if (engine.kind == QLatin1String("whispercpp")) {
        engine.model = findModel(requestedModel);
        if (engine.model.isEmpty()) {
            engine.message =
                QStringLiteral("whisper.cpp was found, but no model file is available. Put a "
                               "ggml model in ~/.local/share/whisper.cpp/models or set "
                               "WHISPER_MODEL.");
            return engine;
        }
    } else {
        engine.model = requestedModel.trimmed().isEmpty() ? QStringLiteral("base")
                                                          : requestedModel.trimmed();
    }
    engine.available = true;
    return engine;
}

void writeLe16(QFile &file, quint16 value)
{
    char bytes[2] = {static_cast<char>(value & 0xFF), static_cast<char>((value >> 8) & 0xFF)};
    file.write(bytes, 2);
}

void writeLe32(QFile &file, quint32 value)
{
    char bytes[4] = {static_cast<char>(value & 0xFF), static_cast<char>((value >> 8) & 0xFF),
                     static_cast<char>((value >> 16) & 0xFF),
                     static_cast<char>((value >> 24) & 0xFF)};
    file.write(bytes, 4);
}

bool writeWav(const CaptionService::Request &request, const QString &path, QString *error)
{
    const qint64 totalFrames = static_cast<qint64>(std::llround(
        std::max<qint64>(1, request.source.endFrame - request.source.startFrame)
        / std::max(0.01, request.fps) * request.sampleRate));
    const quint32 dataBytes = static_cast<quint32>(std::min<qint64>(
        totalFrames * 2 * 2, static_cast<qint64>(0xFFFFFFFFu)));

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = QStringLiteral("The temporary audio file could not be created.");
        return false;
    }
    file.write("RIFF", 4);
    writeLe32(file, 36 + dataBytes);
    file.write("WAVEfmt ", 8);
    writeLe32(file, 16);
    writeLe16(file, 1);
    writeLe16(file, 2);
    writeLe32(file, static_cast<quint32>(request.sampleRate));
    writeLe32(file, static_cast<quint32>(request.sampleRate * 4));
    writeLe16(file, 4);
    writeLe16(file, 16);
    file.write("data", 4);
    writeLe32(file, dataBytes);

    AudioMixSource source = request.source;
    source.startFrame = 0;
    source.endFrame = std::max<qint64>(1, request.source.endFrame - request.source.startFrame);
    source.fadeInSeconds = 0.0;
    source.fadeOutSeconds = 0.0;
    source.noiseReduction = 0.0;

    AudioMixer mixer;
    mixer.configure({source}, request.fps, request.sampleRate);
    constexpr int kBlock = 8192;
    QVector<float> buffer(kBlock * 2);
    QVector<char> pcm(kBlock * 4);
    qint64 position = 0;
    while (position < totalFrames) {
        const int frames =
            static_cast<int>(std::min<qint64>(kBlock, totalFrames - position));
        mixer.mix(position, frames, buffer.data());
        for (int i = 0; i < frames * 2; ++i) {
            const float sample = std::clamp(buffer.at(i), -1.0f, 1.0f);
            const qint16 value = static_cast<qint16>(std::lround(sample * 32767.0f));
            pcm[i * 2] = static_cast<char>(value & 0xFF);
            pcm[i * 2 + 1] = static_cast<char>((value >> 8) & 0xFF);
        }
        if (file.write(pcm.constData(), static_cast<qint64>(frames) * 4)
            != static_cast<qint64>(frames) * 4) {
            *error = QStringLiteral("The temporary audio file could not be written.");
            return false;
        }
        position += frames;
    }
    file.close();
    return true;
}

QString findSrt(const QString &directory)
{
    QDir dir(directory);
    const QStringList files =
        dir.entryList({QStringLiteral("*.srt")}, QDir::Files | QDir::Readable, QDir::Name);
    if (files.isEmpty()) {
        return {};
    }
    for (const QString &name : files) {
        if (name.contains(QStringLiteral("caption"), Qt::CaseInsensitive)
            || name.contains(QStringLiteral("audio"), Qt::CaseInsensitive)) {
            return dir.filePath(name);
        }
    }
    return dir.filePath(files.first());
}

QString srtTimestamp(qint64 frame, double fps)
{
    const double seconds = fps > 0.0 ? frame / fps : 0.0;
    const qint64 totalMs = static_cast<qint64>(std::llround(seconds * 1000.0));
    const qint64 ms = totalMs % 1000;
    const qint64 totalSeconds = totalMs / 1000;
    const qint64 s = totalSeconds % 60;
    const qint64 m = (totalSeconds / 60) % 60;
    const qint64 h = totalSeconds / 3600;
    return QStringLiteral("%1:%2:%3,%4")
        .arg(h, 2, 10, QLatin1Char('0'))
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'))
        .arg(ms, 3, 10, QLatin1Char('0'));
}

} // namespace

CaptionService::CaptionService(QObject *parent)
    : QObject(parent)
{
}

QVariantMap CaptionService::engineInfo(const QString &engine, const QString &model)
{
    const Engine resolved = resolveEngine(engine, model);
    QVariantMap info;
    info.insert(QStringLiteral("available"), resolved.available);
    info.insert(QStringLiteral("engine"), resolved.program);
    info.insert(QStringLiteral("kind"), resolved.kind);
    info.insert(QStringLiteral("model"), resolved.model);
    info.insert(QStringLiteral("message"), resolved.message);
    return info;
}

bool CaptionService::parseSrt(const QString &srt, double fps, QVector<CaptionCue> *cues,
                              QString *error)
{
    if (!cues) {
        return false;
    }
    cues->clear();
    const double rate = fps > 0.0 ? fps : 30.0;
    const QString normalized = QString(srt).replace(QStringLiteral("\r\n"), QStringLiteral("\n"))
                                   .replace(QLatin1Char('\r'), QLatin1Char('\n'));
    static const QRegularExpression timing(
        QStringLiteral("(\\d{1,2}):(\\d{2}):(\\d{2})[,.](\\d{3})\\s*-->\\s*"
                       "(\\d{1,2}):(\\d{2}):(\\d{2})[,.](\\d{3})"));
    const QStringList blocks =
        normalized.split(QRegularExpression(QStringLiteral("\\n\\s*\\n")),
                         Qt::SkipEmptyParts);
    for (const QString &block : blocks) {
        const QStringList lines = block.split(QLatin1Char('\n'));
        int timingLine = -1;
        QRegularExpressionMatch match;
        for (int i = 0; i < lines.size(); ++i) {
            match = timing.match(lines.at(i));
            if (match.hasMatch()) {
                timingLine = i;
                break;
            }
        }
        if (timingLine < 0) {
            continue;
        }
        const auto msOf = [&match](int group) {
            return ((match.captured(group).toLongLong() * 60
                     + match.captured(group + 1).toLongLong())
                        * 60
                    + match.captured(group + 2).toLongLong())
                       * 1000
                   + match.captured(group + 3).toLongLong();
        };
        const qint64 startMs = msOf(1);
        const qint64 endMs = msOf(5);
        QString text;
        for (int i = timingLine + 1; i < lines.size(); ++i) {
            const QString line = lines.at(i).trimmed();
            if (line.isEmpty()) {
                continue;
            }
            if (!text.isEmpty()) {
                text.append(QLatin1Char(' '));
            }
            text.append(line);
        }
        if (text.isEmpty() || endMs <= startMs) {
            continue;
        }
        CaptionCue cue;
        cue.startFrame = static_cast<qint64>(std::llround(startMs / 1000.0 * rate));
        cue.endFrame = std::max<qint64>(cue.startFrame + 1,
                                        static_cast<qint64>(std::llround(endMs / 1000.0 * rate)));
        cue.text = text;
        cues->append(cue);
    }
    if (cues->isEmpty()) {
        if (error) {
            *error = QStringLiteral("No valid SubRip cues were found in the file.");
        }
        return false;
    }
    std::sort(cues->begin(), cues->end(),
              [](const CaptionCue &a, const CaptionCue &b) { return a.startFrame < b.startFrame; });
    return true;
}

QString CaptionService::toSrt(const QVector<CaptionCue> &cues, double fps)
{
    QString out;
    int index = 1;
    for (const CaptionCue &cue : cues) {
        out.append(QString::number(index++));
        out.append(QLatin1Char('\n'));
        out.append(srtTimestamp(cue.startFrame, fps));
        out.append(QStringLiteral(" --> "));
        out.append(srtTimestamp(std::max<qint64>(cue.endFrame, cue.startFrame + 1), fps));
        out.append(QLatin1Char('\n'));
        out.append(cue.text);
        out.append(QStringLiteral("\n\n"));
    }
    return out;
}

bool CaptionService::transcribe(const Request &request, QVector<CaptionCue> *cues,
                                QString *error, const std::atomic_bool *cancelled,
                                const std::function<void(const QString &)> &progress)
{
    const Engine engine = resolveEngine(request.engine, request.model);
    if (!engine.available) {
        *error = engine.message;
        return false;
    }

    const QString tempDirectory =
        QDir::tempPath() + QStringLiteral("/veyra-captions-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QDir().mkpath(tempDirectory)) {
        *error = QStringLiteral("A temporary folder could not be created for transcription.");
        return false;
    }
    const QString wavPath = QDir(tempDirectory).filePath(QStringLiteral("audio.wav"));
    progress(QStringLiteral("Extracting the clip audio…"));
    if (!writeWav(request, wavPath, error)) {
        QDir(tempDirectory).removeRecursively();
        return false;
    }
    if (cancelled->load()) {
        QDir(tempDirectory).removeRecursively();
        *error = QStringLiteral("Transcription cancelled.");
        return false;
    }

    QStringList args;
    const QString language =
        request.language.trimmed().isEmpty() ? QStringLiteral("auto") : request.language.trimmed();
    if (engine.kind == QLatin1String("whispercpp")) {
        args << QStringLiteral("-m") << engine.model << QStringLiteral("-f") << wavPath
             << QStringLiteral("-l") << language << QStringLiteral("-osrt")
             << QStringLiteral("-of") << QDir(tempDirectory).filePath(QStringLiteral("captions"));
    } else {
        args << wavPath << QStringLiteral("--model") << engine.model
             << QStringLiteral("--output_format") << QStringLiteral("srt")
             << QStringLiteral("--output_dir") << tempDirectory;
        if (language != QLatin1String("auto")) {
            args << QStringLiteral("--language") << language;
        }
        args << QStringLiteral("--fp16") << QStringLiteral("False")
             << QStringLiteral("--verbose") << QStringLiteral("False");
    }

    progress(QStringLiteral("Transcribing with %1…").arg(QFileInfo(engine.program).fileName()));
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(engine.program, args);
    if (!process.waitForStarted(15000)) {
        QDir(tempDirectory).removeRecursively();
        *error = QStringLiteral("The speech engine could not be started: %1")
                     .arg(process.errorString());
        return false;
    }
    QString output;
    int waited = 0;
    while (!process.waitForFinished(1000)) {
        output.append(QString::fromLocal8Bit(process.readAll()));
        waited += 1000;
        if (cancelled->load()) {
            process.kill();
            process.waitForFinished(3000);
            QDir(tempDirectory).removeRecursively();
            *error = QStringLiteral("Transcription cancelled.");
            return false;
        }
        if (waited % 5000 == 0) {
            progress(QStringLiteral("Transcribing… %1 s").arg(waited / 1000));
        }
        if (waited > 30 * 60 * 1000) {
            process.kill();
            process.waitForFinished(3000);
            QDir(tempDirectory).removeRecursively();
            *error = QStringLiteral("Transcription timed out after 30 minutes.");
            return false;
        }
    }
    output.append(QString::fromLocal8Bit(process.readAll()));

    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString tail = output.right(800).trimmed();
        QDir(tempDirectory).removeRecursively();
        *error = tail.isEmpty()
                     ? QStringLiteral("The speech engine failed with exit code %1.")
                           .arg(process.exitCode())
                     : QStringLiteral("The speech engine failed: %1").arg(tail);
        return false;
    }

    const QString srtPath = findSrt(tempDirectory);
    if (srtPath.isEmpty()) {
        QDir(tempDirectory).removeRecursively();
        *error = QStringLiteral("The speech engine finished but produced no subtitle file.");
        return false;
    }
    QFile srtFile(srtPath);
    if (!srtFile.open(QIODevice::ReadOnly)) {
        QDir(tempDirectory).removeRecursively();
        *error = QStringLiteral("The generated subtitle file could not be read.");
        return false;
    }
    const QString srt = QString::fromUtf8(srtFile.readAll());
    srtFile.close();
    const bool parsed = parseSrt(srt, request.fps, cues, error);
    QDir(tempDirectory).removeRecursively();
    return parsed;
}

void CaptionService::start(const Request &request)
{
    if (running_) {
        return;
    }
    running_ = true;
    cancelled_.store(false);
    const Request snapshot = request;
    QThread *thread = QThread::create([this, snapshot] {
        QVector<CaptionCue> cues;
        QString error;
        const bool ok = transcribe(
            snapshot, &cues, &error, &cancelled_, [this](const QString &message) {
                QMetaObject::invokeMethod(
                    this, [this, message] { emit progress(message); }, Qt::QueuedConnection);
            });
        QVariantList list;
        for (const CaptionCue &cue : cues) {
            list.append(QVariantMap{{QStringLiteral("startFrame"), cue.startFrame},
                                    {QStringLiteral("endFrame"), cue.endFrame},
                                    {QStringLiteral("text"), cue.text}});
        }
        QMetaObject::invokeMethod(
            this,
            [this, ok, error, list] {
                running_ = false;
                emit finished(ok, error, list);
            },
            Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void CaptionService::cancel()
{
    cancelled_.store(true);
}

} // namespace Veyra
