#include "services/AudioMixer.h"

#include <QDataStream>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtMath>
#include <QtTest>

#include <algorithm>
#include <cmath>

using namespace Veyra;

class AudioMixerTest : public QObject
{
    Q_OBJECT

private slots:
    void unitSpeedIsContinuous();
    void speedTwoDoublesPitchWithoutGaps();
    void halfSpeedHalvesPitchWithoutGaps();
    void clipBoundsAndSeek();
};

namespace {

constexpr int kSampleRate = 48'000;
constexpr double kToneHz = 440.0;

QString writeSineWav(const QString &path, double seconds, double amplitude)
{
    const int frames = static_cast<int>(kSampleRate * seconds);
    QByteArray pcm;
    pcm.resize(frames * 2);
    for (int i = 0; i < frames; ++i) {
        const double value =
            std::sin(2.0 * M_PI * kToneHz * i / kSampleRate) * amplitude;
        const qint16 sample = static_cast<qint16>(value * 32767.0);
        qToLittleEndian(sample, pcm.data() + i * 2);
    }

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + pcm.size());
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(1) << quint32(kSampleRate)
           << quint32(kSampleRate * 2) << quint16(2) << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(pcm.size());
    stream.writeRawData(pcm.constData(), pcm.size());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    if (file.write(data) != data.size()) {
        return {};
    }
    return path;
}

AudioMixSource makeSource(const QString &path, qint64 endFrame, double speed,
                          qint64 sourceOutUs = 2'000'000)
{
    AudioMixSource source;
    source.clipId = QStringLiteral("clip");
    source.path = path;
    source.startFrame = 0;
    source.endFrame = endFrame;
    source.sourceInUs = 0;
    source.sourceOutUs = sourceOutUs;
    source.speed = speed;
    source.volume = 1.0;
    return source;
}

/// Renders `seconds` of the mixing timeline in blocks, returning interleaved
/// stereo float samples.
QVector<float> renderAt(AudioMixer &mixer, qint64 startSample, double seconds)
{
    const int total = static_cast<int>(std::llround(seconds * kSampleRate));
    QVector<float> out(total * 2);
    int offset = 0;
    while (offset < total) {
        const int block = std::min(1024, total - offset);
        mixer.mix(startSample + offset, block, out.data() + static_cast<qsizetype>(offset) * 2);
        offset += block;
    }
    return out;
}

QVector<float> render(AudioMixer &mixer, double seconds)
{
    return renderAt(mixer, 0, seconds);
}

double rms(const QVector<float> &samples, int startFrame, int endFrame)
{
    double sum = 0.0;
    int count = 0;
    for (int i = startFrame; i < endFrame; ++i) {
        const double left = samples.at(i * 2);
        const double right = samples.at(i * 2 + 1);
        sum += left * left + right * right;
        count += 2;
    }
    return count > 0 ? std::sqrt(sum / count) : 0.0;
}

double frequency(const QVector<float> &samples, int startFrame, int endFrame)
{
    bool positive = samples.at(startFrame * 2) >= 0.0f;
    int crossings = 0;
    for (int i = startFrame + 1; i < endFrame; ++i) {
        const bool nowPositive = samples.at(i * 2) >= 0.0f;
        if (nowPositive != positive) {
            ++crossings;
            positive = nowPositive;
        }
    }
    return static_cast<double>(crossings) * kSampleRate
           / (2.0 * static_cast<double>(endFrame - startFrame));
}

} // namespace

void AudioMixerTest::unitSpeedIsContinuous()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSineWav(dir.filePath(QStringLiteral("tone.wav")), 2.0, 0.5);
    QVERIFY(!path.isEmpty());

    AudioMixer mixer;
    mixer.configure({makeSource(path, 30, 1.0)}, 30.0, kSampleRate);
    const QVector<float> out = render(mixer, 1.0);

    const double measured = frequency(out, kSampleRate / 10, kSampleRate * 9 / 10);
    QVERIFY2(std::abs(measured - kToneHz) < kToneHz * 0.03,
             qPrintable(QStringLiteral("Frequency was %1 Hz").arg(measured)));
    QVERIFY2(rms(out, kSampleRate / 10, kSampleRate * 9 / 10) > 0.2,
             "Unit speed audio contained a gap.");
}

