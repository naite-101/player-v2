#include "mainwindow.h"
#include "./ui_mainwindow.h"
#include <QDebug>
#include <QFileDialog>
#include <QImage>      // 下面声明 img 变量要用
#include <QPixmap>     // QPixmap::fromImage 要用
#include <QApplication>   // qApp：代表整个程序的指针，装全局过滤器要用
#include <QEvent>         // 事件基类：下面用 event->type() 需要它的完整定义
#include <QKeyEvent>      // 键盘事件：判断"按的是不是 Esc"要用




MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    // 门卫改驻"总部"：装在 qApp 上，程序里所有事件都会先经过它。
    // 为什么换：QLabel 不收键盘焦点，装在它身上抓不到 Esc。
    // 不删原来那行的话，双击事件会被处理两次，全屏切两次=没切。
    ui->videoLabel->setAlignment(Qt::AlignCenter);
    ui->videoLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    ui->videoLabel->setMinimumSize(0, 0);
    ui->verticalLayout_3->setStretch(0, 1);

    qApp->installEventFilter(this);



    videoDecoder_ = new VideoDecoder(this);
    audioDecoder_ = new AudioDecoder(this);
    playTimer_ = new QTimer(this);
    connect(playTimer_, &QTimer::timeout, this, &MainWindow::onPlayTimerTimeout);
    audioTimer_ = new QTimer(this);
    connect(audioTimer_, &QTimer::timeout, this, &MainWindow::onAudioTimerTimeout);
    // 音量滑条的值一变，就通知 onVolumeChanged。
    // valueChanged(int) 是滑条自带的信号，拖动时把新值(0~100)送出来。
    // ui->volumeSlider 是第 1 条在 Designer 里起的名字。
    connect(ui->volumeSlider, &QSlider::valueChanged,
            this, &MainWindow::onVolumeChanged);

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
            audioOutput_->setVolume(currentVolume_);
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
     audioOutput_->setVolume(currentVolume_);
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
        // 攒着的帧到期了，交给 showFrame 去显示。
        // 原来那四行缩放代码已经搬进 showFrame 里了，这里只管调用。
        showFrame(pendingImage_);

        // 这两行是同步逻辑，不是缩放逻辑，必须保留！
        // 显示完了就把"攒着的帧"清空、时间戳复位，否则下一帧会误以为手里还有货。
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
    // 新解出来的帧不用等，直接显示。
    showFrame(img);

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
void MainWindow::showFrame(const QImage& img)
{
    // 防御性检查：如果传进来的是一张空图片，直接返回。
    // 为什么：空图缩放会出问题，而且没意义。宁可什么也不显示。
    if (img.isNull()) return;

    // 把这一帧的原图存进成员变量，给第 6 条 resizeEvent 重画时用。
    // 为什么是现在存：每一帧显示时顺手存，窗口变大时手上就有原图可重画。
    // 注意存的是原图 img，不是缩放后的结果 —— 缩放后的是"小抄"，
    // 窗口再变大时拿小抄放大就会糊，必须拿原图重新缩。
    currentFrame_ = img;

    // QImage → QPixmap：QImage 是纯数据（像底片），
    // QPixmap 是能直接画到屏幕上的图（像洗出来的照片）。
    // 显示前必须先转一下，这是 Qt 的规矩。
    QPixmap pix = QPixmap::fromImage(img);

    // scaled = 按指定尺寸缩放，三个参数的含义：
    // ① ui->videoLabel->size() —— 目标尺寸，实时取"框现在多大"。
    //    这是竖屏视频能自适应、拖窗口能跟着变的关键。
    // ② Qt::KeepAspectRatio —— 保持宽高比。不写这个，人会被拉扁。
    // ③ Qt::SmoothTransformation —— 平滑缩放，画质更细腻。
    ui->videoLabel->setPixmap(pix.scaled(
        ui->videoLabel->size(),
        Qt::KeepAspectRatio,
        Qt::SmoothTransformation));
}
bool MainWindow::eventFilter(QObject *obj, QEvent *event)
{
    // obj   = 收到事件的控件
    // event = 事件本身（一次点击/一次按键，都是一个"信封"）

    // ===== 情况1：双击视频区 → 切换全屏 =====
    // MouseButtonDblClick 就是"双击"这个信封的类型。
    if (obj == ui->videoLabel && event->type() == QEvent::MouseButtonDblClick) {
        toggleFullScreen();  // 通知切换（第 5 条才填这个函数）
        return true;         // 我处理完了，别再往下传给标签自己
    }

    // ===== 情况2：全屏时按 Esc → 退出全屏 =====
    if (event->type() == QEvent::KeyPress) {
        // 键盘信封要"拆开"成 QKeyEvent，才能问按的是哪个键。
        // 好比信封上写着"按键"，得打开才知道里面是 A 还是 Esc。
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape && isFullScreen()) {
            toggleFullScreen();  // 当前是全屏，切换后就退回正常窗口
            return true;
        }
    }

    // 其他事件一律放行，不干涉。
    // 为什么返回 false：按钮点击、滑块拖动都得照常工作，不能误伤。
    return false;
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    // 先让父类处理窗口变化，这是 Qt 的规矩，不能省。
    // 为什么不省：父类要更新内部状态，跳过它可能有奇怪的显示问题。
    QMainWindow::resizeEvent(event);

    // 窗口大小变了（包括进入/退出全屏、拖窗口边缘），
    // 就把存下来的当前帧原图，按 videoLabel 的新尺寸重新缩放贴上去。
    if (!currentFrame_.isNull()) {   // 空图说明还没打开视频，跳过
        // 这里调用 showFrame(currentFrame_) 而不是直接写缩放代码：
        // 好处是缩放规则只有一份（就在 showFrame 里），改一处两处都生效。
        showFrame(currentFrame_);
    }
}



void MainWindow::toggleFullScreen()
{
    // 直接问 Qt："我现在是不是全屏？"——它自己维护状态，永远准确。
    // 不自己存 bool 的原因：全屏状态可能被别的地方改（比如系统快捷键），
    // 自己记的变量不会跟着变，就会判断错。
    if (isFullScreen()) {

        // 当前是全屏 → 退回正常窗口。
        // showNormal() 会恢复到进入全屏之前的窗口大小和位置，
        // 不用我们自己记旧尺寸。
        showNormal();

    } else {

        // 当前是正常窗口 → 进入全屏。
        // 这里让【整个主窗口】全屏，视频标签在布局里会跟着一起撑大。
        // 好处：不用单独处理视频控件的位置和大小，布局自动搞定。
        showFullScreen();
    }

    // 注意：Esc 退出不用在这里写 —— 第 4 条的 eventFilter 已经处理了，
    // 它认出 Esc 后也会调用本函数，走上面的 isFullScreen() 分支退回。
}



void MainWindow::onVolumeChanged(int value)
{
    // value 是滑条送来的 0~100 整数。
    // 声卡的 setVolume() 要 0.0~1.0 的小数，所以要换算。
    // 必须除 100.0（带小数点）：50 / 100.0 = 0.5 才对；
    // 写成 50 / 100 会做整数除法得 0，音量就只剩静音了。
    currentVolume_ = value / 100.0;

    // 声卡对象可能还不存在（还没打开视频），这时只记值，不碰声卡。
    if (audioOutput_) {
        audioOutput_->setVolume(currentVolume_);
    }
}
