#pragma once
#include "grid.hpp"

// Coordonnées logiques de la vidéo, jamais celles de l'anneau animé.
struct GazeCorrection {
  struct Target {
    int accepted{};
    Point bias{};
    double before{}, heldOut{};
  };
  std::array<Target, 9> targets{};
  double before{}, heldOut{};
  bool applied = false;

private:
  struct Axis {
    double gain = 1, shift = 0;
  };
  struct Adjustment {
    Axis x, y;
    Point map(Point p) const {
      return {320 + x.gain * (p.x - 320) + x.shift,
              240 + y.gain * (p.y - 240) + y.shift};
    }
  };
  static double median(std::vector<double> v) {
    if (v.empty())
      return 0;
    std::sort(v.begin(), v.end());
    return (v[(v.size() - 1) / 2] + v[v.size() / 2]) * .5;
  }
  using Samples = std::array<std::vector<Point>, 9>;
  static double error(const Samples &samples, size_t i, Adjustment adjustment) {
    double total = 0;
    for (auto p : samples[i]) {
      auto q = adjustment.map(p);
      total += std::hypot(q.x - Grid::marks[i].x, q.y - Grid::marks[i].y);
    }
    return total / samples[i].size();
  }
  // Médiane des pentes entre colonnes (ou lignes) distinctes, puis
  // médiane des décalages. Chaque cible a le même poids.
  Adjustment fit(size_t skip) const {
    auto fitAxis = [&](bool horizontal) {
      auto coordinate = [&](Point p) { return horizontal ? p.x : p.y; };
      double center = horizontal ? 320 : 240;
      auto predicted = [&](size_t i) {
        return coordinate(Grid::marks[i]) + coordinate(targets[i].bias) -
               center;
      };
      std::vector<double> slopes, offsets;
      for (size_t i = 0; i < targets.size(); ++i) {
        if (i == skip)
          continue;
        for (size_t j = 0; j < i; ++j) {
          if (j == skip)
            continue;
          double expected =
              coordinate(Grid::marks[i]) - coordinate(Grid::marks[j]);
          double measured = predicted(i) - predicted(j);
          if (expected != 0 && measured / expected > .5)
            slopes.push_back(expected / measured);
        }
      }
      Axis a;
      if (slopes.size() >= 10)
        a.gain = std::clamp(median(slopes), .9, 1.1);
      for (size_t i = 0; i < targets.size(); ++i)
        if (i != skip)
          offsets.push_back(coordinate(Grid::marks[i]) - center -
                            a.gain * predicted(i));
      a.shift = std::clamp(median(offsets), -32., 32.);
      return a;
    };
    Adjustment a{fitAxis(true), fitAxis(false)};
    // Limite la correction dans tout le domaine accepté (±2 fois la grille).
    double bound =
        std::hypot(std::abs(a.x.shift) + 536 * std::abs(a.x.gain - 1),
                   std::abs(a.y.shift) + 392 * std::abs(a.y.gain - 1));
    if (bound > 48)
      for (auto axis : {&a.x, &a.y}) {
        axis->gain = 1 + (axis->gain - 1) * 48 / bound;
        axis->shift *= 48 / bound;
      }
    return a;
  }

public:
  void evaluate(const Grid &grid, GazeModel &model) {
    *this = {};
    Samples samples;
    for (size_t i = 0; i < targets.size(); ++i) {
      if (grid.batches[i].size() < 16)
        return;
      std::vector<double> x, y;
      for (auto &f : grid.batches[i]) {
        auto p = model.project(f);
        samples[i].push_back(p);
        x.push_back(p.x - Grid::marks[i].x);
        y.push_back(p.y - Grid::marks[i].y);
      }
      targets[i].bias = {median(x), median(y)};
      targets[i].accepted = int(samples[i].size());
    }
    int improved = 0;
    double worst = 0;
    for (size_t i = 0; i < targets.size(); ++i) {
      auto &t = targets[i];
      t.before = error(samples, i, {});
      t.heldOut = error(samples, i, fit(i));
      before += t.before / 9;
      heldOut += t.heldOut / 9;
      improved += t.heldOut < t.before;
      worst = std::max(worst, t.heldOut - t.before);
    }
    if (improved < 6 || worst > 12 ||
        before - heldOut < std::max(2., before * .05))
      return;
    auto a = fit(targets.size());
    // Intégrer le gain et le décalage au modèle v1, sans sérialiser
    // de mesures ni changer le format des profils existants.
    auto candidate = model;
    double u = a.x.shift / (268 * a.x.gain), v = a.y.shift / (196 * a.y.gain);
    candidate.bias = {(model.bias.x - model.hh * u - model.hv * v) / a.x.gain,
                      (model.bias.y - model.hv * u - model.vv * v) / a.y.gain};
    for (auto &c : candidate.horizontal)
      c /= a.x.gain;
    for (auto &c : candidate.vertical)
      c /= a.y.gain;
    if (!candidate.prepare())
      return;
    double finalError = 0;
    for (size_t i = 0; i < targets.size(); ++i)
      finalError += error(samples, i, a) / 9;
    if (finalError >= before)
      return;
    model = candidate;
    applied = true;
  }
};
