#include "gaze.hpp"
#include <iomanip>
#include <iostream>
#include <stdexcept>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error(std::to_string(__LINE__));                      \
  } while (false)

// Les deux axes sont volontairement non orthogonaux.
Eyes sample(Point p) {
  Eyes e;
  double u = (p.x - 320) / 268, v = (p.y - 240) / 196;
  e.contrast[0] = .6 * u + .2 * v;
  e.contrast[1] = .5 * v;
  return e;
}
template <class Scenario> Gaze run(const char *label, Scenario scenario) {
  Gaze g;
  g.begin(0);
  double t = 0;
  for (int pass = 0; pass < 2; ++pass) {
    CHECK(g.secondPass() == bool(pass));
    CHECK(!g.completed && !g.ready());
    for (size_t i = 0; i < Grid::marks.size(); ++i) {
      auto p = Grid::marks[i];
      CHECK(g.target && g.target->x == p.x && g.target->y == p.y);
      g.checkBottom(t);
      CHECK(!g.checking);
      // Aucune mesure durant le délai, en cas de perte ou sur une image
      // périmée.
      for (int j = 0; j < 25; ++j)
        g.update(sample({400, 300}), t + .02 * j);
      t += 1.1;
      g.update({}, t);
      g.update(sample(p), t + .01, true);
      for (int j = 0; j < 20; ++j) {
        CHECK(g.target && g.target->x == p.x && g.target->y == p.y);
        auto e = sample(pass ? scenario(p, i, j) : p);
        g.update(e, t += .04);
        if (j != 19)
          g.update(e, t);
      }
    }
  }
  CHECK(g.completed && g.ready() && !g.target);
  auto &r = g.report();
  std::cout << label << " : " << r.before << " -> " << r.heldOut
            << " px, retenue=" << r.applied << '\n';
  return g;
}
int main() {
  std::cout << std::fixed << std::setprecision(2);
  auto bias = run("Décalage et bruit", [](Point p, int, int j) {
    double d = j % 2 ? 3 : -3;
    return Point{p.x + 20 + d, p.y - 15 + d};
  });
  CHECK(bias.report().applied && bias.report().before > 24 &&
        bias.report().heldOut < 5);
  auto center = bias.calibration().project(sample({340, 225}).contrast);
  CHECK(std::hypot(center.x - 320, center.y - 240) < .01);
  auto scale = run("Échelle", [](Point p, int, int) {
    return Point{320 + .95 * (p.x - 320), 240 + 1.04 * (p.y - 240)};
  });
  CHECK(scale.report().applied && scale.report().heldOut < .01);
  for (auto p : Grid::marks) {
    auto actual = scale.calibration().project(
        sample({320 + .95 * (p.x - 320), 240 + 1.04 * (p.y - 240)}).contrast);
    CHECK(std::hypot(actual.x - p.x, actual.y - p.y) < .01);
  }
  auto zero = run("Aucun biais", [](Point p, int, int) { return p; });
  CHECK(!zero.report().applied);
  auto noise = run("Bruit seul", [](Point p, int i, int j) {
    return Point{p.x + ((i + j) % 2 ? 27 : -27), p.y + (j % 2 ? 14 : -14)};
  });
  CHECK(!noise.report().applied);
  auto localized = run("Une cible décalée", [](Point p, int i, int) {
    return Point{p.x + (i == 3 ? 90 : 0), p.y};
  });
  CHECK(!localized.report().applied);
  auto extreme = run("Fort biais", [](Point p, int, int) {
    return Point{p.x + 100, p.y + 80};
  });
  auto limited = extreme.calibration().project(sample({420, 320}).contrast);
  CHECK(extreme.report().applied &&
        std::hypot(limited.x - 420, limited.y - 320) <= 48.01);
  auto inconsistent = run("Biais incohérent", [](Point p, int i, int) {
    return Point{p.x + (i % 2 ? 40 : -40), p.y};
  });
  CHECK(!inconsistent.report().applied);
}
