#include "RingtoneFile.h"

#include <QFile>
#include <QTemporaryFile>
#include <QtEndian>
#include <QtTest>

#include <cmath>

class RingtoneFileTest : public QObject
{
    Q_OBJECT

private slots:
    void readsRealFiles_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<double>("seconds");
        QTest::addColumn<int>("tone");
        QTest::newRow("mp3") << "gst-plugins-good/tests/files/sine-1009ms-1ch-32000hz-gapless-with-lame-tag.mp3" << 1.01 << 440;
        QTest::newRow("mp3, changing bit rate") << "gst-plugins-good/tests/files/vbr_stream.mp3" << 0.78 << 0;
        QTest::newRow("m4a") << "gst-plugins-good/tests/files/sine-1kHztone-48kHzrate-mono-s32le-200000samples-itunes.m4a" << 4.18 << 1000;
        QTest::newRow("ogg with a video") << "gst-plugins-base/tests/files/theora-vorbis.ogg" << 2.32 << 0;
        QTest::newRow("ogg") << "libsoup-3.6.5/tests/resources/test.ogg" << 2.0 << 0;
    }

    void readsRealFiles()
    {
        QFETCH(QString, file);
        QFETCH(double, seconds);
        QFETCH(int, tone);
        QFile song(QStringLiteral(SAMPLES_DIR "/") + file);
        if (!song.exists())
            QSKIP("GStreamer's test files are not here");
        QVERIFY(song.open(QIODevice::ReadOnly));
        const RingtoneFile::Result result = RingtoneFile::read(song.handle());
        QCOMPARE(result.error, QString());
        QVERIFY(!result.shortened);
        QVERIFY2(std::abs(result.seconds - seconds) < 0.02, qPrintable(QString::number(result.seconds)));
        checkHeader(result.wav);
        if (tone)
            QVERIFY2(std::abs(frequency(result.wav) - tone) < 10, qPrintable(QString::number(frequency(result.wav))));
    }

    void refusesEverythingElse_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("nothing") << QByteArray();
        QTest::newRow("text") << QByteArray("Just some text.\n").repeated(400);
        QTest::newRow("playlist") << QByteArray("#EXTM3U\nfile:///etc/passwd\n");
        QTest::newRow("list of files") << QByteArray("ffconcat version 1.0\nfile /etc/passwd\n");
        QTest::newRow("wav") << QByteArray("RIFF\x24\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\x80\xbb\0\0\0\x77\x01\0\x02\0\x10\0data\0\0\0\0", 44);
        QTest::newRow("only the start of an m4a") << QByteArray("\0\0\0\x20" "ftypM4A \0\0\0\0M4A mp42isom\0\0\0\0", 32);
    }

    void refusesEverythingElse()
    {
        QFETCH(QByteArray, content);
        QTemporaryFile file;
        QVERIFY(file.open() && file.write(content) == content.size() && file.flush());
        const RingtoneFile::Result result = RingtoneFile::read(file.handle());
        QVERIFY(result.wav.isEmpty());
        QVERIFY(!result.error.isEmpty());
    }

    void usesTheFirstMinute()
    {
        QFile song(QStringLiteral(SAMPLES_DIR "/gst-plugins-good/tests/files/cbr_stream.mp3"));
        if (!song.open(QIODevice::ReadOnly))
            QSKIP("GStreamer's test files are not here");
        QTemporaryFile file;
        QVERIFY(file.open());
        QVERIFY(file.write(song.readAll().repeated(90)) > 0 && file.flush());
        const RingtoneFile::Result result = RingtoneFile::read(file.handle());
        QVERIFY(result.shortened);
        QCOMPARE(result.seconds, 60.0);
        checkHeader(result.wav);
        const auto *samples = reinterpret_cast<const qint16 *>(result.wav.constData() + 44);
        const qsizetype count = (result.wav.size() - 44) / 2;
        QVERIFY2(std::abs(int(samples[count - 1])) < 50, "It has to end quietly");
    }

    void namesTheRingtone()
    {
        QCOMPARE(RingtoneFile::nameFor(QStringLiteral("My song (final).mp3")), QStringLiteral("My song final"));
        QCOMPARE(RingtoneFile::nameFor(QString::fromUtf8("Café_del-Mar.ogg")), QStringLiteral("Cafe_del-Mar"));
        QCOMPARE(RingtoneFile::nameFor(QStringLiteral("../../etc/x.m4a")), QStringLiteral("etc x"));
        QCOMPARE(RingtoneFile::nameFor(QString::fromUtf8("歌.mp3")), QStringLiteral("Ringtone"));
        QCOMPARE(RingtoneFile::nameFor(QString(100, QLatin1Char('a'))).size(), 64);
    }

private:
    static void checkHeader(const QByteArray &wav)
    {
        QVERIFY(wav.startsWith("RIFF") && wav.mid(8, 8) == "WAVEfmt ");
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 4), quint32(wav.size() - 8));
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 24), quint32(RingtoneFile::Rate));
        QCOMPARE(qFromLittleEndian<quint16>(wav.constData() + 34), quint16(16));
        QCOMPARE(qFromLittleEndian<quint32>(wav.constData() + 40), quint32(wav.size() - 44));
    }

    static double frequency(const QByteArray &wav)
    {
        const int channels = qFromLittleEndian<quint16>(wav.constData() + 22);
        const auto *samples = reinterpret_cast<const qint16 *>(wav.constData() + 44);
        const qsizetype frames = (wav.size() - 44) / 2 / channels;
        int waves = 0;
        for (qsizetype i = frames / 4 + 1; i < frames * 3 / 4; ++i)
            waves += samples[(i - 1) * channels] < 0 && samples[i * channels] >= 0;
        return waves * double(RingtoneFile::Rate) / (double(frames) / 2);
    }
};

QTEST_GUILESS_MAIN(RingtoneFileTest)
#include "tst_ringtonefile.moc"
