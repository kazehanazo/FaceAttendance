#include "MainWindow.h"
#include "ui_MainWindow.h"

MainWindow::MainWindow(QWidget *parent): QMainWindow(parent), ui(new Ui::MainWindow)
{
    qRegisterMetaType<employeeInfo>("employeeInfo");
    qRegisterMetaType<QList<employeeInfo>>("QList<employeeInfo>");
    ui->setupUi(this);
    setupDatabase();
    setupCamera();
    setupAi();
    setupSync();
    ui->checkTypeWidget->setVisible(false);
}

MainWindow::~MainWindow()
{
    aiTimer.stop();
    if (cameraWorker)
    {
        cameraWorker->stop();
    }
    if (cameraThread)
    {
        cameraThread->quit();
        cameraThread->wait(3000);
    }
    if (aiThread)
    {
        aiThread->quit();
        aiThread->wait(3000);
    }
    if (syncWorker)
    {
        QMetaObject::invokeMethod(syncWorker, "stop", Qt::QueuedConnection);
    }
    if (syncThread)
    {
        syncThread->quit();
        syncThread->wait(3000);
    }
    if (networkManager)
    {
        QMetaObject::invokeMethod(networkManager, "disconnectWebSocket", Qt::QueuedConnection);
    }
    if (networkThread)
    {
        networkThread->quit();
        networkThread->wait(3000);
    }
    delete ui;
}

void MainWindow::setupDatabase()
{
    const QString dbPath = QDir(QCoreApplication::applicationDirPath()).filePath("attendance_client.db");
    if (!database.open(dbPath) || !database.initTables())
    {
        QMessageBox::critical(this, "Database Error", "初始化本地 SQLite 数据库失败。");
        return;
    }
}

void MainWindow::setupCamera()
{
    // 先获取可用索引
    QList<int> available = CameraWorker::availableCameraIndexes(5);
    if (available.isEmpty())
    {
        qCritical() << "No camera found!";
        return;
    }
    // 使用第一个可用索引
    int cameraIndex = available.first();

    cameraThread = new QThread(this);
    cameraWorker = new CameraWorker();
    cameraWorker->moveToThread(cameraThread);

    connect(cameraThread, &QThread::finished, cameraWorker, &QObject::deleteLater);
    connect(cameraWorker, &CameraWorker::frameReady, this, &MainWindow::onFrameReady, Qt::QueuedConnection);
    cameraThread->start();
    QMetaObject::invokeMethod(cameraWorker, "configure", Qt::QueuedConnection,
                              Q_ARG(int, 1280), Q_ARG(int, 720), Q_ARG(int, 60));
    QMetaObject::invokeMethod(cameraWorker, "start", Qt::QueuedConnection, Q_ARG(int, cameraIndex));
}

void MainWindow::setupAi()
{
    qRegisterMetaType<AiResult>("AiResult");
    qRegisterMetaType<QVector<float>>("QVector<float>");

    aiThread = new QThread(this);
    aiWorker = new LocalAiWorker();
    aiWorker->moveToThread(aiThread);

    connect(aiThread, &QThread::finished, aiWorker, &QObject::deleteLater);
    connect(aiWorker, &LocalAiWorker::aiResultReady, this, &MainWindow::onAiResultReady, Qt::QueuedConnection);
    connect(aiWorker, &LocalAiWorker::recognizeSucceeded, this, &MainWindow::onRecognizeSucceeded, Qt::QueuedConnection);
    connect(aiWorker, &LocalAiWorker::recognizeFailed, this, &MainWindow::onRecognizeFailed, Qt::QueuedConnection);
    QMetaObject::invokeMethod(aiWorker, "updateEmployees", Qt::QueuedConnection, Q_ARG(QList<employeeInfo>, database.findAllemployeeInfo()));
    aiThread->start();
    QMetaObject::invokeMethod(aiWorker, "initializeModels", Qt::QueuedConnection); // 初始化模型
    // 定时触发 AI 处理：每 1.2 秒处理当前帧
    aiTimer.setInterval(1200);
    connect(&aiTimer, &QTimer::timeout, this, [this]() {
        if (!currentFrame.isNull() && aiWorker)
        {
            QMetaObject::invokeMethod(aiWorker, "processFrame", Qt::QueuedConnection, Q_ARG(QImage, currentFrame));
        }
    });
    aiTimer.start();
    // 定时触发本地考勤记录缓存清除
    cleanupTimer.setInterval(60000);
    connect(&cleanupTimer, &QTimer::timeout, this, [this]() {
        const QDateTime now = QDateTime::currentDateTime();
        auto it = lastAttendanceMap.begin();
        while (it != lastAttendanceMap.end())
        {
            if (it.value().secsTo(now) > 300)
            {
                it = lastAttendanceMap.erase(it);
            }
            else
            {
                ++it;
            }
        }
    });
    cleanupTimer.start();
}

