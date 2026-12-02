#include "videodecoder.h"   // 同目录，直接写文件名就能找到
#include <QDebug>

VideoDecoder::VideoDecoder(QObject *parent) : QObject(parent) {}

VideoDecoder::~VideoDecoder()
{
    close();   // 对象销毁时自动收尾，防止资源泄漏
}

void VideoDecoder::close()
{
    // 释放顺序：后造的先释放（和 open 里创建的顺序相反）
    // free 系列要传 &，把指针划成 nullptr，防止以后拿着作废地址继续用
    if (frame_) av_frame_free(&frame_);
    if (pkt_)   av_packet_free(&pkt_);
    if (ctx_)   avcodec_free_context(&ctx_);
    if (fmt_)   avformat_close_input(&fmt_);

    // 重置成员，下次 open 才不会误以为还开着
    frame_ = nullptr;
    pkt_ = nullptr;
    ctx_ = nullptr;
    fmt_ = nullptr;
    videoIndex_ = -1;
}

bool VideoDecoder::open(const QString &path)
{
    close();   // 上次要是开着先关掉，避免同时占两个文件

    QByteArray ba = path.toUtf8();      // QString → UTF-8 字节数组
    const char *url = ba.constData();   // 取出 C 字符串（ba 必须活着，url 才有效）

    if (avformat_open_input(&fmt_, url, nullptr, nullptr) < 0)
        return false;                   // 打不开就返回失败
    avformat_find_stream_info(fmt_, nullptr);

    // 找视频流是第几条
    videoIndex_ = -1;
    for (unsigned int i = 0; i < fmt_->nb_streams; ++i) {
        if (fmt_->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoIndex_ = (int)i;
            break;
        }
    }
    if (videoIndex_ < 0) { close(); return false; }  // 没视频流也算失败

    // 按流的参数找解码器、配置、开机
    AVCodecParameters *par = fmt_->streams[videoIndex_]->codecpar;
    AVCodec *codec = avcodec_find_decoder(par->codec_id);
    ctx_ = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(ctx_, par);
    avcodec_open2(ctx_, codec, nullptr);

    pkt_ = av_packet_alloc();   // 周转箱只造一次，反复用
    frame_ = av_frame_alloc();
    return true;
}

QImage VideoDecoder::decodeNextFrame(double *outPtsSeconds)
{
    QImage image;                              // 默认空图：失败/播完时返回它
    if (outPtsSeconds) *outPtsSeconds = -1.0;  // 出口先设 -1，表示这次没解出帧

    if (!fmt_ || !ctx_) return image;

    while (true) {
        int ret = avcodec_receive_frame(ctx_, frame_);  // 先问有没有成品
        if (ret == 0) {                                 // 0 = 拿到一帧
            // 算这一帧的文件时间戳：PTS × 时间基 = 秒
            AVStream *vs = fmt_->streams[videoIndex_];
            double ptsSeconds = frame_->best_effort_timestamp * av_q2d(vs->time_base);
            if (outPtsSeconds) *outPtsSeconds = ptsSeconds;

            // YUV → RGB 转换（原逻辑，一个字没变）
            int w = frame_->width;
            int h = frame_->height;
            image = QImage(w, h, QImage::Format_RGB32);
            SwsContext *sws = sws_getContext(
                w, h, (AVPixelFormat)frame_->format,
                w, h, AV_PIX_FMT_BGRA,
                SWS_BILINEAR, nullptr, nullptr, nullptr);
            uint8_t *dst[1] = { image.bits() };
            int dstStride[1] = { image.bytesPerLine() };
            sws_scale(sws, frame_->data, frame_->linesize, 0, h, dst, dstStride);
            sws_freeContext(sws);
            return image;
        }

        if (ret == AVERROR(EAGAIN)) {  // 没成品：读包喂进去
            ret = av_read_frame(fmt_, pkt_);
            if (ret < 0) return image;  // 读到文件尾 = 播完，返回空图
            if (pkt_->stream_index != videoIndex_) {  // 音频包跳过
                av_packet_unref(pkt_);
                continue;
            }
            avcodec_send_packet(ctx_, pkt_);  // 投料
            av_packet_unref(pkt_);            // pkt_ 是指针，不加 &
            continue;
        }
        return image;  // 其他错误 = 空图
    }
}
