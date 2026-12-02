#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include <QDebug>
#include <QFileDialog>
#include <QImage>      // 下面声明 img 变量要用
#include <QPixmap>     // QPixmap::fromImage 要用



MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    // 让视频画面在框里居中显示：竖版视频缩放后左右有黑边，
    // 不设这个，画面会贴着左边，黑边全在右边，看着歪。
    // 设一次即可，之后每一帧的画面都会自动居中。
    ui->videoLabel->setAlignment(Qt::AlignCenter);

    videoDecoder_ = new VideoDecoder(this);
    audioDecoder_ = new AudioDecoder(this);
    playTimer_ = new QTimer(this);
    connect(playTimer_, &QTimer::timeout, this, &MainWindow::onPlayTimerTimeout);
    audioTimer_ = new QTimer(this);
    connect(audioTimer_, &QTimer::timeout, this, &MainWindow::onAudioTimerTimeout);

}
MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::on_playButton_clicked()
{
    if (playTimer_->isActive()) {
        playTimer_->stop();
        audioTimer_->stop();
        if (audioOutput_) {
            // ★ 新增：先把音量瞬间归零，堵住"暂停后还在响"的尾巴。
            // suspend() 不清空缓冲区，setVolume(0) 才是真正的"立刻静音"。
            audioOutput_->setVolume(0.0);
            audioOutput_->suspend();
        }
        ui->playButton->setText("播放");
    } else {
        playTimer_->start(30);
        audioTimer_->start(20);
        if (audioOutput_) {
            audioOutput_->resume();
            // ★ 新增：恢复时把音量调回来，否则一直是静音
            audioOutput_->setVolume(1.0);
        }
        ui->playButton->setText("暂停");
    }

}

void MainWindow::on_stopButton_clicked()
{
    pendingImage_ = QImage();
    pendingPts_ = -1.0;
    playTimer_->stop();
    audioTimer_->stop();
    if (audioOutput_) { audioOutput_->stop(); delete audioOutput_; audioOutput_ = nullptr; audioDevice_ = nullptr; }
    videoDecoder_->close();    // 关视频
    audioDecoder_->close();    // 关音频
    ui->videoLabel->clear();
    ui->playButton->setText("播放");
}


void MainWindow::on_openButton_clicked()
{
    pendingImage_ = QImage();
    pendingPts_ = -1.0;
    QString path = QFileDialog::getOpenFileName(
        this, "打开视频", QString(),
        "视频文件 (*.mp4 *.mkv *.avi);;所有文件 (*)");
    if (path.isEmpty()) return;

    // 重新打开前，先清掉上一次的声卡对象
    if (audioOutput_) { audioOutput_->stop(); delete audioOutput_; audioOutput_ = nullptr; audioDevice_ = nullptr; }

    if (!videoDecoder_->open(path)) return;   // 打开视频，失败就不往下走
    audioDecoder_->open(path);                // 打开音频（没音频也能看画面）


    // 配置声音格式：必须和解码层的输出一致（44100/双声道/16位整数）
    QAudioFormat format;
    format.setSampleRate(44100);
    format.setChannelCount(2);
    format.setSampleSize(16);
    format.setCodec("audio/pcm");
    format.setByteOrder(QAudioFormat::LittleEndian);
    format.setSampleType(QAudioFormat::SignedInt);

    // 万一虚拟机声卡不支持这个格式，退回它最接近的格式
    QAudioDeviceInfo info(QAudioDeviceInfo::defaultOutputDevice());
    if (!info.isFormatSupported(format))
        format = info.nearestFormat(format);

    audioOutput_ = new QAudioOutput(format, this);
    // 新增：把缓冲区压到 8KB（约 46 毫秒）。
    // 缓冲区越小，排队越少，延迟越低；太小会卡顿，8192 是个稳妥值。
    audioOutput_->setBufferSize(8192);
    audioDevice_ = audioOutput_->start();              // 打开管道，开始播放

    audioTimer_->start(20);                            // 每20ms送一块声音
    playTimer_->start(30);
    ui->playButton->setText("暂停");
}

void MainWindow::onPlayTimerTimeout()
{
    // ===== 情况A：手里有攒着的帧，判断它到没到显示时间 =====
    if (!pendingImage_.isNull()) {
        // 情况A的音频时钟也要校准：加上音频流在文件里的起点
        double audioClock = audioDecoder_->audioStartPts()
                          + audioOutput_->processedUSecs() / 1000000.0;

        if (pendingPts_ > audioClock + 0.05) {
            // 音频还没追上，继续等，绝不 sleep 卡界面
            return;
        }
        // 按"框的当前大小"缩放：拖窗口时框变大，这里每帧读到新尺寸，画面就跟着变大
        QPixmap pix = QPixmap::fromImage(pendingImage_);
        ui->videoLabel->setPixmap(pix.scaled(
            ui->videoLabel->size(),           // 实时取框当前大小——窗口变大它也变大
            Qt::KeepAspectRatio,              // 保持比例，人不变形
            Qt::SmoothTransformation));       // 平滑缩放，画面更细腻
        pendingImage_ = QImage();
        pendingPts_ = -1.0;
        return;
    }

    // ===== 情况B：没攒帧，解一帧新的 =====
    double videoPts = -1.0;
    QImage img = videoDecoder_->decodeNextFrame(&videoPts);   // 解画面找视频解码器
    if (img.isNull()) { playTimer_->stop(); return; }   // 播完

    // 音频时钟 = 音频流起点 + 声卡已播秒数，这样才和视频PTS同一把尺子
    // 音频流起点要问音频解码器（不是视频的！）
    // 音频时钟同样问音频解码器
    double audioClock = audioDecoder_->audioStartPts()
                      + audioOutput_->processedUSecs() / 1000000.0;

    double diff = videoPts - audioClock;

    if (diff > 0.05) {
        pendingImage_ = img;
        pendingPts_ = videoPts;
        return;
    }
    if (diff < -0.15) {

        return;
    }

    // 同样按框当前大小缩放，两处保持一致
    QPixmap pix = QPixmap::fromImage(img);
    ui->videoLabel->setPixmap(pix.scaled(
        ui->videoLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));

}


void MainWindow::onAudioTimerTimeout()
{
    // —— 门禁1：管道还在吗？声卡对象被 stop 删掉后就别碰它 ——
    if (!audioDevice_ || !audioOutput_) return;

    // —— 诊断日志A：打印声卡当前状态和缓冲区空位 ——
    // state() 有三种：IdleState(空闲/还没开动)、ActiveState(正在播放)、SuspendedState(挂起)
    // bytesFree() = 内部缓冲区还能塞多少字节
    // 如果这里反复看到 IdleState + bytesFree()=0，就坐实了嫌疑①
    // —— 取一块解码+重采样后的 PCM 数据 ——
    QByteArray pcm = audioDecoder_->decodeNextChunk();   // 取声音找音频解码器
    // —— 诊断日志B：这块数据有多大？ ——
    // 正常应该有 4096 字节左右(1024采样×2声道×2字节)
    // 如果一直是 0，说明卡在嫌疑②或解码层，根本没数据出来

    if (pcm.isEmpty()) return;             // 空数据就不写了（播完或没解出）

    // 缓冲区空位比数据还小，就截断到能装下的量，避免溢出
    if (pcm.size() > audioOutput_->bytesFree())
        pcm.resize(audioOutput_->bytesFree());
    audioDevice_->write(pcm);

}
