#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QThread>
#include <QImage>
#include <QMessageBox>
#include <QPixmap>
#include <QMetaObject>
#include <QLabel>
#include <QTableWidget>
#include <QTimer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QAbstractItemView>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTableWidgetItem>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDockWidget>
#include <QListWidget>
#include <QSettings>
#include <QAction>
#include <QMenuBar>

#include "SyncWorker.h"
#include "CameraWorker.h"
#include "LocalAiWorker.h"
#include "DatabaseManager.h"
#include "NetworkManager.h"
#include "ServerConfig.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

public slots:
    void onFrameReady(const QImage& image);
    void onAiResultReady(const AiResult& result);

private:
    void setupDatabase();
    void setupCamera();
    void setupAi();
    void setupSync();
    void recordLocalAttendance(const AiResult& result);
    QString saveCurrentFrame() const;
    float cosineSimilarity(const QVector<float>& a, const QVector<float>& b);

private slots:
    void onSyncRequested();
    void onUploadRequested();
    void onAuthSucceeded(const QString& msg);
    void onAuthFailed(const QString& msg);
    void onSyncSucceeded(const QJsonObject& result);
    void onSyncFailed(const QString& msg);
    void onUploadSucceeded(qint64 syncId, const QString& msg);
    void onUploadFailed(qint64 syncId, const QString& msg);
    void onRecognizeSucceeded(const QJsonObject& result);
    void onRecognizeFailed(const QString& msg);
    void onEmployeeDeleted(const qint64& employeeId);
    void onEmployeeUpdated(const QJsonObject& result);
private:
    QPixmap makeFacePic(const QRect& faceRect, QSize& targetSize);

    Ui::MainWindow *ui;
    QThread* cameraThread = nullptr;
    CameraWorker* cameraWorker = nullptr;
    QThread* aiThread = nullptr;
    LocalAiWorker* aiWorker = nullptr;
    QThread* syncThread = nullptr;
    SyncWorker* syncWorker = nullptr;
    QThread* networkThread = nullptr;
    NetworkManager* networkManager = nullptr;

    QImage currentFrame;
    AiResult latestAiResult;
    DatabaseManager database;
    QTimer aiTimer;
    QHash<qint64, QDateTime> lastAttendanceMap;
    QTimer cleanupTimer;
    QDateTime lastRecognitionRequestTime;
    bool recognitionPending = false;

};
#endif // MAINWINDOW_H
