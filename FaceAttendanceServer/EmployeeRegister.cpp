#include "EmployeeRegister.h"
#include "ui_EmployeeRegister.h"


EmployeeRegister::EmployeeRegister(QWidget *parent) :QWidget(parent),ui(new Ui::EmployeeRegister),
    mCameraTimer(new QTimer(this)), mCountdownTimer(new QTimer(this)), mCountdown(5), mModelsLoaded(false)
{
    ui->setupUi(this);
	connect(ui->registerPushButton, &QPushButton::clicked, this, &EmployeeRegister::onRegisterPushButtonClicked);
    connect(ui->clearPushButton, &QPushButton::clicked, this, &EmployeeRegister::onClearPushButtonClicked);
    connect(ui->byFilePushButton, &QPushButton::clicked, this, &EmployeeRegister::onByFilePushButtonClicked);
	connect(ui->byCameraPushButton, &QPushButton::clicked, this, &EmployeeRegister::onByCameraPushButtonClicked);

    connect(mCameraTimer, &QTimer::timeout, this, &EmployeeRegister::updateCameraFrame);
    connect(mCountdownTimer, &QTimer::timeout, this, &EmployeeRegister::countdownCamera);

    connect(this, &EmployeeRegister::employeeUpdated, &WebSocketServer::instance(), &WebSocketServer::onEmployeeUpdated);

	// 加载人脸检测器模型与特征提取器模型
    const bool faceModelLoadedOK = mFaceDetector.load();
    const bool embeddingModelLoadedOK = mFaceEmbedding.load();
    mModelsLoaded = faceModelLoadedOK && embeddingModelLoadedOK;
    if (mModelsLoaded)
    {
        LOG_INFO("HTTP Server: 人脸检测器模型与特征提取器模型文件加载完毕，可以进行ai人脸检测");
        ui->registerInfolLabel->setText("AI模型加载成功，可以进行人脸注册");
        ui->registerInfolLabel->setStyleSheet("color: green;");
    }
    else
    {
        LOG_ERROR("HTTP Server: 人脸检测器模型或特征提取器模型文件加载失败！");
		ui->registerInfolLabel->setText("AI模型加载失败，无法进行人脸注册");
		ui->registerInfolLabel->setStyleSheet("color: red;");
    }
}

EmployeeRegister::~EmployeeRegister()
{
    if(mCamera.isOpened()) 
    {
        mCamera.release();
    }
    delete ui;
}

