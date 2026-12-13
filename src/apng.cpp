#include "apng.h"
#include <QIODevice>
#include <QtEndian>
#include <climits>
#include <algorithm>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

namespace {
// acTL must precede the first IDAT. Skip large metadata chunks without
// reading every static PNG into memory when it enters the viewport.
bool animationInfo(QIODevice &file, int &frames, int &repeats) {
    if (file.peek(8) != "\x89PNG\r\n\x1a\n") return false;
    const auto start = file.pos();
    qint64 offset = start + 8;
    bool found = false;
    for (int i = 0; i < 16384 && offset + 12 <= file.size(); ++i) {
        if (!file.seek(offset)) break;
        const auto header = file.read(8);
        if (header.size() != 8) break;
        const auto length = qFromBigEndian<quint32>(header.constData());
        offset += qint64(length) + 12;
        if (offset > file.size() || header.endsWith("IDAT") || header.endsWith("IEND")) break;
        if (!header.endsWith("acTL")) continue;
        if (length != 8) break;
        const auto control = file.read(8);
        if (control.size() != 8) break;
        const auto count = qFromBigEndian<quint32>(control.constData());
        const auto plays = qFromBigEndian<quint32>(control.constData() + 4);
        if (count < 2 || count > 10000 || plays > INT_MAX) break;
        frames = int(count);
        repeats = int(plays) - 1;
        found = true;
        break;
    }
    return file.seek(start) && found;
}
}

struct Apng::Decoder {
    AVFormatContext *input = nullptr;
    AVIOContext *io = nullptr;
    AVCodecContext *codec = nullptr;
    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    SwsContext *scale = nullptr;
    QSize size;

    ~Decoder() {
        sws_freeContext(scale);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&codec);
        avformat_close_input(&input);
        if (io) av_freep(&io->buffer);
        avio_context_free(&io);
    }
};

Apng::Apng() = default;
Apng::~Apng() = default;

bool Apng::animated(QIODevice &file) {
    int frames, repeats;
    return animationInfo(file, frames, repeats);
}

bool Apng::open(QIODevice &file, QSize size, int &frames, int &repeats) {
    decoder.reset();
    if (!animationInfo(file, frames, repeats)) return false;
    const auto *format = av_find_input_format("apng");
    const auto *codec = avcodec_find_decoder(AV_CODEC_ID_APNG);
    if (!format || !codec) return false;
    auto d = std::make_unique<Decoder>();
    d->size = size;
    // Force the APNG demuxer and read only from the verified memory buffer.
    auto *buffer = static_cast<uint8_t *>(av_malloc(32768));
    if (!buffer) return false;
    d->io = avio_alloc_context(buffer, 32768, 0, &file, [](void *opaque, uint8_t *dst, int length) {
        const auto n = static_cast<QIODevice *>(opaque)->read(reinterpret_cast<char *>(dst), length);
        return n > 0 ? int(n) : AVERROR_EOF;
    }, nullptr, [](void *opaque, int64_t offset, int whence) -> int64_t {
        auto &source = *static_cast<QIODevice *>(opaque);
        if (whence == AVSEEK_SIZE) return source.size();
        if (whence != SEEK_SET || offset < 0 || offset > source.size()) return AVERROR(EINVAL);
        return source.seek(offset) ? offset : AVERROR(EIO);
    });
    if (!d->io) { av_free(buffer); return false; }
    d->input = avformat_alloc_context();
    if (!d->input || !d->packet || !d->frame) return false;
    d->input->pb = d->io;
    d->input->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (avformat_open_input(&d->input, nullptr, format, nullptr) < 0 || d->input->nb_streams != 1) return false;
    auto *params = d->input->streams[0]->codecpar;
    d->codec = avcodec_alloc_context3(codec);
    if (!d->codec || params->codec_id != AV_CODEC_ID_APNG || QSize(params->width, params->height) != size
        || avcodec_parameters_to_context(d->codec, params) < 0) return false;
    d->codec->max_pixels = 4000000;
    d->codec->thread_count = 1;
    if (avcodec_open2(d->codec, codec, nullptr) < 0) return false;
    decoder = std::move(d);
    return true;
}

QImage Apng::next(int &delay) {
    auto &d = *decoder;
    av_packet_unref(d.packet);
    if (av_read_frame(d.input, d.packet) < 0 || avcodec_send_packet(d.codec, d.packet) < 0
        || avcodec_receive_frame(d.codec, d.frame) < 0) return {};
    auto *frame = d.frame;
    if (QSize(frame->width, frame->height) != d.size) return {};
    delay = int(std::clamp<int64_t>(av_rescale_q(d.packet->duration, d.input->streams[0]->time_base, {1, 1000}), 0, INT_MAX));
    d.scale = sws_getCachedContext(d.scale, frame->width, frame->height, AVPixelFormat(frame->format),
        frame->width, frame->height, AV_PIX_FMT_RGBA, SWS_POINT, nullptr, nullptr, nullptr);
    if (!d.scale) return {};
    QImage image(d.size, QImage::Format_RGBA8888);
    if (image.isNull()) return {};
    uint8_t *dst[] = {image.bits(), nullptr, nullptr, nullptr};
    int stride[] = {int(image.bytesPerLine()), 0, 0, 0};
    if (sws_scale(d.scale, frame->data, frame->linesize, 0, frame->height, dst, stride) != frame->height) return {};
    return image;
}
