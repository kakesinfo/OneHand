#include "gaze-filter.hpp"
#include <iomanip>
#include <iostream>
#include <stdexcept>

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
  GazeMotion display;
  Stats rms;
  double drawn = 0, peak = 0;
  Point last{};
  for (int i = 0; i < 264; ++i) {
    auto [target, raw] = sequence(i);
    auto a = previous.update(raw), b = filter.update(raw, i * dt);
    auto error = [](Point p, Point q) {
      return std::hypot(p.x - q.x, p.y - q.y);
    };
    for (int j = 0; j < 5; ++j) {
      double u = i + j / 5.;
      auto onScreen = *display.draw(b, u * dt);
      if (i >= 24) {
        double err = error(onScreen, sequence(u).first);
        drawn += err * err;
        peak = std::max(peak, error(onScreen, last));
      }
      last = onScreen;
    }
    if (i >= 24) {
      rms.before += std::pow(error(a, target), 2);
      rms.after += std::pow(error(b, target), 2);
    }
  }
  rms.before = std::sqrt(rms.before / 240);
  rms.after = std::sqrt(rms.after / 240);
  drawn = std::sqrt(drawn / 1200);
  std::cout << label << " RMS (px) : " << rms.before << " -> " << rms.after
            << " ; rendu 120 Hz " << drawn << ", pas maximal " << peak << "\n";
  if (drawn > 10 || peak > 15)
    throw std::runtime_error("Trajectoire instable");
  return rms;
}
int main() {
  std::cout << std::fixed << std::setprecision(2);
  for (bool top : {true, false}) {
    auto fixation =
        compare(top ? "Fixation haute" : "Fixation gauche", [&](double i) {
          Point p = top ? Point{320, 80} : Point{70, 240};
          double noise = 23 * std::sin(i * 1.7) + 9 * std::sin(i * .79);
          if (int(i) % 29 == 0)
            noise += int(i) % 2 ? 105 : -105;
          double small = 6 * std::cos(i * 2.7);
          return std::pair{p, Point{p.x + (top ? noise : small),
                                    p.y + (top ? small : noise)}};
        });
    if (fixation.after >= fixation.before * .5)
      return 1;
  }
  for (double noise : {0., 4.}) {
    auto contour =
        compare(noise ? "Contour bruité" : "Contour lent", [&](double i) {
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
  for (int hz : {60, 120, 0}) {
    GazeMotion motion;
    GazeFilter filter;
    Point target{100, 240};
    double t = 0, capture = 0, latency = 0, peak = 0, previous = 100;
    int steps = 0;
    for (int i = 0; t < .6; ++i) {
      if (t >= capture) {
        target = filter.update({t < .1 ? 100. : 540., 240}, t);
        if (t < .1)
          capture = .1;
        else
          capture += hz ? dt : std::array{.062, .026, .049, .033}[i % 4];
      }
      double x = motion.draw(target, t)->x;
      double step = x - previous;
      if (step < -.001 || x > 540.01)
        return 3;
      if (step > .5)
        ++steps;
      peak = std::max(peak, step);
      previous = x;
      if (!latency && x >= 496)
        latency = t - .1;
      t += hz ? 1. / hz : std::array{.007, .014, .009, .023, .011}[i % 5];
    }
    std::cout << hz << " Hz (0 = irrégulier) : pas maximal " << peak
              << " px, 90 % en " << 1000 * latency << " ms, " << steps
              << " pas\n";
    if (peak > 36.01 || steps < 12 || latency <= 0 || latency > .32 ||
        previous < 539)
      return 4;
    if (motion.draw({}, .61))
      return 5;
    if (motion.draw(Point{30, 180}, .65)->x < 500)
      return 6;
    if (motion.draw({}, .95) || motion.draw(Point{40, 180}, 1.)->x != 40)
      return 9;
  }
}
