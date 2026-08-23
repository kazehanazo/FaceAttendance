#ifndef LOCALAIWORKER_H
#define LOCALAIWORKER_H

#include <QImage>
#include <QObject>
#include <QString>
#include <algorithm>
#include <QDebug>
#include <QDateTime>
#include <opencv2/imgproc.hpp>

#include "AiTypes.h"
#include "FaceDetector.h"
#include "FaceEmbedding.h"
#include "LivenessDetector.h"
#include "DatabaseManager.h"


class LocalAiWorker : public QObject
{
    Q_OBJECT

public:
    explicit LocalAiWorker(QObject* parent = nullptr);

public slots:
    void initializeModels();
    void processFrame(const QImage& image);
    void recognizeLocal(const QVector<float> embedding);
    void updateEmployees(const QList<employeeInfo>& employees);

signals:
    void aiResultReady(const AiResult& result);
    void recognizeSucceeded(const QJsonObject& result);
    void recognizeFailed(const QString& msg);
private:  
    FaceDetector faceDetector;
    LivenessDetector livenessDetector;
    FaceEmbedding embeddingClient;
    bool modelsInitialized = false;
    QList<employeeInfo> mEmployees;
};

#endif // LOCALAIWORKER_H