void EmployeeRegister::setEditMode(qint64 employeeId)
{
    // 清空旧数据
    onClearPushButtonClicked();
    if(employeeId == -1)
    {
        mEditMode = false;
        ui->registerPushButton->setText("确认添加");
        setWindowTitle("新增员工");
    }
    else
    {
        mEditMode = true;
        mEditEmployeeId = employeeId;
        // 加载数据
        QSqlDatabase db = SqlConnPool::instance().getConn();
        if (!db.isOpen())
        {
            QMessageBox::warning(this, "错误", "数据库连接失败");
            return;
        }
        DatabaseManager dbManager;
        EmployeeInfo employeeInfo;
        FaceInfo faceInfo;
        if (!dbManager.findEmployeeByEmployeeId(db, employeeId, employeeInfo))
        {
            QMessageBox::warning(this, "错误", "未找到该员工的个人信息数据");
            return;
        }
        if (!dbManager.findFaceFeaturesByEmployeeId(db, employeeId, faceInfo))
        {
            QMessageBox::warning(this, "错误", "未找到该员工的人脸特征信息数据");
            return;
        }
        // 填充界面
        ui->nameLineEdit->setText(employeeInfo.name);
        ui->departmentLineEdit->setText(employeeInfo.department);
        ui->phoneNumberLineEdit->setText(employeeInfo.phoneNumber);
        if (employeeInfo.gender == "男") ui->maleRadioButton->setChecked(true);
        else if (employeeInfo.gender == "女") ui->femaleRadioButton->setChecked(true);
        mCurrentPhotoPath = employeeInfo.photoPath;
        mCreateAt = employeeInfo.createdAt;
        mCurrentFeatureBlob = faceInfo.featureBlob;
        // 加载照片（若有）
        if (!employeeInfo.photoPath.isEmpty() && QFile::exists(employeeInfo.photoPath))
        {
            QPixmap pix(employeeInfo.photoPath);
            ui->facePhotoLabel->setPixmap(pix.scaled(ui->facePhotoLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
        ui->registerPushButton->setText("保存修改");
        setWindowTitle("编辑员工");
    }
    // 更改界面提示（可选）
    if (mModelsLoaded)
    {
        ui->registerInfolLabel->setText("AI模型加载成功，可以进行人脸注册");
        ui->registerInfolLabel->setStyleSheet("color: green;");
    }
    else
    {
        ui->registerInfolLabel->setText("AI模型加载失败，无法进行人脸注册");
        ui->registerInfolLabel->setStyleSheet("color: red;");
    }
}

void EmployeeRegister::onClearPushButtonClicked()
{
    ui->nameLineEdit->clear();
    ui->departmentLineEdit->clear();
    ui->phoneNumberLineEdit->clear();
    ui->maleRadioButton->setChecked(false);
    ui->femaleRadioButton->setChecked(false);
    ui->facePhotoLabel->clear();
    ui->registerInfolLabel->clear();
    mCurrentFeatureBlob.clear();
    mCurrentPhotoPath.clear();
	mCurrentFrame = cv::Mat();
    if(mCamera.isOpened()) 
    {
        mCamera.release();
        mCameraTimer->stop();
        mCountdownTimer->stop();
    }
    ui->byCameraPushButton->setEnabled(true);
    ui->byCameraPushButton->setText("通过摄像头\n上传照片");
}

void EmployeeRegister::onByFilePushButtonClicked()
{
    if(!mModelsLoaded)
    {
        QMessageBox::warning(this, "错误", "AI模型未加载，无法使用人脸识别！");
        return;
    }
    QString fileName = QFileDialog::getOpenFileName(this, "选择人脸照片", "", "Images (*.png *.jpg *.jpeg *.bmp)");
    if(fileName.isEmpty()) return;
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) return;
    QByteArray data = file.readAll();
    std::vector<uchar> buf(data.begin(), data.end());
    cv::Mat frame = cv::imdecode(buf, cv::IMREAD_COLOR);
    if(frame.empty()) 
    {
        ui->registerInfolLabel->setText("图片格式错误");
        ui->registerInfolLabel->setStyleSheet("color: red;");
        return;
    }
	mCurrentFrame = frame.clone();
    showImageToLabel(mCurrentFrame);
    if (!extractFaceFeature(mCurrentFrame))
    {
        return;
    }
}

void EmployeeRegister::onByCameraPushButtonClicked()
{
    if(!mModelsLoaded)
    {
        QMessageBox::warning(this, "错误", "AI模型未加载，无法使用人脸识别！");
        return;
    }
    if(mCamera.isOpened()) return;
    if(!mCamera.open(0)) 
    {
        QMessageBox::warning(this, "错误", "无法打开摄像头");
        return;
    }

    ui->byCameraPushButton->setEnabled(false);
    mCountdown = 5;
    ui->registerInfolLabel->setText(QString("5s后进行人脸拍摄，请将人脸对准摄像头 (%1)").arg(mCountdown));
    ui->registerInfolLabel->setStyleSheet("color: blue;");
    mCameraTimer->start(33); // ~30 FPS
    mCountdownTimer->start(1000); // 1 sec tick
}

void EmployeeRegister::onRegisterPushButtonClicked()
{
    if (ui->nameLineEdit->text().isEmpty() || ui->departmentLineEdit->text().isEmpty() || ui->phoneNumberLineEdit->text().isEmpty())
    {
        QMessageBox::warning(this, "提示", "请填写完整的员工信息");
        return;
    }
    if (!ui->maleRadioButton->isChecked() && !ui->femaleRadioButton->isChecked())
    {
        QMessageBox::warning(this, "提示", "请选择员工性别");
        return;
    }
    if (mCurrentFeatureBlob.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先通过文件或摄像头录入人脸数据");
        return;
    }
    // --- 获取数据库连接 ---
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isValid() || !db.isOpen())
    {
        LOG_ERROR("数据库连接无效或未打开");
        QMessageBox::warning(this, "错误", "数据库连接失败，请检查配置");
        return;
    }
    // --- 开启事务 ---
    if (!db.transaction())
    {
        LOG_ERROR("开启事务失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库事务启动失败，请重试");
        return;
    }
    EmployeeInfo info;
    FaceInfo face;
    EmployeeSyncInfo syncInfo;
    if(mEditMode)
    {
        info.employeeId = mEditEmployeeId;
        info.name = ui->nameLineEdit->text();
        info.department = ui->departmentLineEdit->text();
        info.phoneNumber = ui->phoneNumberLineEdit->text();
        info.gender = ui->maleRadioButton->isChecked() ? "男" : "女";
        info.photoPath = mCurrentPhotoPath;
        info.updatedAt = QDateTime::currentDateTime();
        face.employeeId = mEditEmployeeId;
        face.featureBlob = mCurrentFeatureBlob;
        // 插入员工信息和人脸特征
        try
        {
            if (!dbManager.updateEmployee(db, info))
            {
                db.rollback();
                QMessageBox::warning(this, "结果", "员工信息更新数据库失败，请联系管理员");
                return;
            }
            if (!dbManager.updateFaceFeature(db, face))
            {
                db.rollback();
                QMessageBox::warning(this, "结果", "人脸特征更新数据库失败，请联系管理员");
                return;
            }
            if (!db.commit())
            {
                LOG_ERROR("提交事务失败: " + db.lastError().text());
                db.rollback();
                QMessageBox::warning(this, "错误", "数据库提交失败，请重试");
                return;
            }
            syncInfo.employeeId = info.employeeId;
            syncInfo.name = info.name;
            syncInfo.department = info.department;
            syncInfo.featureBlob = face.featureBlob;
            syncInfo.updatedAt = info.updatedAt;
            syncInfo.createdAt = mCreateAt;
            emit employeeUpdated(syncInfo);
			LOG_INFO("员工信息及人脸特征更新成功，员工工号: " + QString::number(info.employeeId));
            QMessageBox::information(this, "结果", "员工信息及人脸特征更新成功");
        }
        catch (const std::exception& e)
        {
            db.rollback();
            LOG_ERROR("异常发生，已回滚事务: " + QString::fromStdString(e.what()));
            QMessageBox::critical(this, "错误", "系统异常，请检查日志");
            return;
        }
        catch (...)
        {
            db.rollback();
            LOG_ERROR("未知异常，已回滚事务");
            QMessageBox::critical(this, "错误", "系统异常，请检查日志");
            return;
        }
    }
    else
    {
        // 生成员工工号
        if (!dbManager.createEmployeeId(db, info.employeeId))
        {
            db.rollback();
            QMessageBox::warning(this, "错误", "生成员工工号失败，请重试");
            return;
        }
        // 填充员工信息
        info.name = ui->nameLineEdit->text();
        info.department = ui->departmentLineEdit->text();
        info.phoneNumber = ui->phoneNumberLineEdit->text();
        info.gender = ui->maleRadioButton->isChecked() ? "男" : "女";
        info.updatedAt = QDateTime::currentDateTime();
        // 填充人脸特征信息
        face.employeeId = info.employeeId;
        face.featureBlob = mCurrentFeatureBlob;
        // 保存照片到本地
        if (!saveFacePhoto(mCurrentFrame, info.name))
        {
            db.rollback();
            QMessageBox::warning(this, "错误", "保存照片失败，请重试");
            return;
        }
        info.photoPath = mCurrentPhotoPath;
        // 插入员工信息和人脸特征
        try
        {
            if (!dbManager.insertEmployee(db, info))
            {
                db.rollback();
                QMessageBox::warning(this, "结果", "员工信息录入数据库失败，请联系管理员");
                return;
            }
            if (!dbManager.insertFaceFeature(db, face))
            {
                db.rollback();
                QMessageBox::warning(this, "结果", "人脸特征录入数据库失败，请联系管理员");
                return;
            }
            if (!db.commit())
            {
                LOG_ERROR("提交事务失败: " + db.lastError().text());
                db.rollback();
                QMessageBox::warning(this, "错误", "数据库提交失败，请重试");
                return;
            }
            syncInfo.employeeId = info.employeeId;
            syncInfo.name = info.name;
            syncInfo.department = info.department;
            syncInfo.featureBlob = face.featureBlob;
            syncInfo.updatedAt = info.updatedAt;
            syncInfo.createdAt = info.updatedAt;
            emit employeeUpdated(syncInfo);
			LOG_INFO("员工信息及人脸特征录入成功，员工工号: " + QString::number(info.employeeId));
            QMessageBox::information(this, "结果", "员工信息及人脸特征录入成功");
        }
        catch (const std::exception& e)
        {
            db.rollback();
            LOG_ERROR("异常发生，已回滚事务: " + QString::fromStdString(e.what()));
            QMessageBox::critical(this, "错误", "系统异常，请检查日志");
            return;
        }
        catch (...)
        {
            db.rollback();
            LOG_ERROR("未知异常，已回滚事务");
            QMessageBox::critical(this, "错误", "系统异常，请检查日志");
            return;
        }
    }

}

void EmployeeRegister::updateCameraFrame()
{
    if(mCamera.read(mCurrentFrame))
    {
        showImageToLabel(mCurrentFrame);
    }
}

void EmployeeRegister::countdownCamera()
{
    mCountdown--;
    if(mCountdown > 0)
    {
        ui->registerInfolLabel->setText(QString("5s后进行人脸拍摄，请将人脸对准摄像头 (%1)").arg(mCountdown));
    } 
    else 
    {
        mCameraTimer->stop();
        mCountdownTimer->stop();
        mCamera.release();
        ui->byCameraPushButton->setEnabled(true);
        ui->byCameraPushButton->setText("通过摄像头\n上传照片");
        if(mCurrentFrame.empty())
        {
            ui->registerInfolLabel->setText("未获取到摄像头画面");
            ui->registerInfolLabel->setStyleSheet("color: red;");
            return;
        }
        if(!extractFaceFeature(mCurrentFrame))
        {
            return;
        }
    }
}

void EmployeeRegister::showImageToLabel(const cv::Mat& mat)
{
    cv::Mat rgb;
    cv::cvtColor(mat, rgb, cv::COLOR_BGR2RGB);
    QImage img(rgb.data, rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888);
    QPixmap pixmap = QPixmap::fromImage(img);
    ui->facePhotoLabel->setPixmap(pixmap.scaled(ui->facePhotoLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
// 保存图片到项目photo目录
bool EmployeeRegister::saveFacePhoto(const cv::Mat& facePhoto, const QString& name)
{
    // 创建photo目录（若不存在）
    QString appDir = QCoreApplication::applicationDirPath();
    QString photoDir = appDir + "/photos";
    QDir dir;
    if (!dir.exists(photoDir)) 
    {
        if (!dir.mkpath(photoDir)) 
        {
            LOG_ERROR("无法创建照片目录: " + photoDir);
            ui->registerInfolLabel->setText("创建照片目录失败");
            ui->registerInfolLabel->setStyleSheet("color: red;");
            return false;
        }
    }
    // 生成文件名
	QString time = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    QString safeName = name;
    safeName.replace(QRegularExpression("[<>:\"/\\\\|?*]"), "_"); // 替换非法字符
	safeName = safeName.trimmed();
    if (safeName.isEmpty()) safeName = "unknown";
    QString newFileName = time + "_" + safeName +  ".jpg";
    QString destPath = photoDir + "/" + newFileName;
    // 4. 将 cv::Mat 转换为 QImage
    QImage qimg;
    int type = facePhoto.type();
    if (type == CV_8UC3) {
        // 彩色图 (BGR) -> 转换为 RGB 以适配 QImage 的 Format_RGB888
        cv::Mat rgb;
        cv::cvtColor(facePhoto, rgb, cv::COLOR_BGR2RGB);
        // 使用 rgb.data 构造 QImage，注意 step 需要与 cv::Mat 的 step 一致
        qimg = QImage(rgb.data, rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888);
        // 因为 rgb 是局部变量，QImage 不会拷贝数据，需要确保数据生命周期足够长
        // 此处我们立即保存，所以可以；如果要在 QImage 中保留，应使用 clone()
        // 为安全起见，可将数据拷贝一份
        qimg = qimg.copy(); // 深拷贝，以便 rgb 释放后数据依然有效
    } else if (type == CV_8UC1) {
        // 灰度图
        qimg = QImage(facePhoto.data, facePhoto.cols, facePhoto.rows, facePhoto.step, QImage::Format_Grayscale8);
        qimg = qimg.copy(); // 深拷贝
    } else {
        // 其他格式（如 4 通道等），可自行扩展转换
        LOG_ERROR("不支持的 cv::Mat 类型: " + QString::number(type));
        ui->registerInfolLabel->setText("图像格式不支持");
        ui->registerInfolLabel->setStyleSheet("color: red;");
        return false;
    }

    // 5. 保存图像 (QImage::save 直接支持 Unicode 路径)
    if (!qimg.save(destPath, "JPG", 95)) { // 质量参数 95 (0-100)
        LOG_ERROR("保存人脸照片失败: " + destPath);
        ui->registerInfolLabel->setText("保存人脸照片失败");
        ui->registerInfolLabel->setStyleSheet("color: red;");
        mCurrentPhotoPath.clear();
        return false;
    }

    // 6. 记录成功
    mCurrentPhotoPath = destPath;
    LOG_INFO("保存人脸照片成功: " + destPath);
    ui->registerInfolLabel->setText("人脸照片保存成功");
    ui->registerInfolLabel->setStyleSheet("color: green;");
    return true;
}

bool EmployeeRegister::extractFaceFeature(const cv::Mat& frame)
{
    ui->registerInfolLabel->setText("正在进行人脸检测，请稍候...");
    ui->registerInfolLabel->setStyleSheet("color: orange;");
    // 人脸检测
    FaceDetectionResult det = mFaceDetector.detect(frame);
    if (!det.found)
    {
        ui->registerInfolLabel->setText("未检测到人脸，请重试");
        ui->registerInfolLabel->setStyleSheet("color:red;");
        mCurrentFeatureBlob.clear();
        return false;
    }
    // 特征提取
    FaceEmbeddingResult embRes = mFaceEmbedding.extract(frame, det);
    if (!embRes.ready)
    {
        ui->registerInfolLabel->setText("特征提取失败");
        ui->registerInfolLabel->setStyleSheet("color:red;");
        mCurrentFeatureBlob.clear();
        return false;
    }
    // 保存512维特征
    mCurrentFeatureBlob = QByteArray(reinterpret_cast<const char*>(embRes.embedding.data()),
                                        static_cast<int>(embRes.embedding.size() * sizeof(float)));
    ui->registerInfolLabel->setText("人脸验证通过");
    ui->registerInfolLabel->setStyleSheet("color:green;");
    return true;
}