void MainWindow::setupSync()
{
    // 设置网络管理器相关参数
    const QUrl httpUrl(ServerConfig::instance().serverUrl());
    const QUrl wsUrl(ServerConfig::instance().wsUrl());
    const QString deviceId = ServerConfig::instance().deviceId();
    const QString deviceSecret = ServerConfig::instance().deviceSecret();
    if (deviceId.isEmpty() || deviceSecret.isEmpty())
    {
        QMessageBox::critical(this, "设备未配置","设备ID或密钥未正确配置，请打开 config/config.ini 文件，\n设置正确的 Device/Id 和 Device/Secret 值。\n\n当前值：\n"
                                "Device/Id = " + (deviceId.isEmpty() ? "(空)" : deviceId) + "\nDevice/Secret = " + (deviceSecret.isEmpty() ? "(空)" : "(已隐藏)"));
        return; // 终止初始化，考勤机将停留在“未配置”状态
    }
    // 创建 networkManager 和 syncWorker 对象及线程
    networkThread = new QThread(this);
    networkManager= new NetworkManager();
    networkManager->moveToThread(networkThread);
    connect(networkThread, &QThread::finished, networkManager, &QObject::deleteLater);
    syncThread = new QThread(this);
    syncWorker = new SyncWorker();
    syncWorker->moveToThread(syncThread);
    connect(syncThread, &QThread::finished, syncWorker, &QObject::deleteLater);
    // 处理认证信息回传
    connect(networkManager, &NetworkManager::authSucceeded, this, &MainWindow::onAuthSucceeded, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::authFailed, this, &MainWindow::onAuthFailed, Qt::QueuedConnection);
    // 处理同步员工信息回传
    connect(syncWorker, &SyncWorker::syncRequested, this, &MainWindow::onSyncRequested, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::syncSucceeded, this, &MainWindow::onSyncSucceeded, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::syncFailed, this, &MainWindow::onSyncFailed, Qt::QueuedConnection);
    // 处理上传考勤记录信息回传
    connect(syncWorker, &SyncWorker::uploadRequested, this, &MainWindow::onUploadRequested, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::uploadSucceeded, this, &MainWindow::onUploadSucceeded, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::uploadFailed, this, &MainWindow::onUploadFailed, Qt::QueuedConnection);
    // 处理人脸识别信息回传
    connect(networkManager, &NetworkManager::recognizeSucceeded, this, &MainWindow::onRecognizeSucceeded, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::recognizeFailed, this, &MainWindow::onRecognizeFailed, Qt::QueuedConnection);
    // 处理webSokcet信息回传
    connect(networkManager, &NetworkManager::employeeDeleted, this, &MainWindow::onEmployeeDeleted, Qt::QueuedConnection);
    connect(networkManager, &NetworkManager::employeeUpdated, this, &MainWindow::onEmployeeUpdated, Qt::QueuedConnection);
    // 设置Url并启动网络管理器线程
    QMetaObject::invokeMethod(networkManager, "setServerUrl", Qt::QueuedConnection, Q_ARG(QUrl, httpUrl));
    QMetaObject::invokeMethod(networkManager, "setWebSocketUrl", Qt::QueuedConnection, Q_ARG(QUrl, wsUrl));
    networkThread->start();
    QMetaObject::invokeMethod(networkManager, "init", Qt::QueuedConnection);
    // 启动同步信息线程
    QMetaObject::invokeMethod(syncWorker, "setOnline", Qt::QueuedConnection, Q_ARG(bool, false));
    QMetaObject::invokeMethod(syncWorker, "start", Qt::QueuedConnection);
    syncThread->start();
    // 启动设备认证
    QMetaObject::invokeMethod(networkManager, "authenticateDevice", Qt::QueuedConnection, Q_ARG(QString, deviceId), Q_ARG(QString, deviceSecret));
}
void MainWindow::onFrameReady(const QImage &image)
{
    QSize labelSize = ui->cameraLabel->size();
    if (labelSize.isEmpty()) return;

    currentFrame = image;
    QImage displayImage = image;
    // 绘制人脸框和关键点
    if (latestAiResult.faceDetected && !latestAiResult.faceBox.isNull())
    {
        QPainter painter(&displayImage);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(latestAiResult.livenessPassed ? QColor(47, 220, 137) : QColor(255, 190, 80), 4));
        painter.drawRect(latestAiResult.faceBox);
        for(const QPointF& pt : latestAiResult.landmarks)
        {
            painter.setBrush(Qt::red);
            painter.drawEllipse(pt, 3, 3);
        }
    }
    QImage scaledImage = displayImage.scaled(labelSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    ui->cameraLabel->setPixmap(QPixmap::fromImage(scaledImage));
}

