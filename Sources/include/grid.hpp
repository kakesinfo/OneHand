#pragma once
#include "tracking.hpp"
#include <array>
#include <numeric>
#include <vector>

inline constexpr int eyeCapacity = 32 * 16;
using Features = std::array<double, 2 * eyeCapacity>;
struct Eyes {
  Features contrast{};
  Point left{}, right{}, pose{};
};

struct GazeModel {
  Features horizontal{}, vertical{};
  Point reference{}, bias{};
  double hh{}, vv{}, hv{}, det{};
  static double dot(const Features &a, const Features &b) {
    return std::inner_product(a.begin(), a.end(), b.begin(), 0.);
  }
  bool prepare() {
    hh = dot(horizontal, horizontal);
    vv = dot(vertical, vertical);
    hv = dot(horizontal, vertical);
    det = hh * vv - hv * hv;
    return std::abs(reference.x) <= 65 && std::abs(reference.y) <= 50 &&
           std::abs(bias.x) <= 4 && std::abs(bias.y) <= 4 && hh > .001 &&
           vv > .001 && hh < 4 && vv < 4 && det > .12 * hh * vv;
  }
  Point project(const Features &features) const {
    double h = dot(features, horizontal) - bias.x,
           v = dot(features, vertical) - bias.y;
    return {320 + 268 * (h * vv - v * hv) / det,
            240 + 196 * (v * hh - h * hv) / det};
  }
};

struct Grid {
  static constexpr std::array<Point, 9> marks{{{320, 240},
                                               {52, 240},
                                               {52, 44},
                                               {320, 44},
                                               {588, 44},
                                               {588, 240},
                                               {588, 436},
                                               {52, 436},
                                               {320, 436}}};
  static constexpr int samples = 20;
  struct Result {
    int accepted{};
    double rmsX{}, rmsY{};
  };
  std::array<Result, 9> dispersion{};
  std::array<std::vector<Features>, 9> batches;
  std::array<Features, 9> means{};
  static double distance(const Features &a, const Features &b) {
    double total = 0;
    for (size_t i = 0; i < a.size(); ++i) {
      double d = a[i] - b[i];
      total += d * d;
    }
    return std::sqrt(total);
  }
  static double median(std::array<double, samples> a) {
    std::sort(a.begin(), a.end());
    return (a[samples / 2 - 1] + a[samples / 2]) * .5;
  }
  // Centre robuste de la série, puis rejet par écart absolu médian.
  bool finish(int index) {
    auto &batch = batches[index];
    if (batch.size() != samples)
      return false;
    Features center{};
    for (size_t j = 0; j < center.size(); ++j) {
      std::array<double, samples> values{};
      for (int i = 0; i < samples; ++i)
        values[i] = batch[i][j];
      center[j] = median(values);
    }
    std::array<double, samples> distances{};
    for (int i = 0; i < samples; ++i)
      distances[i] = distance(batch[i], center);
    double middle = median(distances);
    for (auto &d : distances)
      d = std::abs(d - middle);
    double limit = middle + std::max(.005, 4.45 * median(distances));
    std::erase_if(
        batch, [&](const Features &f) { return distance(f, center) > limit; });
    if (batch.size() < 16) {
      batch.clear();
      return false;
    }
    dispersion[index].accepted = int(batch.size());
    for (auto &f : batch)
      for (size_t j = 0; j < f.size(); ++j)
        means[index][j] += f[j] / batch.size();
    return true;
  }
  bool fit(GazeModel &model) {
    Features center{};
    double noise = 0;
    for (size_t i = 0; i < marks.size(); ++i) {
      if (batches[i].size() < 16)
        return false;
      // Ajustement affine équilibré sur les trois lignes et colonnes.
      double x = (marks[i].x - 320) / 268, y = (marks[i].y - 240) / 196;
      for (size_t k = 0; k < center.size(); ++k) {
        center[k] += means[i][k] / 9;
        model.horizontal[k] += x * means[i][k] / 6;
        model.vertical[k] += y * means[i][k] / 6;
      }
      for (auto &f : batches[i]) {
        double d = distance(f, means[i]);
        noise += d * d / (9 * (batches[i].size() - 1));
      }
    }
    model.bias = {model.dot(center, model.horizontal),
                  model.dot(center, model.vertical)};
    if (!model.prepare() || std::min(model.hh, model.vv) <= noise / 16)
      return false;
    for (size_t i = 0; i < marks.size(); ++i) {
      auto p = model.project(means[i]);
      auto &r = dispersion[i];
      for (auto &f : batches[i]) {
        auto q = model.project(f);
        r.rmsX += (q.x - p.x) * (q.x - p.x);
        r.rmsY += (q.y - p.y) * (q.y - p.y);
      }
      r.rmsX = std::sqrt(r.rmsX / r.accepted);
      r.rmsY = std::sqrt(r.rmsY / r.accepted);
    }
    return true;
  }
};