void AudioMixerTest::speedTwoDoublesPitchWithoutGaps()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSineWav(dir.filePath(QStringLiteral("tone.wav")), 2.0, 0.5);
    QVERIFY(!path.isEmpty());

    AudioMixer mixer;
    mixer.configure({makeSource(path, 30, 2.0)}, 30.0, kSampleRate);
    const QVector<float> out = render(mixer, 1.0);

    const double measured = frequency(out, kSampleRate / 10, kSampleRate * 9 / 10);
    QVERIFY2(std::abs(measured - kToneHz * 2.0) < kToneHz * 2.0 * 0.03,
             qPrintable(QStringLiteral("Frequency was %1 Hz").arg(measured)));

    // Every quarter must carry energy: the old mixer alternated sound/silence.
    for (int quarter = 0; quarter < 4; ++quarter) {
        QVERIFY2(rms(out, kSampleRate * quarter / 4, kSampleRate * (quarter + 1) / 4) > 0.2,
                 "2x audio contained a gap.");
    }
}

void AudioMixerTest::halfSpeedHalvesPitchWithoutGaps()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSineWav(dir.filePath(QStringLiteral("tone.wav")), 2.0, 0.5);
    QVERIFY(!path.isEmpty());

    AudioMixer mixer;
    mixer.configure({makeSource(path, 30, 0.5)}, 30.0, kSampleRate);
    const QVector<float> out = render(mixer, 1.0);

    const double measured = frequency(out, kSampleRate / 10, kSampleRate * 9 / 10);
    QVERIFY2(std::abs(measured - kToneHz * 0.5) < kToneHz * 0.5 * 0.03,
             qPrintable(QStringLiteral("Frequency was %1 Hz").arg(measured)));

    for (int quarter = 0; quarter < 4; ++quarter) {
        QVERIFY2(rms(out, kSampleRate * quarter / 4, kSampleRate * (quarter + 1) / 4) > 0.2,
                 "0.5x audio contained a gap.");
    }
}

void AudioMixerTest::clipBoundsAndSeek()
{
    if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) {
        QSKIP("ffmpeg CLI is not available for fixture generation.");
    }
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = writeSineWav(dir.filePath(QStringLiteral("tone.wav")), 2.0, 0.5);
    QVERIFY(!path.isEmpty());

    AudioMixer mixer;
    // Clip covers timeline frames 0..15 (half a second at 30 fps).
    mixer.configure({makeSource(path, 15, 1.0)}, 30.0, kSampleRate);
    QVector<float> out = render(mixer, 1.0);
    QVERIFY(rms(out, kSampleRate / 10, kSampleRate * 4 / 10) > 0.2);
    QVERIFY2(rms(out, kSampleRate * 6 / 10, kSampleRate * 9 / 10) < 0.001,
             "Audio continued past the clip end.");

    mixer.reset();
    // The second clip starts at timeline 1.0 s; seek there and render.
    AudioMixer second;
    AudioMixSource source = makeSource(path, 45, 1.0);
    source.startFrame = 30; // 1.0 s
    second.configure({source}, 30.0, kSampleRate);
    const QVector<float> sought = renderAt(second, kSampleRate, 0.5);
    QVERIFY2(rms(sought, 0, kSampleRate / 2) > 0.2,
             "Seeking into an active clip produced silence.");
    const double measured = frequency(sought, kSampleRate / 10, kSampleRate * 4 / 10);
    QVERIFY2(std::abs(measured - kToneHz) < kToneHz * 0.03,
             qPrintable(QStringLiteral("Frequency after seek was %1 Hz").arg(measured)));
}

QTEST_GUILESS_MAIN(AudioMixerTest)
#include "test_audio_mixer.moc"
