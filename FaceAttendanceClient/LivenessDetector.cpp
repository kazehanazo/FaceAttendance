#include "LivenessDetector.h"

namespace {
cv::Rect toCvRect(const QRect& rect, const cv::Size& size) // 防止图像越界
{
    const int x = std::max(0, rect.x());
    const int y = std::max(0, rect.y());
    const int width = std::min(rect.width(), size.width - x);
    const int height = std::min(rect.height(), size.height - y);
    return {x, y, std::max(0, width), std::max(0, height)};
}
}

LivenessResult LivenessDetector::evaluate(const cv::Mat& bgrFrame, const FaceDetectionResult& face)
{
    LivenessResult result;
    if (bgrFrame.empty() || !face.found)
    {
        result.message = "没有检测到视频帧";
        previousFaceGray.release();
        return result;
    }
    // 转换灰度图像
    cv::Mat gray;
    if (bgrFrame.channels() == 1)
    {
        gray = bgrFrame;
    }
    else
    {
        cv::cvtColor(bgrFrame, gray, cv::COLOR_BGR2GRAY);
    }
    // 截取面部区域
    const cv::Rect roiRect = toCvRect(face.faceBox, gray.size());
    if (roiRect.area() <= 0)
    {
        result.message = "无效的面部区域";
        previousFaceGray.release();
        return result;
    }
    cv::Mat faceGray;
    cv::resize(gray(roiRect), faceGray, cv::Size(96, 96));
    // 计算运动分数
    double motionScore = 0.12;
    if (!previousFaceGray.empty())
    {
        cv::Mat diff;
        cv::absdiff(faceGray, previousFaceGray, diff); // 计算前后两帧的差异
        motionScore = std::min(1.0, cv::mean(diff)[0] / 40.0); //取平均值得到整体变化程度
    }
    previousFaceGray = faceGray.clone();
    // 计算纹理分数
    cv::Scalar mean;
    cv::Scalar stddev;
    cv::meanStdDev(faceGray, mean, stddev);
    const double textureScore = std::min(1.0, stddev[0] / 55.0);

    result.score = std::min(1.0, (face.qualityScore * 0.45) + (textureScore * 0.30) + (motionScore * 0.25));
    result.passed = result.score >= 0.45 && face.qualityScore >= 0.25;
    result.message = result.passed ? "通过活体识别" : "未通过活体识别";
    return result;
}
