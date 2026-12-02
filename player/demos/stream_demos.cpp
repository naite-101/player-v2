// ============================================================================
// demos/stream_demos.cpp —— 学习演示代码归档
//
// 这里放的是学习阶段写的"演示函数"，它们【不参与正式播放】。
// 正式播放用的是 core/ 里的 VideoDecoder 和 AudioDecoder。
//
// 为什么函数前面没有 MediaDecoder:: 了？
//   原来的 MediaDecoder 类要拆成 VideoDecoder + AudioDecoder，这个类会消失。
//   这些演示函数本来就是独立的学习代码，不依赖任何类，
//   所以去掉类名前缀、改成独立函数，起名加 demo 前缀方便识别。
// ============================================================================

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/pixdesc.h>
#include <libavutil/rational.h>
#include <libavutil/samplefmt.h>
#include <libswscale/swscale.h>
}
#include <QString>
#include <QImage>
#include <QDebug>

// ===== 演示1：打印文件里有哪些流（视频/音频） =====
void demoPrintStreams(const QString &path)
{
    QByteArray ba = path.toUtf8();        // Qt 字符串 → UTF-8 字节数组
    const char *url = ba.constData();     // 取出 C 字符串（ba 必须活着，url 才有效）

    AVFormatContext *fmt = nullptr;       // 装整个文件信息的"档案袋"
    int ret = avformat_open_input(&fmt, url, nullptr, nullptr);  // 打开文件
    if (ret < 0) {                        // 负数 = 打开失败
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, errbuf, sizeof(errbuf));  // 把错误码翻译成人话
        qDebug() << "打开失败:" << errbuf;
        return;
    }

    ret = avformat_find_stream_info(fmt, nullptr);  // 读取流信息
    if (ret < 0) {
        qDebug() << "读取流信息失败";
        avformat_close_input(&fmt);       // 失败了也要关门，别占着资源
        return;
    }

    qDebug() << "流数量:" << fmt->nb_streams;
    for (unsigned int i = 0; i < fmt->nb_streams; ++i) {
        AVStream *st = fmt->streams[i];
        const char *type = "未知";
        if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO)      type = "视频";
        else if (st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) type = "音频";
        qDebug() << "流" << i << type
                 << "编码:" << avcodec_get_name(st->codecpar->codec_id);
    }
    avformat_close_input(&fmt);           // 用完关门
}

// ===== 演示2：读前30个包，看时间戳 =====
void demoReadPackets(const QString &path)
{
    QByteArray ba = path.toUtf8();
    const char *url = ba.constData();

    AVFormatContext *fmt = nullptr;
    if (avformat_open_input(&fmt, url, nullptr, nullptr) < 0) return;
    avformat_find_stream_info(fmt, nullptr);

    qDebug() << "===== 开始读包 =====";
    int count = 0;
    AVPacket pkt;                         // 栈上对象，下面 unref 要加 &

    while (count < 30) {                  // 先只看 30 个，别刷屏
        int ret = av_read_frame(fmt, &pkt);
        if (ret < 0) break;               // 文件读完或出错

        AVStream *st = fmt->streams[pkt.stream_index];
        const char *type = (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) ? "视频" : "音频";
        double seconds = pkt.pts * av_q2d(st->time_base);  // 时间戳 × 时间基 = 秒
        qDebug() << "包" << count << type
                 << "size:" << pkt.size
                 << "pts:" << pkt.pts
                 << "≈" << QString::number(seconds, 'f', 3) << "秒";

        av_packet_unref(&pkt);            // 栈对象，unref 要加 &
        ++count;
    }
    avformat_close_input(&fmt);
}

