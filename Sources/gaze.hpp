#pragma once
#include "tracking.hpp"
#include <array>
#include <string>

// Deux petites cartes de contraste des yeux. Les exemples restent en mémoire.
using Features = std::array<double, 2 * 16 * 8>;
struct Eyes {
  Features contrast{};
  Point left{}, right{}, pose{};
};
class Gaze {
  static constexpr int samples = 16;
  std::array<Features, 5> means{};
  Features horizontal{}, vertical{};
  double hh{}, vv{}, hv{}, det{}, noise{}, start{};
  int phase = -1, count = 0;
  Point reference{};
  std::array<double, 15> errors{};
  size_t collected{};
  double checkStart{};
  void lost(double now) {
    filtered.reset();
    if (checking && now - start > .35)
      collected = 0;
  }
  std::optional<Point> filtered;
  static double dot(const Features &a, const Features &b) {
    double total = 0;
    for (size_t i = 0; i < a.size(); ++i)
      total += a[i] * b[i];
    return total;
  }
  bool fit() {
    for (size_t i = 0; i < horizontal.size(); ++i) {
      horizontal[i] = (means[2][i] - means[1][i]) * .5;
      vertical[i] = (means[4][i] - means[3][i]) * .5;
    }
    hh = dot(horizontal, horizontal);
    vv = dot(vertical, vertical);
    hv = dot(horizontal, vertical);
    det = hh * vv - hv * hv;
    noise /= 5 * (samples - 1);
    return std::min(hh, vv) > std::max(.001, noise / samples) &&
           det > .12 * hh * vv;
  }

public:
  static constexpr std::array<Point, 5> marks{
      {{320, 240}, {52, 240}, {588, 240}, {320, 44}, {320, 436}}};
  bool checking = false;
  std::optional<int> verticalError;
  void checkBottom(double now) {
    if (phase != 5)
      return;
    checking = true;
    collected = 0;
    verticalError.reset();
    checkStart = now;
  }
  std::optional<Point> target, cursor;
  std::optional<std::pair<Point, Point>> eyes;
  std::string status = "Espace pour commencer";
  void begin(double now) {
    *this = Gaze{};
    phase = 0;
    start = now;
    target = marks[0];
  }
  void update(const std::optional<Eyes> &observation, double now,
              bool stale = false) {
    cursor.reset();
    eyes.reset();
    if (stale || !observation) {
      lost(now);
      status =
          stale ? "Flux interrompu" : "Deux yeux requis · regard incertain";
      return;
    }
    auto &e = *observation;
    eyes = {{e.left, e.right}};
    if (phase < 0) {
      status = "Espace pour commencer";
      return;
    }
    if (phase == 6) {
      status = "Signal faible · Espace pour refaire";
      return;
    }
    if (phase == 0 && count == 0)
      reference = e.pose;
    if (std::hypot(reference.x - e.pose.x, reference.y - e.pose.y) > 5) {
      lost(now);
      status = "Revenir à la pose de départ";
      return;
    }
    if (phase < 5) {
      status = "Fixer la cible " + std::to_string(phase + 1) + "/5   ·   " +
               std::to_string(count * 100 / samples) + " %";
      if (now - start < 1.)
        return;
      auto &mean = means[phase];
      ++count;
      for (size_t i = 0; i < mean.size(); ++i) {
        double d = e.contrast[i] - mean[i];
        mean[i] += d / count;
        noise += d * (e.contrast[i] - mean[i]);
      }
      if (count < samples)
        return;
      count = 0;
      start = now;
      if (++phase < 5) {
        target = marks[phase];
        return;
      }
      target.reset();
      if (!fit()) {
        phase = 6;
        status = "Signal faible · Espace pour refaire";
      }
      return;
    }
    Features delta;
    for (size_t i = 0; i < delta.size(); ++i)
      delta[i] = e.contrast[i] - means[0][i];
    double h = dot(delta, horizontal), v = dot(delta, vertical);
    double x = (h * vv - v * hv) / det, y = (v * hh - h * hv) / det;
    double residual = dot(delta, delta) - x * h - y * v;
    if (!std::isfinite(x + y) || std::abs(x) > 2 || std::abs(y) > 2 ||
        residual > std::max(.02, noise * 4 + hh + vv)) {
      lost(now);
      status = "Regard incertain";
      return;
    }
    Point estimate{320 + 268 * x, 240 + 196 * y};
    // Vérification indépendante, avant lissage et bornage à la fenêtre.
    if (checking && now - checkStart >= 1.) {
      errors[collected++] = estimate.y - marks.back().y;
      if (collected == errors.size()) {
        std::sort(errors.begin(), errors.end());
        verticalError = std::lround(errors[errors.size() / 2]);
        checking = false;
      }
    }
    if (filtered) {
      double gap =
          std::hypot(estimate.x - filtered->x, estimate.y - filtered->y);
      double base = 1 - std::exp(-std::max(0., now - start) / .15);
      double k = std::lerp(base, 1., std::clamp((gap - 12.) / 48., 0., 1.));
      estimate = {filtered->x + k * (estimate.x - filtered->x),
                  filtered->y + k * (estimate.y - filtered->y)};
    }
    start = now;
    filtered = estimate;
    cursor = Point{std::clamp(estimate.x, 12., 628.),
                   std::clamp(estimate.y, 12., 468.)};
    status = "Regard estimé";
    if (checking)
      status = "Fixer la croix basse   " + std::to_string(collected) + "/15";
    if (verticalError) {
      int dy = *verticalError;
      status = dy == 0 ? "Bas : centré"
                       : "Bas : " + std::to_string(std::abs(dy)) +
                             (dy < 0 ? " px au-dessus" : " px en dessous");
    }
  }
};
