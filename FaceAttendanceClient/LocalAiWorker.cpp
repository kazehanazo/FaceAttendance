#include "LocalAiWorker.h"

// 匿名namespace使函数仅当前cpp文件可见,避免外部访问。
namespace {
cv::Mat imageToBgrMat(const QImage& image)
{
    const QImage normalized = image.convertToFormat(QImage::Format_RGB888);
    cv::Mat rgb(normalized.height(),normalized.width(),CV_8UC3,
                const_cast<uchar*>(normalized.bits()),static_cast<size_t>(normalized.bytesPerLine()));
    cv::Mat bgr;
    cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
    return bgr;
}
}

LocalAiWorker::LocalAiWorker(QObject* parent): QObject(parent), modelsInitialized(false) {}

void LocalAiWorker::initializeModels()
{
    const bool faceModelLoadedOK = faceDetector.load(); // 加载人脸检测模型
    const bool embeddingModelLoadedOK = embeddingClient.load(); // 加载特征提取模型
    modelsInitialized = faceModelLoadedOK && embeddingModelLoadedOK;
    if(modelsInitialized)
    {
        qDebug() << "人脸检测器模型与特征提取器模型文件加载完毕，可以进行ai人脸检测";
    }
    else
    {
        qWarning() << "人脸检测器模型或特征提取器模型文件加载失败！";
    }
}

// 过滤无效帧图像
void LocalAiWorker::processFrame(const QImage& image)
{
    // 初始化人脸识别模型
    if (!modelsInitialized)
    {
        // 加载失败，发送错误结果并返回（避免每帧都重试导致卡顿）
        AiResult errResult;
        errResult.message = "AI模型未就绪";
        errResult.errorCode = "MODEL_NOT_READY";
        emit aiResultReady(errResult);
        return;
    }
    AiResult result;
    if (image.isNull())
    {
        result.message = "未获得摄像头帧";
        emit aiResultReady(result);
        return;
    }
    const cv::Mat bgrFrame = imageToBgrMat(image);
    if (bgrFrame.empty())
    {
        result.message = "无效帧";
        emit aiResultReady(result);
        return;
    }
    const FaceDetectionResult face = faceDetector.detect(bgrFrame); // 进行人脸检测
    const LivenessResult liveness = livenessDetector.evaluate(bgrFrame, face); // 进行活体检测
    FaceEmbeddingResult embedding; // 进行特征提取
    if (face.found)
    {
        embedding = embeddingClient.extract(bgrFrame, face);
    }
    else
    {
        embedding.ready = false;
        embedding.message = "未检测到人脸";
    }

    result.faceDetected = face.found;
    result.faceBox = face.faceBox;
    result.landmarks = face.landmarks;
    result.qualityScore = face.qualityScore;
    result.livenessPassed = liveness.passed;
    result.livenessScore = liveness.score;
    result.embeddingReady = embedding.ready;
    result.embedding = embedding.embedding;
    if (!face.found)
    {
        result.errorCode = "未通过人脸识别";
        result.message = face.message;
    } else if (!liveness.passed)
    {
        result.errorCode = "未通过活体识别";
        result.message = liveness.message;
    } else if (!embedding.ready)
    {
        result.errorCode = "特征提取失败";
        result.message = embedding.message;
    } else
    {
        result.message = "本地人工智能预检查已通过";
    }
    emit aiResultReady(result);
}

void LocalAiWorker::updateEmployees(const QList<employeeInfo> &employees)
{
    mEmployees = employees;
    qDebug() << "LocalAI: Employee list updated, count =" << mEmployees.size();
}

void LocalAiWorker::recognizeLocal(const QVector<float> embedding)
{
    // 检查库是否为空
    if (mEmployees.isEmpty())
    {
        emit recognizeFailed("本地员工库为空");
        return;
    }
    // 检查 embedding 是否有效
    if (embedding.isEmpty())
    {
        emit recognizeFailed("特征向量为空");
        return;
    }
    // 计算相似度，找到最匹配的员工
    float maxSimilarity = 0.0f;
    const employeeInfo* bestMatch = nullptr;
    for (const auto& employee : mEmployees)
    {
        if (employee.feature.size() != embedding.size() * static_cast<int>(sizeof(float))) continue;

        const float* dbEmb = reinterpret_cast<const float*>(employee.feature.constData());
        double dotProduct = 0.0;
        double normA = 0.0;
        double normB = 0.0;
        for (int i = 0; i < embedding.size(); ++i)
        {
            dotProduct += embedding[i] * dbEmb[i];
            normA += embedding[i] * embedding[i];
            normB += dbEmb[i] * dbEmb[i];
        }
        if (normA == 0.0 || normB == 0.0) continue;
        const double sim = dotProduct / (std::sqrt(normA) * std::sqrt(normB));
        if (sim > maxSimilarity)
        {
            maxSimilarity = sim;
            bestMatch = &employee;
        }
    }
    // 构建响应
    QJsonObject obj;
    obj["type"] = "recognize_result";
    obj["ok"] = true;
    if (bestMatch != nullptr && maxSimilarity > 0.65)
    {
        obj["matched"] = true;
        obj["msg"] = "Success";
        obj["employeeId"] = bestMatch->employeeId;
        obj["name"] = bestMatch->employeeName;
        obj["department"] = bestMatch->department;
        emit recognizeSucceeded(obj);
        return;
    }
    obj["matched"] = false;
    obj["msg"] = "Unknown Face";
    obj["employeeId"] = "Unknown";
    emit recognizeSucceeded(obj);
}
