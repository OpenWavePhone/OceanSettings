#include "RingtoneFile.h"

#include <QCoreApplication>
#include <QtEndian>

#include <memory>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
}

namespace {

constexpr qint64 LargestFile = 64 * 1024 * 1024;
constexpr int BufferSize = 32 * 1024;
constexpr int HeaderSize = 44;
constexpr int LongestName = 64;

struct Source {
    int descriptor;
    qint64 size;
    qint64 position;
};

int readSource(void *opaque, uint8_t *buffer, int size)
{
    auto *source = static_cast<Source *>(opaque);
    const ssize_t count = pread(source->descriptor, buffer, size_t(size), source->position);
    if (count < 0)
        return AVERROR(errno);
    if (count == 0)
        return AVERROR_EOF;
    source->position += count;
    return int(count);
}

int64_t seekSource(void *opaque, int64_t offset, int whence)
{
    auto *source = static_cast<Source *>(opaque);
    whence &= ~AVSEEK_FORCE;
    if (whence == AVSEEK_SIZE)
        return source->size;
    const qint64 start = whence == SEEK_CUR ? source->position : whence == SEEK_END ? source->size : 0;
    if (start + offset < 0)
        return AVERROR(EINVAL);
    return source->position = start + offset;
}

/* Some formats can point to other files. A ringtone is one file and nothing else is opened. */
int openNothing(AVFormatContext *, AVIOContext **, const char *, int, AVDictionary **)
{
    return AVERROR(EPERM);
}

struct IoDeleter { void operator()(AVIOContext *io) const { av_freep(&io->buffer); avio_context_free(&io); } };
struct FormatDeleter { void operator()(AVFormatContext *format) const { avformat_close_input(&format); } };
struct CodecDeleter { void operator()(AVCodecContext *codec) const { avcodec_free_context(&codec); } };
struct ResamplerDeleter { void operator()(SwrContext *swr) const { swr_free(&swr); } };
struct PacketDeleter { void operator()(AVPacket *packet) const { av_packet_free(&packet); } };
struct FrameDeleter { void operator()(AVFrame *frame) const { av_frame_free(&frame); } };

QString text(const char *message)
{
    return QCoreApplication::translate("RingtoneFile", message);
}

void writeHeader(char *header, int channels, quint32 bytes)
{
    const auto put32 = [&](int at, quint32 value) { qToLittleEndian(value, header + at); };
    const auto put16 = [&](int at, quint16 value) { qToLittleEndian(value, header + at); };
    memcpy(header, "RIFF", 4);
    put32(4, HeaderSize - 8 + bytes);
    memcpy(header + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, quint16(channels));
    put32(24, RingtoneFile::Rate);
    put32(28, quint32(RingtoneFile::Rate * channels * 2));
    put16(32, quint16(channels * 2));
    put16(34, 16);
    memcpy(header + 36, "data", 4);
    put32(40, bytes);
}

/* Cutting a song in the middle of a note clicks, so its last second gets quieter. */
void fadeOut(qint16 *samples, qsizetype frames, int channels)
{
    const qsizetype length = qMin<qsizetype>(frames, RingtoneFile::Rate);
    for (qsizetype i = 0; i < length; ++i) {
        const float loudness = float(length - i) / float(length);
        for (int channel = 0; channel < channels; ++channel) {
            qint16 &sample = samples[(frames - length + i) * channels + channel];
            sample = qint16(float(sample) * loudness);
        }
    }
}

}

