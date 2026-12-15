#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

struct Point {
  double x{}, y{};
};
struct Motion {
  int x{}, y{};
  bool operator==(const Motion &) const = default;
};

// Luminance YUYV ou plan Y, avec éventuel remplissage en fin de ligne.
inline std::optional<Point> detect(std::span<const unsigned char> frame, int w,
                                   int h, int stride, int threshold,
                                   int pixelStep = 2) {
  if (stride < pixelStep * w || frame.size() < size_t(stride) * h)
    return {};
  std::vector<unsigned char> mask(w * h);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      int l = frame[y * stride + pixelStep * x];
      mask[y * w + x] = std::max(0, l - threshold);
    }
  std::optional<Point> found;
  std::vector<int> stack;
  for (int i = 0; i < w * h; ++i) {
    if (!mask[i])
      continue;
    stack.clear();
    stack.push_back(i);
    double sx = 0, sy = 0, total = 0;
    int area = 0;
    bool edge = false;
    while (!stack.empty()) {
      int p = stack.back();
      stack.pop_back();
      int weight = mask[p];
      if (!weight)
        continue;
      mask[p] = 0;
      int x = p % w, y = p / w;
      sx += double(x) * weight;
      sy += double(y) * weight;
      total += weight;
      ++area;
      if (x)
        stack.push_back(p - 1);
      if (x + 1 < w)
        stack.push_back(p + 1);
      if (y)
        stack.push_back(p - w);
      if (y + 1 < h)
        stack.push_back(p + w);
      edge |= x == 0 || x == w - 1 || y == 0 || y == h - 1;
    }
    if (area < 9 || area > 1200)
      continue;
    if (edge || found)
      return {};
    found = Point{sx / total, sy / total};
  }
  return found;
}

class Tracker {
  Point center{}, previous{}, fraction{};
  int count = 0;
  static double distance(Point a, Point b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }

public:
  int progress() const { return count; }
  Point origin() const { return center; }
  bool ready() const { return count == 20; }
  void reset() { *this = {}; }
  Motion update(std::optional<Point> p, double dt, int speed) {
    if (!p || !(dt > 0 && dt <= 0.15) ||
        (count && distance(*p, previous) > 60)) {
      reset();
      return {};
    }
    previous = *p;
    if (!ready()) {
      if (count && distance(center, *p) > 4)
        count = 0;
      ++count;
      center.x += (p->x - center.x) / count;
      center.y += (p->y - center.y) / count;
      return {};
    }
    auto axis = [&](double d, double &rest) {
      if (std::abs(d) <= 5) {
        rest = 0;
        return 0;
      }
      double rate = std::copysign(std::min(1., (std::abs(d) - 5) / 75), d);
      rest += rate * speed * std::min(dt, 0.05);
      int step = int(rest);
      rest -= step;
      return step;
    };
    return {axis(center.x - p->x, fraction.x),
            axis(p->y - center.y, fraction.y)};
  }
};
