#ifndef FACEDETECTOR_H
#define FACEDETECTOR_H

#pragma once

#include <QString>
#include <algorithm>
#include <vector>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <cstring>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <opencv2/imgproc.hpp>
#include <opencv2/core.hpp>
#include <opencv2/objdetect.hpp>
#include <onnxruntime_cxx_api.h>

#include "AiTypes.h"

class FaceDetector
{
public:
    FaceDetector();
    bool load(const QString& path = {});
    FaceDetectionResult detect(const cv::Mat& bgrFrame);

private:
    double qualityScore(const cv::Mat& gray, const cv::Rect& face) const;

    Ort::Env env;
    Ort::SessionOptions options;
    std::unique_ptr<Ort::Session> session;
    // Keep model bytes in memory when using the model-data constructor
    std::vector<char> modelData;
    QString loadedModelPath;
    std::vector<std::string> inputNames;
    std::vector<const char*> inputNodeNames;
    std::vector<std::string> outputNames;
    std::vector<const char*> outputNodeNames;
    int Channel = 3;
    int inputWidth = 640;
    int inputHeight = 640;

};

#endif // FACEDETECTOR_H
