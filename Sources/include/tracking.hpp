#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

struct Point {
  double x{}, y{};
};
struct FaceBox {
  Point center;
  double width{}, height{};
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
  bool facial;
  std::optional<Point> saved;
  bool learned = false;

  static double distance(Point a, Point b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }

public:
  int deadzone;
  Tracker(bool face = false, int zone = 3) : facial(face), deadzone(zone) {}
  bool face() const { return facial; }
  Point offset() const {
    return {center.x - previous.x, previous.y - center.y};
  }
  double speedRatio() const {
    if (!ready())
      return 0;
    auto d = offset();
    return std::clamp((std::hypot(d.x, d.y) - deadzone) / 16., 0., 1.);
  }
  Point velocity(int speed) const {
    auto d = offset();
    double ratio = speedRatio();
    if (ratio == 0)
      return {};
    double scale = speed * ratio / std::hypot(d.x, d.y);
    return {d.x * scale, d.y * scale};
  }
  int progress() const { return count; }
  Point origin() const { return center; }
  bool ready() const { return count == 20; }
  void reset() { *this = Tracker(facial, deadzone); }
  void restore(Point origin) {
    reset();
    saved = origin;
    center = origin;
  }
  void suspend() {
    if (saved)
      restore(*saved);
    else
      reset();
  }
  bool waiting() const { return saved && !ready(); }
  bool newlyCalibrated() const { return learned; }
  void accept() {
    saved = center;
    learned = false;
  }
  Motion update(std::optional<Point> p, double dt, int speed) {
    if (!p || !(dt > 0 && dt <= 0.15) ||
        (count && distance(*p, previous) > (facial ? 25 : 60))) {
      suspend();
      return {};
    }
    previous = *p;
    if (!ready()) {
      if (saved) {
        // Ne pas activer une consigne décalée au démarrage ou à la reprise.
        if (distance(*p, *saved) <= (facial ? deadzone : 5))
          ++count;
        else
          count = 0;
        return {};
      }
      if (count && distance(center, *p) > (facial ? 3 : 4))
        count = 0;
      ++count;
      center.x += (p->x - center.x) / count;
      center.y += (p->y - center.y) / count;
      learned = ready();

      return {};
    }
    auto integrate = [](double delta, double &rest) {
      rest += delta;
      int step = static_cast<int>(rest);
      rest -= step;
      return step;
    };
    auto d = offset();
    if (facial) {
      // La zone neutre annule aussi les fractions de déplacement en attente.
      auto v = velocity(speed);
      if (v.x == 0 && v.y == 0)
        fraction = {};
      return {integrate(v.x * dt, fraction.x), integrate(v.y * dt, fraction.y)};
    }
    auto axis = [&](double value, double &rest) {
      if (std::abs(value) <= 5) {
        rest = 0;
        return 0;
      }
      double rate =
          std::copysign(std::min(1., (std::abs(value) - 5) / 75), value);
      return integrate(rate * speed * std::min(dt, .05), rest);
    };
    return {axis(d.x, fraction.x), axis(d.y, fraction.y)};
  }
};
