#include "hybrid.hpp"
#include "output.hpp"
#include <iostream>

int main() {
  Tracker head(true);
  head.restore({});
  Hybrid h;
  Point center{320, 240}, right{470, 240};
  double t = 0;
  auto step = [&](Point p) {
    t += .032;
    return h.update(head, 600, p, p, t);
  };
  auto quiet = [&](Point p, int n) {
    while (n--) {
      auto v = step(p);
      if (v.x || v.y)
        return false;
    }
    return true;
  };
  if (!quiet(right, 20))
    return 1;
  for (int i = 0; i < 20; i++)
    head.update(Point{}, .032, 600);
  if (!quiet(right, 20) || !quiet(center, 8) || !quiet(right, 3) ||
      !quiet(center, 8) || !quiet({500, 240}, 20))
    return 2;
  for (int i = 0; i < 100; i++)
    if (!quiet({320. + (i % 2 ? 25 : -25), 240}, 1))
      return 3;
  if (!quiet(right, 4))
    return 4;
  Point v = step(right);
  if (v.x != 80 || v.y != 0)
    return 5;
  RateIntegrator rate;
  rate.set(v, t, h.until);
  int total = 0;
  for (int i = 1; i <= 500; ++i) {
    if (i % 8 == 0) {
      v = step(right);
      rate.set(v, t, h.until);
    }
    total += rate.tick(t + (i % 8) * .004).x;
  }
  std::cout << "Fixation maintenue 2 s, 250 Hz : " << total << " unités\n";
  if (total < 10 || total > 12 || !quiet(right, 100))
    return 6;
  if (!quiet(center, 8) || !quiet({240, 160}, 4))
    return 7;
  v = step({240, 160});
  if (v.x >= 0 || v.y != v.x)
    return 8;
  v = h.update(head, 600, {}, {}, t += .032);
  if (v.x || v.y || !quiet(right, 20))
    return 9;
  if (!quiet(center, 8) || !quiet(right, 4))
    return 10;
  t += .2;
  if (!quiet(right, 20))
    return 11;
  head.update(Point{-11, 0}, .032, 600);
  for (int i = 0; i < 80; i++) {
    v = step({230, 240});
    if (v.x != 300 || v.y)
      return 12;
  }
  head.suspend();
  if (!quiet(right, 20))
    return 13;
}
