#ifndef AITYPES_H
#define AITYPES_H

#include <QMetaType>
#include <QRect>
#include <QString>
#include <QVector>
#include <QPointF>

struct FaceDetectionResult // 人脸检测器输出结果
{
    bool found = false;
    QRect faceBox;
    QVector<QPointF> landmarks;
    double qualityScore = 0.0;
    QString message;
};

struct LivenessResult // 活体检测结果
{
    bool passed = false;
    double score = 0.0;
    QString message;
};

struct FaceEmbeddingResult // 人脸特征提取结果
{
    bool ready = false;
    QVector<float> embedding;
    QString message;
};

struct AiResult // AI人脸识别分析总结果
{
    bool faceDetected = false;
    bool livenessPassed = false;
    bool embeddingReady = false;
    double qualityScore = 0.0;
    double livenessScore = 0.0;
    QRect faceBox;
    QVector<QPointF> landmarks;
    QVector<float> embedding;
    qint64 employeeId = 0;
    QString employeeName = "xxx";
    QString department = "xxx";
    QString checkType = "Failed";
    QString errorCode;
    QString message = "Waiting for frame";
};

Q_DECLARE_METATYPE(AiResult)

#endif // AITYPES_H