void MainWindow::onAiResultReady(const AiResult &result)
{
    latestAiResult = result;
    ui->checkTypeWidget->setVisible(false);
    qDebug() << latestAiResult.message;
    // 如果活体检测通过且人脸特征准备好，则发送识别请求
    if (latestAiResult.livenessPassed && latestAiResult.embeddingReady && !latestAiResult.embedding.isEmpty())
    {
        const QDateTime now = QDateTime::currentDateTime();
        // 限制识别请求的频率：如果上次请求时间为空或距离现在超过 5 秒，则发送新请求
        if (!recognitionPending && (!lastRecognitionRequestTime.isValid() || lastRecognitionRequestTime.msecsTo(now) >= 5000))
        {
            recognitionPending = true;
            lastRecognitionRequestTime = now;
            if (networkManager && networkManager->isOnline()) // 若服务器在线上传识别请求
            {
                QMetaObject::invokeMethod(networkManager, "recognizeFaceEmbedding", Qt::QueuedConnection,
                                          Q_ARG(QVector<float>, latestAiResult.embedding));
            }
            else    // 服务器未在线时，进行本地识别
            {
                QMetaObject::invokeMethod(aiWorker, "recognizeLocal", Qt::QueuedConnection,
                                          Q_ARG(QVector<float>, latestAiResult.embedding));
            }
        }
    }
}
// 处理同步请求
void MainWindow::onSyncRequested()
{
    qDebug() << "客户端发起同步请求";
    const QString lastSyncTime = ServerConfig::instance().lastSyncTime();
    QMetaObject::invokeMethod(networkManager, "syncEmployees", Qt::QueuedConnection, Q_ARG(QString, lastSyncTime));
}

void MainWindow::onUploadRequested()
{
    qDebug() << "客户端发起上传记录请求";
    // 从数据库中获取待同步的记录，最多 50 条
    QList<QVariantMap> pending = database.findPendingSyncRecords(50);
    if (pending.isEmpty()) return;
    if (!networkManager) return;
    for (const QVariantMap& m : pending)
    {
        const qint64 syncId = m.value("sync_id").toLongLong();
        const QString payload = m.value("payload").toString();
        const QString imagePath = m.value("image_path").toString();
        // 将上传任务交给 NetworkManager 处理
        QMetaObject::invokeMethod(networkManager, "uploadAttendance", Qt::QueuedConnection,
                                  Q_ARG(qint64, syncId), Q_ARG(QString, payload), Q_ARG(QString, imagePath));
    }
}

void MainWindow::onAuthSucceeded(const QString &msg)
{
    qWarning() << "Server auth: " << msg;
    ui->deviceStatusLabel->setText("设备状态：在线模式");
    ui->deviceStatusLabel->setStyleSheet("color: green;");
    syncWorker->setOnline(true);
    // 立即同步一次员工数据（跨线程调用）
    QMetaObject::invokeMethod(networkManager, "syncEmployees", Qt::QueuedConnection,
                              Q_ARG(QString, ServerConfig::instance().lastSyncTime()));
    QMetaObject::invokeMethod(networkManager, "connectWebSocket", Qt::QueuedConnection);
}

void MainWindow::onAuthFailed(const QString &msg)
{
    qWarning() << "Server auth: " << msg;
    ui->deviceStatusLabel->setText("设备状态：离线模式");
    ui->deviceStatusLabel->setStyleSheet("color: red;");
}

