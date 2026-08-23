#ifndef EMPLOYEEREGISTER_H
#define EMPLOYEEREGISTER_H

#pragma once

#include <QWidget>
#include <QTimer>
#include <QByteArray>
#include <opencv2/opencv.hpp>
#include <QFileDialog>
#include <QMessageBox>
#include <QImage>
#include <QDir>
#include <QCoreApplication>
#include <QRegularExpression>
#include <QDateTime>
#include "FaceDetector.h"
#include "FaceEmbedding.h"
#include "WebSocketServer.h"
#include "DatabaseManager.h"
#include "SqlConnPool.h"
#include "Log.h"

namespace Ui {
class EmployeeRegister;
}

class EmployeeRegister : public QWidget
{
    Q_OBJECT

public:
    explicit EmployeeRegister(QWidget *parent = nullptr);
    ~EmployeeRegister();
    void setEditMode(int64 employeeId);

signals:
    void employeeUpdated(const EmployeeSyncInfo& info);

private slots:
    void onClearPushButtonClicked();
    void onByFilePushButtonClicked();
    void onByCameraPushButtonClicked();
    void onRegisterPushButtonClicked();
    void updateCameraFrame();
    void countdownCamera();

private:
    void showImageToLabel(const cv::Mat& mat);
	bool saveFacePhoto(const cv::Mat& facePhoto, const QString& name);
	bool extractFaceFeature(const cv::Mat& frame);

    Ui::EmployeeRegister *ui;
    bool mEditMode = false;
    qint64 mEditEmployeeId = 0;
    FaceDetector mFaceDetector;
    FaceEmbedding mFaceEmbedding;
    QString mCurrentPhotoPath;
    QDateTime mCreateAt;
    QByteArray mCurrentFeatureBlob;

    cv::VideoCapture mCamera;
    QTimer* mCameraTimer;
    QTimer* mCountdownTimer;
    int mCountdown;
    cv::Mat mCurrentFrame;
    bool mModelsLoaded;
};

#endif // EMPLOYEEREGISTER_H
