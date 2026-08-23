#include "FaceEmbedding.h"

namespace {
QString defaultEmbeddingModelPath() //寻找ONNX模型文件
{
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString envPath = env.value("FACE_ATTENDANCE_EMBEDDING_MODEL");
    if (!envPath.isEmpty()) return envPath;
#ifdef FACE_ATTENDANCE_PROJECT_ROOT
    const QString model =QDir(QStringLiteral(FACE_ATTENDANCE_PROJECT_ROOT)).filePath("../thirdParty/models/arcface.onnx");
    if (QFileInfo::exists(model)) return model;
#endif
    return {};

}

cv::Rect clampRect(const QRect& rect, const cv::Size& size)
{
    const int x = std::max(0, rect.x());
    const int y = std::max(0, rect.y());
    const int width = std::min(rect.width(), size.width - x);
    const int height = std::min(rect.height(), size.height - y);
    return {x, y, std::max(0, width), std::max(0, height)};
}
}

FaceEmbedding::FaceEmbedding(): env(ORT_LOGGING_LEVEL_WARNING, "FaceEmbedding")
{
    aligner = FaceAligner();
}

bool FaceEmbedding::load(const QString& path)
{
    // 加载人脸识别模型
    const QString modelPath = path.isEmpty() ? defaultEmbeddingModelPath() : path;
    if (modelPath.isEmpty() || !QFileInfo::exists(modelPath))
    {
        qWarning() << "FaceEmbedding ModelPath not found!";
        return false;
    }

    // 创建ONNXSession加载arcface.onnx建立推理引擎
    try
    {
        loadedModelPath = modelPath;
        options.SetIntraOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED);
        // 为避免路径字符串宽/窄字符不匹配（不同 ONNX Runtime 构建可能使用 wchar_t），
        // 直接从文件加载模型数据并使用内存构造函数加载会更稳健。
        QFile file(modelPath);
        if (!file.open(QIODevice::ReadOnly))
        {
            qWarning() << "Failed to open model file:" << modelPath;
            return false;
        }
        QByteArray bytes = file.readAll();
        file.close();
        modelData.resize(bytes.size());
        if (!bytes.isEmpty())
        {
            std::memcpy(modelData.data(), bytes.constData(), bytes.size());
        }
        session = std::make_unique<Ort::Session>(env, modelData.data(), modelData.size(), options); // 从内存加载模型
        // 获取模型的输入/输出名称
        // 创建一个默认分配器，用于获取名称字符串
        auto allocator = Ort::AllocatorWithDefaultOptions();
        //获取模型输入节点数量
        size_t numInputs;
        numInputs = session->GetInputCount();
        inputNodeNames.resize(numInputs);
        inputNames.resize(numInputs, "");
        for (size_t i = 0; i < numInputs; ++i)
        {
            auto inputName = session->GetInputNameAllocated(i, allocator);
            inputNames[i] = inputName.get();
            //将名称存入std::string保证生命周期
            inputNodeNames[i] = inputNames[i].c_str();
        }
        //获取模型输出节点数量
        size_t numOutputs;
        numOutputs = session->GetOutputCount();
        outputNodeNames.resize(numOutputs);
        outputNames.resize(numOutputs, "");
        for (size_t i = 0; i < numOutputs; ++i)
        {
            auto outputName = session->GetOutputNameAllocated(i, allocator);
            outputNames[i] = outputName.get();
            outputNodeNames[i] = outputNames[i].c_str();
        }
    }
    catch (const Ort::Exception& ex)
    {
        qWarning() << "Load ONNXRuntime model failed:" << ex.what();
        session.reset();
        loadedModelPath.clear();
        return false;
    }
    return true;
}


// 人脸特征提取
FaceEmbeddingResult FaceEmbedding::extract(const cv::Mat& bgrFrame, const FaceDetectionResult& face) const
{
    FaceEmbeddingResult result;

    if (!session)
    {
        result.message = "ONNXRuntime会话未就绪";
        return result;
    }
    if (bgrFrame.empty() || !face.found)
    {
        result.message = "无人脸信息可供特征提取";
        return result;
    }
    const cv::Rect roiRect = clampRect(face.faceBox, bgrFrame.size());
    if (roiRect.area() <= 0)
    {
        result.message = "无效的人脸区域";
        return result;
    }
    // 人脸对齐
    cv::Mat alignedFace;
    if (face.landmarks.size() == 5)
    {
        alignedFace = aligner.align(bgrFrame, face);
    }
    // 2. 如果对齐失败，回退到裁剪+缩放
    if (alignedFace.empty())
    {
        const cv::Rect roiRect = clampRect(face.faceBox, bgrFrame.size());
        if (roiRect.area() <= 0)
        {
            result.message = "无效的人脸区域";
            return result;
        }
        cv::resize(bgrFrame(roiRect), alignedFace, cv::Size(112, 112));
    }
    cv::Mat faceRgb;
    cv::cvtColor(alignedFace, faceRgb, cv::COLOR_BGR2RGB);
    // HWC -> CHW, 像素值映射: (pixel - 127.5) / 128.0
    std::vector<float> inputTensor(1 * 3 * 112 * 112);
    for (int c = 0; c < 3; ++c)
    {
        for (int y = 0; y < 112; ++y)
        {
            for (int x = 0; x < 112; ++x)
            {
                const cv::Vec3b pixel = faceRgb.at<cv::Vec3b>(y, x);
                inputTensor[c * 112 * 112 + y * 112 + x] = (static_cast<float>(pixel[c]) - 127.5f) / 128.0f;
            }
        }
    }
    // 执行ONNX推理
    try
    {
        // 创建Tensor把std::vector<float>包装成ONNX Tensor
        std::array<int64_t, 4> inputShape{1, 3, 112, 112};
        Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value tensor = Ort::Value::CreateTensor<float>(memoryInfo, inputTensor.data(), inputTensor.size(), inputShape.data(), inputShape.size());
        // 生成512维人脸特征
        auto outputTensors =session->Run(Ort::RunOptions{nullptr}, inputNodeNames.data(), &tensor, 1, outputNodeNames.data(), outputNodeNames.size());
        if (outputTensors.empty() || !outputTensors.front().IsTensor())
        {
            result.message = "无效的ONNX特征提取输出";
            return result;
        }
        const float* output = outputTensors.front().GetTensorData<float>();
        const size_t elementCount = outputTensors.front().GetTensorTypeAndShapeInfo().GetElementCount();
        // L2归一化
        result.embedding.reserve(static_cast<int>(elementCount));
        double norm = 0.0;
        for (size_t i = 0; i < elementCount; ++i)
        {
            result.embedding.append(output[i]);
            norm += output[i] * output[i];
        }
        norm = std::sqrt(std::max(1e-6, norm));
        for (float& value : result.embedding)
        {
            value = static_cast<float>(value / norm);
        }

        result.ready = !result.embedding.isEmpty();
        result.message = result.ready ? "ONNX特征提取就绪" : "ONNX特征提取为空";
    }
    catch (const Ort::Exception& ex)
    {
        result.message = QString("ONNXRuntime特征提取错误: %1").arg(ex.what());
    }
    return result;
}