void MainWindow::onSyncSucceeded(const QJsonObject &result)
{
    // 解析并批量更新/插入员工
    QJsonArray empArray = result.value("employees").toArray();
    QList<employeeInfo> empList;
    for (const auto& emp : empArray)
    {
        QJsonObject empObj = emp.toObject();
        employeeInfo info;
        info.employeeId = empObj.value("employeeId").toVariant().toLongLong();
        info.employeeName = empObj.value("employeeName").toString();
        info.department = empObj.value("department").toString();
        QString featureBase64 = empObj.value("feature").toString();
        info.feature = QByteArray::fromBase64(featureBase64.toUtf8());
        info.updatedAt = empObj.value("updatedAt").toString();
        info.createdAt = empObj.value("createdAt").toString();
        empList.append(info);
    }
    if(!empList.isEmpty())
    {
        if (!database.batchUpdateEmployees(empList))
        {
            qDebug() << "服务器员工信息同步写入数据库失败！";
            return;
        }
    }
    // 解析并批量删除员工
    QJsonArray deletedArray = result.value("deletedIds").toArray();
    QList<qint64> deleteIds;
    for (const auto& idVal : deletedArray)
    {
        deleteIds.append(idVal.toVariant().toLongLong());
    }
    if (!deleteIds.isEmpty())
    {
        if (!database.batchDeleteEmployees(deleteIds))
        {
            qDebug() << "批量删除本地员工失败！";
            return;
        }
    }
    // 从数据库读取全量员工，更新 AI Worker
    QList<employeeInfo> employeeList = database.findAllemployeeInfo();
    QMetaObject::invokeMethod(aiWorker, "updateEmployees",Qt::QueuedConnection, Q_ARG(QList<employeeInfo>, employeeList));
    // 更新同步时间
    QString serverTime = result.value("lastSyncTime").toString();
    if (serverTime.isEmpty())
    {
        serverTime = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    }
    ServerConfig::instance().setLastSyncTime(serverTime);
    ServerConfig::instance().save();
    qDebug() << "同步完成，员工总数：" << employeeList.size();
}

void MainWindow::onSyncFailed(const QString &msg)
{
    qDebug() << "服务器员工信息同步失败, result: " + msg;
}

void MainWindow::onUploadSucceeded(qint64 syncId, const QString &msg)
{
    database.removeSyncQueue(syncId);
    qDebug() << "上传考勤记录成功： " + msg;
}


void MainWindow::onUploadFailed(qint64 syncId, const QString &msg)
{
    qDebug() << QString("上传考勤记录失败, syncId: %1, result: %2").arg(syncId).arg(msg);
}

