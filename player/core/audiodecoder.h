#ifndef AUDIODECODER_H
#define AUDIODECODER_H

#include <QObject>
#include <QByteArray>
#include <QString>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

// 音频解码器：只负责把音频文件里的压缩数据解成 PCM，并转成声卡认识的格式。
class AudioDecoder : public QObject
{
    Q_OBJECT
public:
    explicit AudioDecoder(QObject *parent = nullptr);
    ~AudioDecoder();

    bool open(const QString &path);          // 打开音频流，成功返回 true
    QByteArray decodeNextChunk();            // 解出下一块 PCM
    void close();                            // 关闭并释放资源

    // 音频流在文件里的时间起点(秒)。同步时用它校准音频时钟，
    // 否则"视频的文件时间"和"声卡的播放时间"是两把尺子，直接相减会错位。
    double audioStartPts() const { return audioStartPts_; }

private:
    AVFormatContext *audioFmt_ = nullptr;
    AVCodecContext *audioCtx_ = nullptr;
    SwrContext *swrCtx_ = nullptr;
    AVPacket *audioPkt_ = nullptr;
    AVFrame *audioFrame_ = nullptr;
    int audioIndex_ = -1;

    int outSampleRate_ = 44100;   // 输出采样率：声卡吃的固定值
    int outChannels_ = 2;         // 输出声道数：双声道
    double audioStartPts_ = 0.0;  // 音频流起点
    bool audioFirstFrame_ = true; // 是否还没记下起点
};

#endif // AUDIODECODER_H
