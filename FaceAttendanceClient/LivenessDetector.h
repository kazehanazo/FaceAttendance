#ifndef LIVENESSDETECTOR_H
#define LIVENESSDETECTOR_H

#include <algorithm>
#include <opencv2/imgproc.hpp>
#include <opencv2/core.hpp>

#include "AiTypes.h"

class LivenessDetector
{
public:
    LivenessResult evaluate(const cv::Mat& bgrFrame, const FaceDetectionResult& face);

private:
    cv::Mat previousFaceGray;
};

#endif // LIVENESSDETECTOR_H
