#include "gaze-filter.hpp"
#include <iomanip>
#include <iostream>

// Référence exacte du filtre de bf62b4e à pas constant.
constexpr double dt = 1. / 24;
struct Previous {
  std::optional<Point> p;
  Point update(Point raw) {
    if (p) {
      double gap = std::hypot(raw.x - p->x, raw.y - p->y);
      double k = std::lerp(1 - std::exp(-dt / .15), 1.,
                           std::clamp((gap - 12.) / 48., 0., 1.));
      raw = {p->x + k * (raw.x - p->x), p->y + k * (raw.y - p->y)};
    }
    p = raw;
    return raw;
  }
};
struct Stats {
  double before{}, after{};
};
template <class Sequence> Stats compare(const char *label, Sequence sequence) {
  Previous previous;
  GazeFilter filter;
  Stats rms;
  for (int i = 0; i < 264; i++) {
    auto [target, raw] = sequence(i);
    auto error = [&](Point p) {
      double x = p.x - target.x, y = p.y - target.y;
      return x * x + y * y;
    };
    auto a = previous.update(raw), b = filter.update(raw, i * dt);
    if (i >= 24) {
      rms.before += error(a);
      rms.after += error(b);
    }
  }
  rms.before = std::sqrt(rms.before / 240);
  rms.after = std::sqrt(rms.after / 240);
  std::cout << label << " RMS (px) : " << rms.before << " -> " << rms.after
            << '\n';
  return rms;
}
int main() {
  std::cout << std::fixed << std::setprecision(2);
  for (bool top : {true, false}) {
    auto fixation =
        compare(top ? "Fixation haute" : "Fixation gauche", [&](int i) {
          Point p = top ? Point{320, 80} : Point{70, 240};
          double noise = 23 * std::sin(i * 1.7) + 9 * std::sin(i * .79);
          if (i % 29 == 0)
            noise += i % 2 ? 105 : -105;
          double small = 6 * std::cos(i * 2.7);
          return std::pair{p, Point{p.x + (top ? noise : small),
                                    p.y + (top ? small : noise)}};
        });
    if (fixation.after >= fixation.before * .5)
      return 1;
  }
  for (double noise : {0., 4.}) {
    auto contour =
        compare(noise ? "Contour bruité" : "Contour lent", [&](int i) {
          double angle = i * dt * .5;
          Point p{320 + 160 * std::cos(angle), 240 + 120 * std::sin(angle)};
          return std::pair{p, Point{p.x + noise * std::sin(i * 1.3),
                                    p.y + noise * std::cos(i * 1.7)}};
        });
    if (contour.after >= contour.before)
      return 2;
  }
  GazeFilter isolated;
  for (int i = 0; i < 24; ++i)
    isolated.update({320, 240}, i * dt);
  double displacement = isolated.update({320, 290}, 24 * dt).y - 240;
  std::cout << "Pic isolé de 50 px, déplacement : " << displacement << " px\n";
  if (displacement > 3)
    return 7;
  for (int i = 25; i < 100; ++i)
    isolated.update({320, 240}, i * dt);
  if (std::abs(isolated.update({320, 240}, 100 * dt).y - 240) > .1)
    return 8;
  GazeFilter f;
  Previous old;
  for (int i = 0; i < 24; i++) {
    f.update({100, 240}, i * dt);
    old.update({100, 240});
  }
  if (f.update({540, 240}, 24 * dt).x != 100 || old.update({540, 240}).x != 540)
    return 3;
  if (f.update({540, 240}, 25 * dt).x != 540)
    return 4;
  std::cout << "Saut de 440 px : 0 -> " << 1000 * dt << " ms\n";
  if (f.update({80, 240}, 26 * dt).x != 540 ||
      f.update({540, 240}, 27 * dt).x != 540)
    return 5;
  if (f.update({90, 180}, 30).x != 90)
    return 6;
}
