#include "FaceDetector.h"


namespace {
QString defaultFaceDetectorPath() // 寻找人脸识别模型文件
{
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString envPath = env.value("FACE_ATTENDANCE_FACE_MODEL");
    if (!envPath.isEmpty()) return envPath;
#ifdef FACE_ATTENDANCE_PROJECT_ROOT
    const QString model =QDir(QStringLiteral(FACE_ATTENDANCE_PROJECT_ROOT)).filePath("../thirdParty/models/scrfd.onnx");
    if (QFileInfo::exists(model)) return model;
#endif
    return {};
}

cv::Rect clampRect(const cv::Rect& rect, const cv::Size& size) // 矩形越界约束
{
    const int x = std::max(0, rect.x);
    const int y = std::max(0, rect.y);
    const int width = std::min(rect.width, size.width - x);
    const int height = std::min(rect.height, size.height - y);
    return {x, y, std::max(0, width), std::max(0, height)};
}

struct Detection
{
    cv::Rect2f box;
    float score;
    std::array<cv::Point2f,5> landmarks;
};
// 用于检测两个人脸框重叠的程度
static float IoU(const cv::Rect2f& a, const cv::Rect2f& b)
{
    float x1 = std::max(a.x,b.x);
    float y1 = std::max(a.y,b.y);
    float x2 = std::min(a.x+a.width, b.x+b.width);
    float y2 = std::min(a.y+a.height, b.y+b.height);
    float w = std::max(0.f, x2-x1);
    float h = std::max(0.f, y2-y1);
    float inter = w*h;
    float uni = a.area() + b.area() - inter;
    return uni > 0 ? inter / uni : 0.f;
}
// 非极大值抑制，同一张脸检测出很多框，则只保留得分最高的一个
static std::vector<Detection> nms (std::vector<Detection> dets, float threshold)
{
    std::sort(dets.begin(), dets.end(), [](const Detection& a, const Detection& b) { return a.score > b.score; });
    std::vector<Detection> result;
    while(!dets.empty())
    {
        Detection best = dets.front();
        result.push_back(best);
        std::vector<Detection> remain;
        for(size_t i = 1; i < dets.size(); i++)
        {
            // 保留 IoU 小于阈值的框
            if(IoU(best.box, dets[i].box) < threshold)
            {
                remain.push_back(dets[i]);
            }
        }
        dets.swap(remain);
    }
    return result;
}
// 将模型在某一尺度特征图上的原始预测值（分数、边界框偏移、关键点偏移）解码为原图上的实际检测框和关键点坐标。
static void decodeStride(int stride, int featW, int featH, const float* scores, const float* boxes, const float* kps, std::vector<Detection>& dets, float scoreThreshold)
{
    int anchorCount = 2;
    for(int y = 0; y < featH; y++)
    {
        for(int x = 0; x < featW; x++)
        {
            for(int a = 0; a < anchorCount; a++)
            {
                int idx = (y*featW+x) * anchorCount+a;
                float score = scores[idx];
                if(score < scoreThreshold) continue;
                Detection det;
                // 获取anchor中心点在原图上的坐标
                float cx = static_cast<float>(x * stride);
                float cy = static_cast<float>(y * stride);
                // 解码边界框（从偏移量还原为真实框）
                float l = boxes[idx*4+0] * stride;
                float t = boxes[idx*4+1] * stride;
                float r = boxes[idx*4+2] * stride;
                float b = boxes[idx*4+3] * stride;
                // 解码关键点
                for(int p=0;p<5;p++)
                {
                    float px = kps[idx*10+p*2+0] * stride;
                    float py = kps[idx*10+p*2+1] * stride;
                    det.landmarks[p] = cv::Point2f(cx + px, cy + py);
                }
                det.score = score;
                det.box = cv::Rect2f(cx-l, cy-t, l+r, t+b);
                dets.push_back(det);
            }
        }
    }
}
}

FaceDetector::FaceDetector(): env(ORT_LOGGING_LEVEL_WARNING, "FaceDetector"){}

bool FaceDetector::load(const QString& path)
{
    // 加载人脸识别模型
    const QString modelPath = path.isEmpty() ? defaultFaceDetectorPath() : path;
    if (modelPath.isEmpty() || !QFileInfo::exists(modelPath))
    {
        qWarning() << "FaceDetector ModelPath not found!";
        return false;
    }
    try
    {
        loadedModelPath = modelPath;
        // 设置模型会话参数
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_EXTENDED); // 启用基础和扩展优化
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
        qWarning() << "FaceDetector Models load error!" << ex.what();
        session.reset();
        loadedModelPath.clear();
        return false;
    }
    return true;
}

