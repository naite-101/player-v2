#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include "core/videodecoder.h"
#include "core/audiodecoder.h"
#include <QTimer>
#include <QAudioOutput>
#include <QAudioFormat>
#include <QIODevice>
#include <QImage>


QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();
    VideoDecoder *videoDecoder_ = nullptr;   // 管画面
    AudioDecoder *audioDecoder_ = nullptr;   // 管声音


private slots:
    void on_openButton_clicked();

    void on_playButton_clicked();

    void on_stopButton_clicked();

    void onPlayTimerTimeout();

    void onAudioTimerTimeout();             // 音频定时器每次触发时执行

private:
    Ui::MainWindow *ui;
    QTimer *playTimer_;
    QAudioOutput *audioOutput_ = nullptr;   // 声卡出口
    QIODevice *audioDevice_ = nullptr;      // 往声卡写数据的管道
    QTimer *audioTimer_ = nullptr;          // 定时往声卡送数据
    // 同步用：暂时攒着、还没轮到显示的那一帧
    QImage pendingImage_;
    // 这一帧的时间戳(秒)；-1 表示当前没有攒帧
    double pendingPts_ = -1.0;


};
#endif // MAINWINDOW_H
