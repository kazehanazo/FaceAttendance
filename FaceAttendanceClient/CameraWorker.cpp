#include "CameraWorker.h"

CameraWorker::CameraWorker(QObject* parent): QObject(parent), isRunning(false) {}

CameraWorker::~CameraWorker()
{
    stop();
}

QList<int> CameraWorker::availableCameraIndexes(int maxIndex)
{
    // 搜索可用的摄像头数量
    QList<int> indexes;
    // 根据操作系统选择后端
    int backend = cv::CAP_ANY;
#ifdef Q_OS_LINUX
    backend = cv::CAP_V4L2;          // Linux：V4L2 直接访问
#elif defined(Q_OS_WIN)
    backend = cv::CAP_ANY;         // Windows：DirectShow（稳定兼容）
#elif defined(Q_OS_MACOS)
    backend = cv::CAP_AVFOUNDATION;  // macOS：AVFoundation
#endif
    cv::VideoCapture cap;
    for (int i = 0; i < maxIndex; ++i)
    {
        cap.open(i, backend);
        if (cap.isOpened()) 
        {
            indexes.append(i);
            cap.release();
            break;
        }
    }
    return indexes;
}

void CameraWorker::start(int cameraIndex)
{
    if (isRunning)
    {
        qWarning() << "Camera worker already running";
        return;
    }
    cv::VideoCapture cap;
    if (!openCapture(cap, cameraIndex))
    {
        qWarning() << "Failed to open camera after retries";
        return;
    }
    isRunning = true;
    qDebug() << QString("Camera %1 started").arg(cameraIndex);
    cv::Mat frame;
    int emptyFrames = 0;
    while (isRunning)
    {
        if (!cap.read(frame))
        {
            emptyFrames++;
            if (emptyFrames >= config.maxEmptyFrames)
            {
                qWarning() << "Camera read failed, reopening...";
                cap.release();
                if (!openCapture(cap, cameraIndex))
                {
                    qWarning() << "Failed to reopen camera, stopping";
                    break;
                }
                emptyFrames = 0;
            }
            QThread::msleep(10);
            continue;
        }
        if (frame.empty())
        {
            QThread::msleep(10);
            continue;
        }
        emptyFrames = 0;   // 复位空帧计数
        cv::Mat rgb;
        cv::cvtColor(frame, rgb, cv::COLOR_BGR2RGB);
        QImage image(rgb.data, rgb.cols, rgb.rows, static_cast<int>(rgb.step), QImage::Format_RGB888);
        emit frameReady(image.copy());  // 深拷贝
        // 控制帧率
        int delayMs = static_cast<int>(1000.0 / std::max(1, config.fps));
        QThread::msleep(delayMs);
    }
    cap.release();
    isRunning = false;
    qDebug() << "Camera worker stopped";
}

void CameraWorker::configure(int width, int height, int fps)
{
    config.width = width;
    config.height = height;
    config.fps = fps;
}

void CameraWorker::stop()
{
    isRunning = false;
}

bool CameraWorker::openCapture(cv::VideoCapture& cap, int cameraIndex)
{

    for (int attempt = 1; attempt <= config.maxOpenRetries; ++attempt)
    {

        qDebug() << QString("Opening camera %1, attempt %2").arg(cameraIndex).arg(attempt);
        cap.release(); // 确保之前的资源被释放
        // 根据操作系统选择后端
        int backend = cv::CAP_ANY;
#ifdef Q_OS_LINUX
        backend = cv::CAP_V4L2;
#endif
        cap.open(cameraIndex, backend);
        if (!cap.isOpened())
        {
            qWarning() << "Failed to open camera" << cameraIndex << "with backend" << backend;
            QThread::msleep(500);
            continue;
        }
        // 设置分辨率与帧率（有些摄像头可能不支持，忽略错误）
        cap.set(cv::CAP_PROP_FRAME_WIDTH, config.width);
        cap.set(cv::CAP_PROP_FRAME_HEIGHT, config.height);
        cap.set(cv::CAP_PROP_FPS, config.fps);
// #ifdef Q_OS_LINUX
//         // 尝试使用 MJPEG 格式减少延迟（可选，不影响打开成功率）
//         cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M','J','P','G'));
// #endif
        return true;
    }
    return false;
}

