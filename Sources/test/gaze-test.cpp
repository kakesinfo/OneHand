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
  Eyes hd;
  if (!EyeDetector::features(patch, {32, 32}, 48, hd.contrast.data(), true))
    return 17;
  if (hd.contrast[8 * 32 + 16] <= 0 || hd.contrast[eyeCapacity] != 0)
    return 18;
  Gaze retry;
  retry.begin(0);
  for (int i = 0; i < 20; ++i) {
    Eyes sample;
    if (i < 5)
      sample.contrast[0] = 1;
    retry.update(sample, 1 + i * .04);
  }
  if (!retry.target || retry.target->x != 320 || retry.dispersion()[0].accepted)
    return 21;
  for (int i = 0; i < 20; ++i)
    retry.update(Eyes{}, 3 + i * .04);
  if (!retry.target || retry.target->x != 52 ||
      retry.dispersion()[0].accepted != 20)
    return 22;
  Gaze g;
  auto calibrate = [&](bool weak) {
    g.begin(0);
    double t = 0;
    for (int pass = 0; pass < (weak ? 1 : 2); ++pass)
      for (auto target : Gaze::marks) {
        if (!g.target || g.target->x != target.x || g.target->y != target.y)
          return false;
        e.contrast[0] = weak ? 0 : (target.x - 320) / 268;
        e.contrast[1] = weak ? 0 : (target.y - 240) / 196;

        t += 1.1;
        for (int i = 0; i < Grid::samples; ++i) {
          auto sample = e;
          sample.contrast[0] += i == 0 ? .45 : (i % 2 ? .002 : -.002);
          g.update(sample, t += .04);
        }
      }
    return true;
  };
  if (!calibrate(false))
    return 3;
  if (!g.ready())
    return 19;
  for (auto r : g.dispersion())
    if (r.accepted != 19 || r.rmsX < .4 || r.rmsX > .7)
      return 20;
  e.contrast[0] = .5;
  e.contrast[1] = -.5;
  g.update(e, 81);
  g.animate(81);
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
  e.contrast[0] = -1;
  e.contrast[1] = 0;
  g.update(e, 86);
  g.animate(86);
  e.contrast[0] = 1;
  g.update(e, 86.02);
  g.animate(86.02);
  if (!g.cursor || std::abs(g.cursor->x - 52) > 2)
    return 15;
  double prev = g.cursor->x;
  for (int i = 0; i < 36; ++i) {
    double t = 86.04 + i / 120.;
    if (i % 5 == 0)
      g.update(e, t);
    g.animate(t);
    if (!g.cursor || g.cursor->x < prev - .01 || g.cursor->x - prev > 36.01)
      return 11;
    prev = g.cursor->x;
  }
  if (prev < 586)
    return 12;
  g.update({}, 86.35);
  g.animate(86.35);
  if (g.cursor)
    return 16;
  for (int dy : {-30, 15, 0}) {
    g.checkBottom(90);
    e.contrast[0] = 0;
    e.contrast[1] = 1 + dy / 196.;
    g.update(e, 90.99);
    for (int i = 0; i < 14; ++i)
      g.update(e, 91 + i * .04);
    if (!g.checking || g.verticalError)
      return 13;
    e.contrast[1] = .5;
    g.update(e, 92);
    if (g.checking || g.verticalError != dy)
      return 14;
  }
  if (!calibrate(true))
    return 8;
  g.update(e, 200);
  if (g.cursor)
    return 9;
}
