#ifndef CAMERAWORKER_H
#define CAMERAWORKER_H

#include <QObject>
#include <QDebug>
#include <QImage>
#include <QList>
#include <QString>
#include <QThread>
#include <atomic>
#include <algorithm>
#include <QProcessEnvironment>
#include <opencv2/opencv.hpp>

struct CameraConfig // 摄像头配置
{
    int width = 720;
    int height = 1280;
    int fps = 30;
    int maxOpenRetries = 3;
    int maxEmptyFrames = 30;
};

class CameraWorker : public QObject
{
    Q_OBJECT

public:
    explicit CameraWorker(QObject* parent = nullptr);
    ~CameraWorker();
    static QList<int> availableCameraIndexes(int maxIndex = 8);

public slots:
    void start(int cameraIndex);
    void configure(int width, int height, int fps);
    void stop();

signals:
    void frameReady(const QImage& image);
    void errorOccurred(const QString& message);
    void cameraStatusChanged(const QString& status);


private:
    bool openCapture(cv::VideoCapture& cap, int cameraIndex);

    std::atomic<bool> isRunning;
    CameraConfig config;
};

#endif // CAMERAWORKER_H
