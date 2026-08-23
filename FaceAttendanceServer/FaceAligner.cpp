#include "FaceAligner.h"
// 人脸对齐
cv::Mat FaceAligner::align(const cv::Mat &bgr, const FaceDetectionResult &face)
{
    cv::Mat aligned;
    if(!face.found) return aligned;
    if(face.landmarks.size() != 5) return aligned;
    // 从face.landmarks中取出5个关键点，构成源点集src
    std::vector<cv::Point2f> src = {
        cv::Point2f(face.landmarks[0].x(), face.landmarks[0].y()),
        cv::Point2f(face.landmarks[1].x(), face.landmarks[1].y()),
        cv::Point2f(face.landmarks[2].x(), face.landmarks[2].y()),
        cv::Point2f(face.landmarks[3].x(), face.landmarks[3].y()),
        cv::Point2f(face.landmarks[4].x(), face.landmarks[4].y())
    };
    // 标准人脸模板在112x112的参考图像上的5个关键点坐标，
    std::vector<cv::Point2f> dst = {
        {38.2946f, 51.6963f},
        {73.5318f, 51.5014f},
        {56.0252f, 71.7366f},
        {41.5493f, 92.3655f},
        {70.7299f, 92.2041f}
    };
    // 计算从src到dst的部分仿射变换矩阵
    cv::Mat M = cv::estimateAffinePartial2D(src, dst);
    // 使用计算出的变换矩阵M对原始图像bgr进行仿射变换（warp）
    cv::warpAffine(bgr, aligned, M, cv::Size(112,112));
    return aligned;
}