FaceDetectionResult FaceDetector::detect(const cv::Mat& bgrFrame)
{
    FaceDetectionResult result;
    if (bgrFrame.empty())
    {
        result.message = "无效帧"; // Invalid frame
        return result;
    }
    // 图像预处理
    cv::Mat resizedFrame;
    cv::resize(bgrFrame,resizedFrame,cv::Size(inputWidth, inputHeight));
    cv::cvtColor(resizedFrame, resizedFrame, cv::COLOR_BGR2RGB);
    resizedFrame.convertTo(resizedFrame, CV_32F, 1.0 / 255.0);
    std::vector<float> inputTensor(inputHeight * inputWidth * Channel);
    int index = 0;
    // 通过三重循环将OpenCV的HWC格式（Height-Width-Channel）转换为CHW格式
    for (int c = 0 ; c < Channel; c++)
    {
        for (int y = 0; y < inputHeight; y++)
        {
            for (int x = 0;x < inputWidth; x++)
            {
                inputTensor[index++] = resizedFrame.at<cv::Vec3f>(y,x)[c];
            }
        }
    }
    try
    {
        // 构造ONNXRuntime输入张量
        // 定义模型输入的形状：批次大小=1, 通道数=3, 高度=640, 宽度=640
        std::array<int64_t,4> inputShape ={1, 3, 640, 640};
        // 描述用于描述内存分配的信息，包括内存的位置(CPU 或 GPU)以及内存的具体类型(固定内存或常规内存)
        auto memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto tensor =Ort::Value::CreateTensor<float>(memoryInfo, inputTensor.data(), inputTensor.size(), inputShape.data(), inputShape.size());
        // 执行模型推理
        auto outputTensors =session->Run(Ort::RunOptions{nullptr}, inputNodeNames.data(), &tensor, 1, outputNodeNames.data(), outputNodeNames.size());

        std::vector<Detection> detections;
        // 步长分别为8，16，32时模型输出的置信度数组，形状为 [featH * featW * anchorCount]。
        float* score8 = outputTensors[0].GetTensorMutableData<float>();
        float* score16 = outputTensors[1].GetTensorMutableData<float>();
        float* score32 = outputTensors[2].GetTensorMutableData<float>();
        // 步长分别为8，16，32时模型输出的边界框偏移数组，形状为 [featH * featW * anchorCount * 4]
        float* bbox8 = outputTensors[3].GetTensorMutableData<float>();
        float* bbox16 = outputTensors[4].GetTensorMutableData<float>();
        float* bbox32 =outputTensors[5].GetTensorMutableData<float>();
        // 步长分别为8，16，32时模型输出的关键点偏移数组，形状为 [featH * featW * anchorCount * 10]
        float* kps8 = outputTensors[6].GetTensorMutableData<float>();
        float* kps16 = outputTensors[7].GetTensorMutableData<float>();
        float* kps32 = outputTensors[8].GetTensorMutableData<float>();
        // 输出8,16,32三个尺度的人脸候选框结果
        constexpr float scoreThreshold = 0.5f;
        decodeStride(8, 80, 80, score8, bbox8, kps8, detections, scoreThreshold);
        decodeStride(16, 40, 40, score16, bbox16, kps16, detections, scoreThreshold);
        decodeStride(32, 20, 20, score32, bbox32, kps32, detections, scoreThreshold);
        // 对所有尺度的人脸候选框进行nms筛选
        detections = nms(detections, 0.45f);
        if(detections.empty())
        {
            result.message = "未检测到人脸";
        }
        else
        {
            auto largest = std::max_element(detections.begin(), detections.end(), [](const Detection& a, const Detection& b) { return a.box.area() < b.box.area(); });
            float scaleX = static_cast<float>(bgrFrame.cols) / 640.f;
            float scaleY = static_cast<float>(bgrFrame.rows) / 640.f;
            // 对边界框和关键点分别做缩放，并用 clampRect 保证不超出图像边界
            result.landmarks.clear();
            for(const auto& pt : largest->landmarks)
            {
                result.landmarks.push_back(QPointF(pt.x * scaleX, pt.y * scaleY));
            }
            cv::Rect face(largest->box.x * scaleX, largest->box.y * scaleY, largest->box.width * scaleX, largest->box.height * scaleY);
            face = clampRect(face, bgrFrame.size());
            result.found = true;
            result.faceBox =QRect(face.x, face.y, face.width, face.height);
            cv::Mat gray;
            cv::cvtColor(bgrFrame, gray, cv::COLOR_BGR2GRAY);
            result.qualityScore = qualityScore(gray, face);
            result.message = "检测到人脸";
            qDebug() << "FaceDetector qualityScore: " << result.qualityScore;
        }
    }
    catch (const Ort::Exception& ex)
    {
        result.message = QString("ONNXRuntime人脸识别错误: %1").arg(ex.what());
    }
    return result;
}

double FaceDetector::qualityScore(const cv::Mat& gray, const cv::Rect& face) const
{
    const cv::Rect safeFace = clampRect(face, gray.size());
    if (safeFace.area() <= 0)
    {
        return 0.0;
    }
    // 取人脸区域的ROI然后计算图像的亮度、对比度以及清晰度
    const cv::Mat roi = gray(safeFace);
    cv::Scalar mean;
    cv::Scalar stddev;
    cv::meanStdDev(roi, mean, stddev);
    cv::Mat laplacian;
    cv::Laplacian(roi, laplacian, CV_64F);
    cv::Scalar sharpMean;
    cv::Scalar sharpStddev;
    cv::meanStdDev(laplacian, sharpMean, sharpStddev);
    // 对图像质量进行评分
    const double brightness = mean[0] / 255.0;
    const double contrast = std::min(1.0, stddev[0] / 64.0);
    const double sharpness = std::min(1.0, (sharpStddev[0] * sharpStddev[0]) / 500.0);
    return std::min(1.0, (brightness * 0.20) + (contrast * 0.35) + (sharpness * 0.45));
}

