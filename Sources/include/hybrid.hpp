#pragma once
#include "tracking.hpp"

// Une fixation donne une impulsion, jamais une vitesse entretenue.
class Hybrid {
  enum State { Waiting, Centering, Armed, Aiming, Pulse } state = Waiting;
  double since{}, last = -1;
  Point anchor{}, velocity{};
  static double distance(Point a, Point b = {}) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }

public:
  const char *label = "Recentrer";
  double until{};
  Point reset(const char *message = "Recentrer") {
    *this = {};
    label = message;
    return {};
  }
  Point update(const Tracker &head, int speed, std::optional<Point> raw,
               std::optional<Point> filtered, double time) {
    if (!head.ready())
      return reset("Centrer la tête");
    if (head.speedRatio() > 0) {
      reset("Priorité tête");
      return head.velocity(speed);
    }
    if (!raw || !filtered ||
        !std::isfinite(raw->x + raw->y + filtered->x + filtered->y))
      return reset("Regard perdu");
    if (time <= last || time - last > .15)
      reset();
    last = time;
    Point center{320, 240};
    double r = distance(*raw, center), d = distance(*filtered, center);
    if (r > 150 || d > 150)
      return reset("Hors zone");
    if (state == Pulse) {
      if (time >= until || r < 35 || distance(*raw, anchor) > 45)
        return reset();
      return velocity;
    }
    if (state == Waiting || state == Centering) {
      if (r > 32 || d > 32)
        return reset();
      if (state == Waiting) {
        since = time;
        state = Centering;
      }
      if (time - since >= .15) {
        state = Armed;
        label = "Yeux prêts";
      }
      return {};
    }
    if (r < 50 || d < 50 || distance(*raw, *filtered) > 32) {
      state = Armed;
      label = "Yeux prêts";
      return {};
    }
    if (state != Aiming || distance(*raw, anchor) > 35) {
      anchor = *filtered;
      since = time;
      state = Aiming;
      label = "Fixation";
      return {};
    }
    if (time - since < .10)
      return {};
    state = Pulse;
    label = "Correction";
    until = time + .14;
    double gain = std::min(80., speed * .15) * (d - 30) / 120 / d;
    velocity = {(filtered->x - center.x) * gain,
                (filtered->y - center.y) * gain};
    return velocity;
  }
};
