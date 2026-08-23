#ifndef FACEEMBEDDING_H
#define FACEEMBEDDING_H

#include <QString>
#include <QVector>
#include <algorithm>
#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QDir>
#include <QFile>
#include <cstring>
#include <QFileInfo>
#include <opencv2/opencv.hpp>
#include <onnxruntime_cxx_api.h>

#include "AiTypes.h"
#include "FaceAligner.h"

class FaceEmbedding
{
public:
    FaceEmbedding();

    bool load(const QString& path = {});
    FaceEmbeddingResult extract(const cv::Mat& bgrFrame, const FaceDetectionResult& face) const;

private:

    QString loadedModelPath;
    // Keep model bytes in memory when using the model-data constructor
    std::vector<char> modelData;
    Ort::Env env;
    Ort::SessionOptions options;
    std::unique_ptr<Ort::Session> session;
    FaceAligner aligner;
    std::vector<std::string> inputNames;
    std::vector<const char*> inputNodeNames;
    std::vector<std::string> outputNames;
    std::vector<const char*> outputNodeNames;
};

#endif // FACEEMBEDDING_H