RingtoneFile::Result RingtoneFile::read(int descriptor)
{
    Result result;
    struct stat info = {};
    if (fstat(descriptor, &info) || !S_ISREG(info.st_mode)) {
        result.error = text("The file could not be opened.");
        return result;
    }
    if (info.st_size > LargestFile) {
        result.error = text("The file is larger than 64 MB.");
        return result;
    }
    av_log_set_level(AV_LOG_QUIET);

    Source source{descriptor, info.st_size, 0};
    std::unique_ptr<AVIOContext, IoDeleter> io(avio_alloc_context(
        static_cast<unsigned char *>(av_malloc(BufferSize)), BufferSize, 0, &source, readSource, nullptr, seekSource));
    AVFormatContext *opened = avformat_alloc_context();
    if (!io || !opened) {
        avformat_free_context(opened);
        result.error = text("There is not enough memory.");
        return result;
    }
    opened->pb = io.get();
    opened->io_open = openNothing;
    opened->format_whitelist = av_strdup("mp3,ogg,mov,mp4,m4a,3gp,3g2,mj2");
    opened->codec_whitelist = av_strdup("mp3float,mp3,vorbis,opus,aac,alac");
    if (avformat_open_input(&opened, nullptr, nullptr, nullptr) < 0) {
        result.error = text("This is not an MP3, Ogg or M4A file.");
        return result;
    }
    std::unique_ptr<AVFormatContext, FormatDeleter> format(opened);

    const AVCodec *decoder = nullptr;
    const int stream = avformat_find_stream_info(format.get(), nullptr) < 0 ? -1
        : av_find_best_stream(format.get(), AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (stream < 0 || !decoder) {
        result.error = text("There is no sound in this file that OpenWave can play.");
        return result;
    }
    /* A cover picture is a video stream. */
    for (unsigned i = 0; i < format->nb_streams; ++i)
        format->streams[i]->discard = int(i) == stream ? AVDISCARD_DEFAULT : AVDISCARD_ALL;

    std::unique_ptr<AVCodecContext, CodecDeleter> codec(avcodec_alloc_context3(decoder));
    std::unique_ptr<AVPacket, PacketDeleter> packet(av_packet_alloc());
    std::unique_ptr<AVFrame, FrameDeleter> frame(av_frame_alloc());
    if (!codec || !packet || !frame
            || avcodec_parameters_to_context(codec.get(), format->streams[stream]->codecpar) < 0) {
        result.error = text("The file is damaged.");
        return result;
    }
    codec->pkt_timebase = format->streams[stream]->time_base;
    if (avcodec_open2(codec.get(), decoder, nullptr) < 0) {
        result.error = text("The file is damaged.");
        return result;
    }

    std::unique_ptr<SwrContext, ResamplerDeleter> resampler;
    int channels = 0;
    int inputRate = 0;
    AVSampleFormat inputFormat = AV_SAMPLE_FMT_NONE;
    int inputChannels = 0;
    QByteArray &wav = result.wav;
    const auto frames = [&] { return channels ? (wav.size() - HeaderSize) / (channels * 2) : 0; };
    constexpr qsizetype longest = qsizetype(LongestSeconds) * Rate;

    const auto append = [&](const AVFrame *input) {
        const int room = int(av_rescale_rnd(swr_get_delay(resampler.get(), inputRate)
            + (input ? input->nb_samples : 0), Rate, inputRate, AV_ROUND_UP)) + 32;
        const qsizetype before = wav.size();
        wav.resize(before + qsizetype(room) * channels * 2);
        uint8_t *target = reinterpret_cast<uint8_t *>(wav.data() + before);
        const int count = swr_convert(resampler.get(), &target, room,
            input ? const_cast<const uint8_t **>(input->extended_data) : nullptr, input ? input->nb_samples : 0);
        wav.resize(before + qsizetype(qMax(count, 0)) * channels * 2);
        return count;
    };
    const auto receive = [&] {
        while (frames() <= longest && avcodec_receive_frame(codec.get(), frame.get()) >= 0) {
            const int given = frame->ch_layout.nb_channels;
            if (given < 1 || given > 8 || frame->sample_rate < 8000 || frame->sample_rate > 192000)
                return false;
            if (!resampler || frame->sample_rate != inputRate || frame->format != inputFormat || given != inputChannels) {
                /* A few files change in the middle. What was still being converted would be lost. */
                if (resampler)
                    append(nullptr);
                if (!channels) {
                    channels = qMin(given, 2);
                    wav.resize(HeaderSize);
                }
                AVChannelLayout layout = {};
                av_channel_layout_default(&layout, channels);
                SwrContext *created = nullptr;
                const bool ready = swr_alloc_set_opts2(&created, &layout, AV_SAMPLE_FMT_S16, Rate, &frame->ch_layout,
                    AVSampleFormat(frame->format), frame->sample_rate, 0, nullptr) >= 0 && swr_init(created) >= 0;
                resampler.reset(created);
                if (!ready)
                    return false;
                inputRate = frame->sample_rate;
                inputFormat = AVSampleFormat(frame->format);
                inputChannels = given;
            }
            if (append(frame.get()) < 0)
                return false;
        }
        return true;
    };

    bool intact = true;
    while (intact && frames() <= longest && av_read_frame(format.get(), packet.get()) >= 0) {
        /* A damaged packet is left out. The rest of the song is still good. */
        if (packet->stream_index == stream && avcodec_send_packet(codec.get(), packet.get()) >= 0)
            intact = receive();
        av_packet_unref(packet.get());
    }
    if (intact && avcodec_send_packet(codec.get(), nullptr) >= 0)
        intact = receive();
    if (intact && resampler)
        append(nullptr);

    if (!intact || frames() < Rate / 10) {
        wav.clear();
        result.error = intact ? text("There is no sound in this file that OpenWave can play.")
                              : text("The file is damaged.");
        return result;
    }
    if (frames() > longest) {
        wav.resize(HeaderSize + longest * channels * 2);
        result.shortened = true;
        fadeOut(reinterpret_cast<qint16 *>(wav.data() + HeaderSize), longest, channels);
    }
    writeHeader(wav.data(), channels, quint32(wav.size() - HeaderSize));
    result.seconds = double(frames()) / Rate;
    return result;
}

QString RingtoneFile::nameFor(const QString &fileName)
{
    const qsizetype dot = fileName.lastIndexOf(QLatin1Char('.'));
    QString name;
    /* Splitting accents off keeps the letter: "Café" becomes "Cafe". */
    for (const QChar c : (dot > 0 ? fileName.left(dot) : fileName).normalized(QString::NormalizationForm_KD)) {
        if (c.unicode() < 0x80 && (c.isLetterOrNumber() || c == QLatin1Char('-') || c == QLatin1Char('_')))
            name += c;
        else if (!c.isMark() && !name.isEmpty() && !name.endsWith(QLatin1Char(' ')))
            name += QLatin1Char(' ');
    }
    name = name.left(LongestName).trimmed();
    return name.isEmpty() ? QStringLiteral("Ringtone") : name;
}
