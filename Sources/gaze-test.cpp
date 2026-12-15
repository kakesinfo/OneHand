#include "eyes.hpp"
#include <iostream>
int main() {
  EyeDetector detector;
  cv::Mat patch(64, 64, CV_8U, cv::Scalar(128));
  Eyes e;
  if (EyeDetector::features(patch, {32, 32}, 48, e.contrast.data()))
    return 1;
  cv::circle(patch, {32, 32}, 6, cv::Scalar(20), -1);
  if (!EyeDetector::features(patch, {32, 32}, 48, e.contrast.data()))
    return 2;
  Gaze g;
  auto calibrate = [&](bool weak) {
    g.begin(0);
    int t = 0;
    for (auto target : Gaze::marks) {
      if (!g.target || g.target->x != target.x || g.target->y != target.y)
        return false;
      e.contrast[0] = weak ? 0 : (target.x - 320) / 268;
      e.contrast[1] = weak ? 0 : (target.y - 240) / 196;

      for (int i = 0; i < 16; ++i)
        g.update(e, ++t);
    }
    return true;
  };
  if (!calibrate(false))
    return 3;
  e.contrast[0] = .5;
  e.contrast[1] = -.5;
  g.update(e, 81);
  if (!g.cursor || std::abs(g.cursor->x - 454) > 1 ||
      std::abs(g.cursor->y - 142) > 1)
    return 4;
  g.update({}, 82);
  if (g.cursor)
    return 5;
  e.pose.x = 10;
  g.update(e, 83);
  if (g.cursor)
    return 6;
  e.pose = {};
  g.update(e, 84, true);
  if (g.cursor)
    return 7;
  e.contrast[2] += 3;
  g.update(e, 85);
  if (g.cursor)
    return 10;
  e.contrast[2] -= 3;
  if (!calibrate(true))
    return 8;
  g.update(e, 200);
  if (g.cursor)
    return 9;
}
