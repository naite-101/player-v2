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

class QObject;       // 事件的接收人（谁收到了这次点击）
class QEvent;        // 事件本身（一次点击/一次按键就是一个"信封"）
class QResizeEvent;  // 窗口大小变化事件（窗口被拉大缩小时的信封）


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

    void toggleFullScreen();  // 双击视频区时调用：在"全屏"和"正常"之间切换

    void onVolumeChanged(int value);





private:
    Ui::MainWindow *ui;
    QTimer *playTimer_;
    QAudioOutput *audioOutput_ = nullptr;   // 声卡出口
    QIODevice *audioDevice_ = nullptr;      // 往声卡写数据的管道
    QTimer *audioTimer_ = nullptr;          // 定时往声卡送数据

    QImage pendingImage_;

    double pendingPts_ = -1.0;

    void showFrame(const QImage& img);

    bool eventFilter(QObject *obj, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

    QImage currentFrame_;

    qreal currentVolume_ = 1.0;




};
#endif // MAINWINDOW_H