// ===== 演示3：解第一帧画面 =====
QImage demoDecodeFirstFrame(const QString &path)
{
    QImage image;                         // 默认空图：失败时返回它
    QByteArray ba = path.toUtf8();
    const char *url = ba.constData();

    AVFormatContext *fmt = nullptr;
    if (avformat_open_input(&fmt, url, nullptr, nullptr) < 0) return image;
    avformat_find_stream_info(fmt, nullptr);

    // 1. 找出视频流编号
    int videoIndex = -1;
    for (unsigned int i = 0; i < fmt->nb_streams; ++i) {
        if (fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoIndex = (int)i;
            break;
        }
    }
    if (videoIndex < 0) { avformat_close_input(&fmt); return image; }

    // 2. 找解码器、配置、开机
    AVStream *st = fmt->streams[videoIndex];
    AVCodecParameters *par = st->codecpar;
    AVCodec *codec = avcodec_find_decoder(par->codec_id);
    AVCodecContext *ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(ctx, par);
    avcodec_open2(ctx, codec, nullptr);

    // 3. 造周转箱：pkt 装压缩包，frame 装解出来的帧
    AVPacket *pkt = av_packet_alloc();    // 指针版，下面 unref 不加 &
    AVFrame *frame = av_frame_alloc();

    while (av_read_frame(fmt, pkt) >= 0) {
        if (pkt->stream_index != videoIndex) {   // 不是视频包就跳过
            av_packet_unref(pkt);
            continue;
        }
        avcodec_send_packet(ctx, pkt);           // 投料
        int ret = avcodec_receive_frame(ctx, frame);  // 取成品
        if (ret == 0) {                          // 拿到一帧
            int w = frame->width;
            int h = frame->height;
            image = QImage(w, h, QImage::Format_RGB32);
            SwsContext *sws = sws_getContext(    // YUV → RGB 转换器
                w, h, (AVPixelFormat)frame->format,
                w, h, AV_PIX_FMT_BGRA,
                SWS_BILINEAR, nullptr, nullptr, nullptr);
            uint8_t *dst[1] = { image.bits() };
            int dstStride[1] = { image.bytesPerLine() };
            sws_scale(sws, frame->data, frame->linesize, 0, h, dst, dstStride);
            sws_freeContext(sws);                // 用完释放
            break;
        }
        av_packet_unref(pkt);                    // 指针版不加 &
    }

    // 4. 收尾：后造的先释放；free 系列要加 &
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&ctx);
    avformat_close_input(&fmt);
    return image;
}

// ===== 演示4：打印音频参数 =====
void demoDecodeFirstAudioFrame(const QString &path)
{
    QByteArray ba = path.toUtf8();
    const char *url = ba.constData();

    AVFormatContext *fmt = nullptr;
    if (avformat_open_input(&fmt, url, nullptr, nullptr) < 0) return;
    avformat_find_stream_info(fmt, nullptr);

    // 1. 找音频流
    int audioIndex = -1;
    for (unsigned int i = 0; i < fmt->nb_streams; ++i) {
        if (fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            audioIndex = (int)i;
            break;
        }
    }
    if (audioIndex < 0) { avformat_close_input(&fmt); return; }

    // 2. 打印解码前的参数
    AVCodecParameters *par = fmt->streams[audioIndex]->codecpar;
    qDebug() << "===== 音频流参数（解码前）=====";
    qDebug() << "采样率:" << par->sample_rate << "Hz";
    qDebug() << "声道数:" << par->channels;
    qDebug() << "采样格式:" << av_get_sample_fmt_name((AVSampleFormat)par->format);

    // 3. 找解码器、开机
    AVCodec *codec = avcodec_find_decoder(par->codec_id);
    AVCodecContext *ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(ctx, par);
    avcodec_open2(ctx, codec, nullptr);

    // 4. 周转箱
    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();

    // 5. 读包 → 解码 → 取第一帧
    while (av_read_frame(fmt, pkt) >= 0) {
        if (pkt->stream_index != audioIndex) {
            av_packet_unref(pkt);
            continue;
        }
        avcodec_send_packet(ctx, pkt);
        int ret = avcodec_receive_frame(ctx, frame);
        if (ret == 0) {
            qDebug() << "===== 第一帧音频（解码后）=====";
            qDebug() << "采样率:" << frame->sample_rate << "Hz";
            qDebug() << "声道数:" << frame->channels;
            qDebug() << "采样格式:" << av_get_sample_fmt_name((AVSampleFormat)frame->format);
            qDebug() << "这一帧的采样点数:" << frame->nb_samples;
            break;
        }
        av_packet_unref(pkt);
    }

    // 6. 收尾：后造的先释放；free 系列要加 &
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&ctx);
    avformat_close_input(&fmt);
}
