#include "face.hpp"
int main() {
  cv::setNumThreads(2);
  FaceEstimator model;
  FaceBox box;
  std::vector<unsigned char> blank(640 * 480, 128);
  if (model.run(blank.data(), 640, 480, 640, 1, box))
    return 1;
  double half = std::numbers::pi / 36;
  auto right = angles(0, sin(half), 0, cos(half));
  auto down = angles(sin(half), 0, 0, cos(half));
  if (!right || !down || std::abs(right->x + 10) > .01 ||
      std::abs(down->y - 10) > .01 || angles(0, 0, 0, 0))
    return 2;
  Tracker t(true, 4);
  for (int i = 0; i < 20; ++i)
    t.update(Point{}, .033, 600);
  if (!t.ready() || t.update(Point{2, 3}, .033, 600) != Motion{})
    return 3;
  for (int i = 0; i < 10; ++i)
    t.update(right, .033, 600);
  if (t.update(right, .033, 600).x <= 0)
    return 4;
  for (int i = 0; i < 10; ++i)
    t.update(down, .033, 600);
  if (t.update(down, .033, 600).y <= 0)
    return 5;
  if (t.update({}, .033, 600) != Motion{} || t.ready() || t.deadzone != 4 ||
      !t.face())
    return 6;
}