// 处理识别结果
void MainWindow::onRecognizeSucceeded(const QJsonObject& result)
{
    recognitionPending = false;
    ui->checkTypeWidget->setVisible(true);

    const bool ok = result.value("ok").toBool(false);
    const bool matched = result.value("matched").toBool(false);
    latestAiResult.employeeId = result.value("employeeId").toVariant().toLongLong();
    latestAiResult.employeeName = result.value("name").toString();
    latestAiResult.department = result.value("department").toString();
    qDebug() << result.value("msg").toString();
    if (!ok || !matched)
    {
        latestAiResult.checkType = "FAILED";
        ui->employeeIdLabel->setText("-------");
        ui->employeeNameLabel->setText("-------");
        ui->departmentLabel->setText("-------");
        ui->checkTimeLabel->setText("-------");
        ui->checkStatusLabel->setPixmap(QPixmap(":/pic/icon/error.png"));
        ui->ckeckTextLabel->setText("认证失败");
    }
    else
    {
        latestAiResult.checkType = "SUCCESS";
        ui->employeeIdLabel->setText(result.value("employeeId").toVariant().toString());
        ui->employeeNameLabel->setText(result.value("name").toString());
        ui->departmentLabel->setText(result.value("department").toString());
        ui->checkTimeLabel->setText(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
        ui->checkStatusLabel->setPixmap(QPixmap(":/pic/icon/right.png"));
        ui->ckeckTextLabel->setText("认证成功");
        // ---------- 截取并显示人脸 ----------
        if (!currentFrame.isNull() && !latestAiResult.faceBox.isNull())
        {
            QSize targetSize = ui->facePicLabel->size();
            QPixmap circularPixmap = makeFacePic(latestAiResult.faceBox, targetSize);
            ui->facePicLabel->setPixmap(circularPixmap);
        }
        recordLocalAttendance(latestAiResult);
    }
}

void MainWindow::onRecognizeFailed(const QString& msg)
{
    qWarning() << "Error: " << msg;
    ui->employeeIdLabel->setText("-------");
    ui->employeeNameLabel->setText("-------");
    ui->departmentLabel->setText("-------");
    ui->checkTimeLabel->setText("-------");
    ui->checkStatusLabel->setPixmap(QPixmap(":/pic/icon/error.png"));
    ui->ckeckTextLabel->setText("认证失败");
}

void MainWindow::onEmployeeDeleted(const qint64 &employeeId)
{
    if (database.deleteEmployee(employeeId))
    {
        // 从数据库读取最新员工列表
        QList<employeeInfo> empList = database.findAllemployeeInfo();
        QMetaObject::invokeMethod(aiWorker, "updateEmployees", Qt::QueuedConnection, Q_ARG(QList<employeeInfo>, empList));
        // 更新同步时间
        QString currentTime = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        ServerConfig::instance().setLastSyncTime(currentTime);
        ServerConfig::instance().save();
        qDebug() << "员工删除成功，已更新本地缓存和AI列表";
    }
    else qDebug() << "删除员工失败";

}

void MainWindow::onEmployeeUpdated(const QJsonObject &result)
{
    employeeInfo info;
    info.employeeId = result.value("employeeId").toVariant().toLongLong();
    info.employeeName = result.value("employeeName").toString();
    info.department = result.value("department").toString();
    QString featureBase64 = result.value("feature").toString();
    info.feature = QByteArray::fromBase64(featureBase64.toUtf8());
    info.updatedAt = result.value("updatedAt").toString();
    info.createdAt = result.value("createdAt").toString();
    if (database.insertEmployee(info))
    {
        // 重新加载全部员工
        QList<employeeInfo> empList = database.findAllemployeeInfo();
        QMetaObject::invokeMethod(aiWorker, "updateEmployees", Qt::QueuedConnection, Q_ARG(QList<employeeInfo>, empList));
        // 更新同步时间
        QString currentTime = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        ServerConfig::instance().setLastSyncTime(currentTime);
        ServerConfig::instance().save();
        qDebug() << "员工更新成功，已更新本地缓存和AI列表";
    }
    else qDebug() << "更新员工失败";
}
// 记录本地考勤
void MainWindow::recordLocalAttendance(const AiResult& result)
{
    const QDateTime now = QDateTime::currentDateTime();
    // 防重复：10 秒内同一人重复识别只记录一次
    auto it = lastAttendanceMap.find(result.employeeId);
    if (it != lastAttendanceMap.end())
    {
        if (it.value().secsTo(now) < 10)
        {
            qDebug() << "重复识别：" << result.employeeId;
            return;
        }
    }
	// 保存当前帧图像到本地
    const QString imagePath = saveCurrentFrame();
    bool ok = database.insertAttendance(result.employeeId, result.employeeName, result.department, imagePath);
    if (!ok) return;
    lastAttendanceMap[result.employeeId] = now;
}

QString MainWindow::saveCurrentFrame() const
{
    if (currentFrame.isNull()) return {};
    const QString dirPath = QDir(QCoreApplication::applicationDirPath()).filePath("attendance_images");
    QDir().mkpath(dirPath);
    const QString filePath = QDir(dirPath).filePath(QString("attendance_%1.jpg").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")));
    currentFrame.save(filePath, "JPG", 85);
    return filePath;
}

QPixmap MainWindow::makeFacePic(const QRect &faceRect, QSize &targetSize)
{
    QRect rect = faceRect.intersected(currentFrame.rect());
    if (rect.isEmpty()) return QPixmap();
    QImage faceImage = currentFrame.copy(rect);
    if (faceImage.isNull()) return QPixmap();
    if (targetSize.isEmpty()) targetSize = QSize(128, 128);
    // 缩放图像，保持宽高比，填满目标区域（居中裁剪效果）
    QImage scaled = faceImage.scaled(targetSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    // 截取中心区域
    int x = (scaled.width() - targetSize.width()) / 2;
    int y = (scaled.height() - targetSize.height()) / 2;
    QImage cropped = scaled.copy(QRect(x, y, targetSize.width(), targetSize.height()));
    // 创建透明背景的 QPixmap
    QPixmap pixmap(targetSize);
    pixmap.fill(Qt::transparent);
    // 用 QPainter 绘制圆形裁剪
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.addEllipse(0, 0, targetSize.width(), targetSize.height());
    painter.setClipPath(path);
    painter.drawImage(0, 0, cropped);
    painter.end();
    return pixmap;
}


