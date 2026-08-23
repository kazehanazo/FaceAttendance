#ifndef FACEALIGNER_H
#define FACEALIGNER_H

#pragma once

#include <opencv2/opencv.hpp>

#include "AiTypes.h"

class FaceAligner
{
public:
    static cv::Mat align(const cv::Mat& bgr, const FaceDetectionResult& face);
};

#endif // FACEALIGNER_H
