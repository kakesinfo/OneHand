#pragma once
#include "tracking.hpp"
#include <array>
#include <numbers>
#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>

// Direction du nez (-Z) après rotation par le quaternion XYZW du réseau.
inline std::optional<Point> angles(double x, double y, double z, double w) {
  double n = x * x + y * y + z * z + w * w;
  if (!(n > .9 && n < 1.1))
    return {};
  double horizontal = -2 * (x * z + w * y), vertical = 2 * (w * x - y * z),
         front = n - 2 * (x * x + y * y);
  constexpr double deg = 180 / std::numbers::pi;
  Point p{deg * std::atan2(horizontal, front),
          deg * std::atan2(vertical, std::hypot(front, horizontal))};
  if (std::abs(p.x) > 65 || std::abs(p.y) > 50)
    return {};
  return p;
}
class FaceEstimator {
  cv::dnn::Net localizer =
      cv::dnn::readNetFromONNX(MODEL_DIR "head-localizer.onnx");
  cv::dnn::Net pose =
      cv::dnn::readNetFromONNX(MODEL_DIR "head-pose-0.5-small.onnx");
  static cv::Mat infer(cv::dnn::Net &net, const cv::Mat &gray, cv::Size size,
                       const char *output, bool normalize = false) {
    cv::Mat small;
    cv::resize(gray, small, size, 0, 0, cv::INTER_AREA);
    double scale = 1. / 255;
    if (normalize) {
      std::array<int, 256> histogram{};
      for (size_t i = 0; i < small.total(); ++i)
        ++histogram[small.data[i]];
      int remaining = int(small.total() * .9), q = 0;
      while (q < 255 && (remaining -= histogram[q]) > 0)
        ++q;
      if (q < 127)
        scale = .45 / std::max(q, 5);
    }
    int dims[] = {1, 1, size.height, size.width};
    cv::Mat blob(4, dims, CV_32F);
    cv::Mat plane(size, CV_32F, blob.data);
    small.convertTo(plane, CV_32F, scale, -.5);
    net.setInput(blob);
    return net.forward(output);
  }

public:
  FaceEstimator() {
    cv::Mat blank(224, 288, CV_8U, cv::Scalar(128));
    infer(localizer, blank, {288, 224}, "logit_box");
    infer(pose, blank, {129, 129}, "quat", true);
  }
  std::optional<Point> run(const unsigned char *data, int w, int h, int stride,
                           int step, FaceBox &box) {
    // YU12/NV12 : utiliser directement le plan Y, y compris son pas de ligne.
    cv::Mat gray(h, w, CV_8U, const_cast<unsigned char *>(data), stride);
    if (step == 2) {
      cv::Mat packed(h, w, CV_8UC2, const_cast<unsigned char *>(data), stride);
      gray = cv::Mat();
      cv::extractChannel(packed, gray, 0);
    }
    // Préserver les proportions des visages sur les flux larges.
    cv::Mat input = gray;
    int rows = 224, top = 0;
    if (w * 3 > h * 4) {
      rows = std::max(1, int(std::lround(288. * h / w)));
      top = (224 - rows) / 2;
      input = cv::Mat(224, 288, CV_8U, cv::Scalar(128));
      cv::resize(gray, input(cv::Rect(0, top, 288, rows)), {288, rows}, 0, 0,
                 cv::INTER_AREA);
    }
    auto result = infer(localizer, input, {288, 224}, "logit_box");
    const float *b = result.ptr<float>();
    if (result.total() != 5 || !(b[0] > .4f))
      return {};
    double x = (2 + b[1] + b[3]) * w * .25,
           y = ((2 + b[2] + b[4]) * 56. - top) * h / rows;
    double width = (b[3] - b[1]) * w * .5,
           height = (b[4] - b[2]) * 112. * h / rows;
    if (!(x >= 0 && x < w && y >= 0 && y < h && width >= 32 && height >= 32 &&
          width < w * 1.2 && height < h * 1.2))
      return {};
    int side = std::lround(std::max(width, height));
    cv::Mat patch;
    cv::getRectSubPix(gray, {side, side}, cv::Point2f(x, y), patch);
    auto rotation = infer(pose, patch, {129, 129}, "quat", true);
    if (rotation.total() != 4)
      return {};
    auto q = rotation.ptr<float>();
    box = {{x, y}, width, height};
    return angles(q[0], q[1], q[2], q[3]);
  }
};
