#pragma once
#include "gaze-filter.hpp"
#include "tracking.hpp"
#include <array>
#include <string>

#include "correction.hpp"
class Gaze {
  GazeModel model;
  Grid grid;
  GazeCorrection result;
  std::array<Grid::Result, 9> firstDispersion{};
  bool second = false;
  double previousSample = -1, summaryUntil = 0;
  std::string summary;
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
  const GazeCorrection &report() const { return result; }
  bool secondPass() const { return second && phase >= 0 && phase < 9; }
  bool ready() const { return phase == 9; }
  bool completed = false;
  const GazeModel &calibration() const { return model; }
  const auto &dispersion() const { return second ? firstDispersion : grid.dispersion; }
  bool restore(GazeModel saved) {
    if (!saved.prepare())
      return false;
    *this = Gaze{};
    phase = 9;
    model = saved;
    status = "Calibration chargée";
    return true;
  }
  std::optional<Point> raw;
  auto filtered() const { return destination; }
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
    raw.reset();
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
    if (!second && phase == 0 && grid.batches[0].empty())
      model.reference = e.pose;
    if (std::hypot(model.reference.x - e.pose.x, model.reference.y - e.pose.y) >
        5) {
      lost(now);
      status = "Revenir à la pose de départ";
      return;
    }
    if (phase < 9) {
      auto &batch = grid.batches[phase];
      status =
          std::string(second ? "2/2 Vérification   " : "1/2 Calibration   ") +
          std::to_string(phase + 1) + "/9   ·   ";
      if (now - start < 1.) {
        status += second && phase == 0 ? "Refixer les 9 cibles" : "Viser le point jaune";
        return;
      }
      if (now <= previousSample)
        return;
      if (!batch.empty() && now - previousSample > .35) {
        batch.clear();
        start = now;
        status = "Pause · viser à nouveau";
        return;
      }
      if (second) {
        auto p = model.project(e.contrast);
        if (!std::isfinite(p.x + p.y) || std::abs(p.x - 320) > 536 ||
            std::abs(p.y - 240) > 392) {
          status = "2/2 Vérification · signal incertain";
          return;
        }
      }
      previousSample = now;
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
      if (!second) {
        if (!grid.fit(model)) {
          phase = 10;
          target.reset();
          status = "Signal faible · Espace pour refaire";
        } else {
          firstDispersion = grid.dispersion;
          second = true;
          phase = 0;
          target = marks[0];
          status = "2/2 Vérification · refixer les 9 cibles";
        }
      } else {
        result.evaluate(grid, model);
        completed = true;
        target.reset();
        summary =
            "Avant " + std::to_string(std::lround(result.before)) + " px · " +
            (result.applied ? "correction retenue" : "modèle initial conservé");
        summaryUntil = now + 5;
        status = summary;
      }
      grid.batches = {};
      grid.means = {};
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
    raw = estimate;
    estimate = filter.update(estimate, now);
    start = now;
    destination = Point{std::clamp(estimate.x, 12., 628.),
                        std::clamp(estimate.y, 12., 468.)};
    status = now < summaryUntil ? summary : "Regard estimé";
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
