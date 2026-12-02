#ifndef VIDEODECODER_H
#define VIDEODECODER_H

#include <QObject>
#include <QImage>
#include <QString>

// FFmpeg 是 C 库，C++ 要用 extern "C" 包住头文件，
// 否则链接时函数名会被 C++ 改编（name mangling），报 undefined reference。
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

// 视频解码器：只负责把视频文件里的压缩画面解成一张张 QImage。
// 它不认识界面、不认识按钮、也不认识声音——只干视频这一件事。
class VideoDecoder : public QObject
{
    Q_OBJECT
public:
    explicit VideoDecoder(QObject *parent = nullptr);  // parent 让 Qt 自动帮我们释放内存
    ~VideoDecoder();

    // 打开视频文件，准备好解码器。成功返回 true。
    bool open(const QString &path);

    // 解出下一帧画面。outPtsSeconds 把这一帧的时间戳(秒)带出去给同步逻辑用；
    // 不想要时间戳就传 nullptr（默认值），老代码不用改也能调用。
    QImage decodeNextFrame(double *outPtsSeconds = nullptr);

    void close();  // 关闭文件、释放资源；换视频或停止播放时调用

private:
    AVFormatContext *fmt_ = nullptr;   // "档案袋"：装整个文件的流信息
    AVCodecContext *ctx_ = nullptr;    // 视频解码"机器"
    AVPacket *pkt_ = nullptr;          // 周转箱：装从文件读出的压缩包
    AVFrame *frame_ = nullptr;         // 周转箱：装解出来的原始画面帧
    int videoIndex_ = -1;              // 视频流是第几条流
};

#endif // VIDEODECODER_H
