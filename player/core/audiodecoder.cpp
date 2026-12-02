#include "audiodecoder.h"
#include <QDebug>

AudioDecoder::AudioDecoder(QObject *parent) : QObject(parent) {}

AudioDecoder::~AudioDecoder()
{
    close();
}

void AudioDecoder::close()
{
    // 后造的先释放；free 系列传 &，把指针划成 nullptr 防悬空
    if (audioFrame_) av_frame_free(&audioFrame_);
    if (audioPkt_)   av_packet_free(&audioPkt_);
    if (swrCtx_)     swr_free(&swrCtx_);
    if (audioCtx_)   avcodec_free_context(&audioCtx_);
    if (audioFmt_)   avformat_close_input(&audioFmt_);

    audioFrame_ = nullptr;
    audioPkt_ = nullptr;
    swrCtx_ = nullptr;
    audioCtx_ = nullptr;
    audioFmt_ = nullptr;
    audioIndex_ = -1;
    audioFirstFrame_ = true;   // 换视频要重新校准时钟
    audioStartPts_ = 0.0;
}

bool AudioDecoder::open(const QString &path)
{
    close();
    QByteArray ba = path.toUtf8();
    const char *url = ba.constData();

    if (avformat_open_input(&audioFmt_, url, nullptr, nullptr) < 0) return false;
    avformat_find_stream_info(audioFmt_, nullptr);

    // 找音频流是第几条
    audioIndex_ = -1;
    for (unsigned int i = 0; i < audioFmt_->nb_streams; ++i) {
        if (audioFmt_->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            audioIndex_ = (int)i;
            break;
        }
    }
    if (audioIndex_ < 0) { close(); return false; }

    AVCodecParameters *par = audioFmt_->streams[audioIndex_]->codecpar;
    AVCodec *codec = avcodec_find_decoder(par->codec_id);
    audioCtx_ = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(audioCtx_, par);
    avcodec_open2(audioCtx_, codec, nullptr);

    // 建重采样器：把文件里的格式翻译成声卡吃的 44100/双声道/s16
    // 输入是单声道也没关系，swr 会自动复制到左右两个声道
    swrCtx_ = swr_alloc_set_opts(
        nullptr,
        av_get_default_channel_layout(outChannels_),       // 输出：双声道
        AV_SAMPLE_FMT_S16, outSampleRate_,                 // 输出：16位整数、44100Hz
        av_get_default_channel_layout(audioCtx_->channels),// 输入：文件本来的声道数
        audioCtx_->sample_fmt, audioCtx_->sample_rate,     // 输入：格式、采样率
        0, nullptr);
    swr_init(swrCtx_);   // 给"翻译器"通电，不调用后面转格式必失败

    audioPkt_ = av_packet_alloc();
    audioFrame_ = av_frame_alloc();
    return true;
}

QByteArray AudioDecoder::decodeNextChunk()
{
    QByteArray pcm;   // 默认空：没解出数据时返回它
    if (!audioFmt_ || !audioCtx_ || !swrCtx_) return pcm;

    while (true) {
        int ret = avcodec_receive_frame(audioCtx_, audioFrame_);  // 先问有没有成品
        if (ret == 0) {                                           // 拿到一帧音频
            int nb = audioFrame_->nb_samples;   // 这一帧的采样点数(1024)

            // 重采样后点数会变，多算点空间防止不够写
            int outNb = av_rescale_rnd(
                swr_get_delay(swrCtx_, audioCtx_->sample_rate) + nb,
                outSampleRate_, audioCtx_->sample_rate, AV_ROUND_UP);

            // 一块 PCM 的大小 = 采样数 × 声道数 × 2字节
            pcm.resize(outNb * outChannels_ * 2);
            uint8_t *dst[1] = { (uint8_t*)pcm.data() };
            int got = swr_convert(swrCtx_, dst, outNb,
                                  (const uint8_t**)audioFrame_->data, nb);
            if (got > 0) pcm.resize(got * outChannels_ * 2);  // 缩到实际写入大小
            else pcm.clear();
            av_frame_unref(audioFrame_);   // 帧清空，下轮复用
            return pcm;
        }

        // 这段时钟校准代码的位置和原文件保持一致，先不改变行为；
        // 等这一轮验收通过，我们再单独把它挪到 ret==0 分支里（那时读的 PTS 才准）。
        if (audioFirstFrame_) {
            AVStream *as = audioFmt_->streams[audioIndex_];
            double ptsSec = audioFrame_->pts * av_q2d(as->time_base);
            if (ptsSec < 0) ptsSec = 0.0;
            audioStartPts_ = ptsSec;
            audioFirstFrame_ = false;
        }

        if (ret == AVERROR(EAGAIN)) {  // 没成品：读包喂进去
            ret = av_read_frame(audioFmt_, audioPkt_);
            if (ret < 0) return pcm;   // 文件尾 = 播完

            if (audioPkt_->stream_index != audioIndex_) {  // 视频包跳过
                av_packet_unref(audioPkt_);
                continue;
            }
            avcodec_send_packet(audioCtx_, audioPkt_);  // 投料
            av_packet_unref(audioPkt_);                 // 指针不加 &
            continue;
        }
        return pcm;
    }
}
