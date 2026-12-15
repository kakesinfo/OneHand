#pragma once
#include "gaze-filter.hpp"
#include "tracking.hpp"
#include <array>
#include <string>

#include "grid.hpp"
class Gaze {
  GazeModel model;
  Grid grid;
  double start{};
  int phase = -1;
  std::array<double, 15> errors{};
  size_t collected{};
  double checkStart{};
  void lost(double now) {
    if (now - start > .18) {
      filter = {};
      motion = {};
    }
    if (checking && now - start > .35)
      collected = 0;
  }
  GazeFilter filter;
  GazeMotion motion;
  std::optional<Point> destination;

public:
  static constexpr auto marks = Grid::marks;
  bool ready() const { return phase == 9; }
  bool completed = false;
  const GazeModel &calibration() const { return model; }
  const auto &dispersion() const { return grid.dispersion; }
  bool restore(GazeModel saved) {
    if (!saved.prepare())
      return false;
    *this = Gaze{};
    phase = 9;
    model = saved;
    status = "Calibration chargée";
    return true;
  }
  bool checking = false;
  std::optional<int> verticalError;
  void checkBottom(double now) {
    if (!ready())
      return;
    checking = true;
    collected = 0;
    verticalError.reset();
    checkStart = now;
  }
  std::optional<Point> target, cursor;
  std::optional<std::pair<Point, Point>> eyes;
  std::string status = "Espace pour commencer";
  void animate(double now) { cursor = motion.draw(destination, now); }
  void begin(double now) {
    *this = Gaze{};
    phase = 0;
    start = now;
    target = marks[0];
  }
  void update(const std::optional<Eyes> &observation, double now,
              bool stale = false) {
    destination.reset();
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
    if (phase == 10) {
      status = "Signal faible · Espace pour refaire";
      return;
    }
    if (!std::isfinite(e.pose.x + e.pose.y) ||
        !(GazeModel::dot(e.contrast, e.contrast) < 5)) {
      lost(now);
      status = "Regard incertain";
      return;
    }
    if (phase == 0 && grid.batches[0].empty())
      model.reference = e.pose;
    if (std::hypot(model.reference.x - e.pose.x, model.reference.y - e.pose.y) >
        5) {
      lost(now);
      status = "Revenir à la pose de départ";
      return;
    }
    if (phase < 9) {
      auto &batch = grid.batches[phase];
      status = "Cible " + std::to_string(phase + 1) + "/9   ·   ";
      if (now - start < 1.) {
        status += "Viser le point jaune";
        return;
      }
      batch.push_back(e.contrast);
      status += std::to_string(batch.size() * 100 / Grid::samples) + " %";
      if (batch.size() < Grid::samples)
        return;
      start = now;
      if (!grid.finish(phase)) {
        status = "Mesures instables · viser encore";
        return;
      }
      if (++phase < 9) {
        target = marks[phase];
        return;
      }
      target.reset();
      completed = grid.fit(model);
      grid.batches = {};
      grid.means = {};
      if (!completed) {
        phase = 10;
        status = "Signal faible · Espace pour refaire";
      } else
        status = "Calibration terminée";
      return;
    }
    auto estimate = model.project(e.contrast);
    if (!std::isfinite(estimate.x + estimate.y) ||
        std::abs(estimate.x - 320) > 536 || std::abs(estimate.y - 240) > 392) {
      lost(now);
      status = "Regard incertain";
      return;
    }
    // Vérification indépendante, avant lissage et bornage à la fenêtre.
    if (checking && now - checkStart >= 1.) {
      errors[collected++] = estimate.y - marks.back().y;
      if (collected == errors.size()) {
        std::sort(errors.begin(), errors.end());
        verticalError = std::lround(errors[errors.size() / 2]);
        checking = false;
      }
    }
    estimate = filter.update(estimate, now);
    start = now;
    destination = Point{std::clamp(estimate.x, 12., 628.),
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
