#ifndef WIDGET_H
#define WIDGET_H

#include <QWidget>
#include <QLabel>
#include<QPushButton>
#include <QVBoxLayout>
#include<QHBoxLayout>
#include<QScreen>
#include<QRect>
#include<QImage>
#include"camera.h"
#include<QComboBox>
#include<QElapsedTimer>
#include <QThread>
#include<QCheckBox>

class Widget : public QWidget
{
    Q_OBJECT

public:
    Widget(QWidget *parent = nullptr);
    ~Widget();

signals:
    void sigStartCapture();
    void sigStopCapture();





private slots:
//pushbutton and widget:
        void onLoadImageClicked();
        void onScanCamerasClicked();

        void onStartCameraCliked();
        void onStopCameraCliked();
//widget and camera:
        void onCamerasFound(const QList<int> &cameraList);
        void onCamerasError(const QString &message);
        void onCameraStatus(const QString &message);
        void onNewframe(const QImage&frame);


        //imgageProcessor
        void onProcessingToggled(bool checked);
        void onProcessingChangeMode(int index);
        void onSetingButtonCliked();

        //Parermer adjust

        void onCannyLowSliderChanged(int value);
        void onCannyHighSliderChanged(int value);
        void onHoughSliderChanged(int value);
        void onSettingsDialogClosed();
        void initSetingsDialog();

private:
    void setupUI();
    void loadTestImage();
    void setupProcessingControls();

private:
    QScreen *m_screen;
    QRect m_rect;
    QLabel *m_imageLabel;
    QLabel *m_cameraLabel;
    QLabel *statusLabel;
    QLabel *fpsLabel;

    QPushButton *m_scanCamera_button;
    QPushButton *load_button;
    QPushButton *clear_button;
    QPushButton *startButton;
    QPushButton *stopButton;

    QHBoxLayout *main_layout;
    QVBoxLayout *imgage_status_layout;
    QVBoxLayout *main_contrl_layout;

    QHBoxLayout *contrl_layout;
    QHBoxLayout *contrl_layout_camera;

    QHBoxLayout *statusLayout;

    int pfsCount;
    int currentFPS;
    QElapsedTimer fpsTimer;       // FPS计时器

    QComboBox * m_cameraCombox;
    QImage m_currentImage;
    QPixmap m_cachedPixmap; // 缓存缩放后的图像
    Camera *m_camera;
    QThread *m_cameraThread; // Camera Thread


    //processor
    QCheckBox *m_processingCheckBox;
    QComboBox *m_processingModeComboBox;
    QPushButton *m_settingsButton;
    QLabel *m_modeLabel;
    QLabel *m_statusLabel;
    // 参数调节相关
    QDialog *m_settingsDialog;
    QSlider *m_cannyLowSlider;
    QSlider *m_cannyHighSlider;
    QSlider *m_houghSlider;
    QLabel *m_cannyLowValueLabel;
    QLabel *m_cannyHighValueLabel;
    QLabel *m_houghValueLabel;

    void updateCachedPixmap(); // 更新缓存的辅助函数
    void updateButtonStates(bool capturing);
    void updateImageDisplay();
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

};
#endif // WIDGET_H
