#include "tracking.hpp"
#include <iostream>

#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::cerr << "Échec ligne " << __LINE__ << ": " << #expr << '\n';        \
      return 1;                                                                \
    }                                                                          \
  } while (false)

// Une origine non nulle vérifie que la direction est relative à la calibration.
constexpr Point origin{5, -2};
Tracker calibrated() {
  Tracker t(true, 3);
  for (int i = 0; i < 20; ++i)
    t.update(origin, 1. / 30, 600);
  return t;
}
Motion second(Point direction, int fps = 30, int speed = 600) {
  auto t = calibrated();
  Motion sum;
  for (int i = 0; i < fps; ++i) {
    auto m = t.update(Point{origin.x - direction.x, origin.y + direction.y},
                      1. / fps, speed);
    sum.x += m.x;
    sum.y += m.y;
  }
  return sum;
}
int main() {
  CHECK(second({1, 2}) == Motion{});
  CHECK(second({0, -3}) == Motion{});
  CHECK(second({2.5, 2.5}).x > 0);
  CHECK(second({-11, 0}).x == -300);
  CHECK(second({0, -11}).y == -300);
  CHECK(second({0, 11}).y == 300);
  CHECK(second({7, 0}).x < second({11, 0}).x);
  CHECK(second({11, 0}).x < second({19, 0}).x);
  CHECK(second({23, 0}).x == 600);
  CHECK(second({11, 0}, 30, 300).x == 150);
  for (int fps : {10, 15, 24, 30, 60, 120, 240}) {
    auto m = second({6.6, -8.8}, fps);
    CHECK(std::abs(m.x - 180) <= 1 && std::abs(m.y + 240) <= 1);
    auto max = second({12, 16}, fps);
    CHECK(std::abs(std::hypot(max.x, max.y) - 600) < 1.5);
  }
  auto t = calibrated();
  Point held{origin.x - 11, origin.y};
  for (int i = 0; i < 100; ++i)
    CHECK(t.update(held, 1. / 30, 600).x == 10);
  CHECK(t.update(origin, 1. / 30, 600) == Motion{});
  CHECK(t.update(held, .03, 600).x > 0);
  CHECK(t.update({}, .03, 600) == Motion{} && !t.ready());
  CHECK(t.update(held, .03, 600) == Motion{});
  t = calibrated();
  CHECK(t.update(held, .16, 600) == Motion{} && !t.ready());
  t = calibrated();
  CHECK(t.update(Point{40, 0}, .03, 600) == Motion{} && !t.ready());
}
