#pragma once
#include "gaze.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/xobjdetect.hpp>
#include <stdexcept>
class EyeDetector {
  cv::CascadeClassifier detector;

public:
  EyeDetector() {
    if (!detector.load(EYE_MODEL))
      throw std::runtime_error("Détecteur oculaire OpenCV introuvable");
  }
  static bool features(const cv::Mat &gray, cv::Point2f center, int size,
                       double *out, bool hd = false) {
    cv::Mat patch, small;
    cv::getRectSubPix(gray, {size, size / 2}, center, patch);
    int cols = hd ? 32 : 16;
    cv::resize(patch, small, {cols, cols / 2}, 0, 0, cv::INTER_AREA);
    cv::Scalar mean, sigma;
    cv::meanStdDev(small, mean, sigma);
    if (sigma[0] < 6)
      return false;
    for (int i = 0; i < cols * cols / 2; ++i)
      out[i] = std::clamp((mean[0] - small.data[i]) / sigma[0], -2., 2.) / cols;
    return true;
  }
  std::optional<Eyes> run(const unsigned char *data, int w, int h, int stride,
                          int step, FaceBox face, Point pose) {
    cv::Rect region(int(face.center.x - face.width * .56),
                    int(face.center.y - face.height * .42),
                    int(face.width * 1.12), int(face.height * .65));
    region &= cv::Rect(0, 0, w, h);
    if (region.width < 60 || region.height < 24)
      return {};
    cv::Mat gray(region.height, region.width, CV_8U);
    for (int y = 0; y < gray.rows; ++y)
      for (int x = 0; x < gray.cols; ++x)
        gray.ptr(y)[x] = data[(region.y + y) * stride + (region.x + x) * step];
    // Limiter le coût de la cascade, puis rééchantillonner depuis la zone
    // native.
    cv::Mat search = gray, equal;
    if (gray.cols > 256)
      cv::resize(gray, search,
                 {256, int(std::lround(256. * gray.rows / gray.cols))}, 0, 0,
                 cv::INTER_AREA);
    double sx = double(gray.cols) / search.cols,
           sy = double(gray.rows) / search.rows;
    cv::equalizeHist(search, equal);
    std::vector<cv::Rect> found;
    int lo = std::max(20, int(face.width * .12 / sx)),
        hi = int(face.width * .45 / sx);
    detector.detectMultiScale(equal, found, 1.08, 4, 0, {lo, lo}, {hi, hi});
    if (found.size() != 2)
      return {};
    if (found[0].x > found[1].x)
      std::swap(found[0], found[1]);
    auto center = [&](cv::Rect r) {
      return cv::Point2f((r.x + r.width * .5) * sx, (r.y + r.height * .5) * sy);
    };
    auto a = center(found[0]), b = center(found[1]);
    double gap = b.x - a.x;
    if (gap < face.width * .22 || gap > face.width * .75 ||
        std::abs(a.y - b.y) > gap * .25)
      return {};
    int size = std::lround(gap * .6);
    Eyes e;
    e.pose = pose;
    e.left = {a.x + region.x, a.y + region.y};
    e.right = {b.x + region.x, b.y + region.y};
    bool hd = w >= 1280 && h >= 720;
    if (!features(gray, a, size, e.contrast.data(), hd) ||
        !features(gray, b, size, e.contrast.data() + eyeCapacity, hd))
      return {};
    return e;
  }
};
