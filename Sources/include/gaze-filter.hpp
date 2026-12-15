#pragma once
#include "tracking.hpp"
#include <array>

// Filtre réservé au repère visuel, en pixels logiques de l'aperçu.
class GazeFilter {
  Point position{};
  std::array<Point, 7> history{};
  size_t count{};
  double last{};
  static double distance(Point a, Point b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  }
  Point restart(Point p, double now) {
    last = now;
    position = p;
    count = 1;
    history[0] = p;
    return p;
  }

public:
  Point update(Point raw, double now) {
    double dt = now - last;
    if (!count || dt <= 0 || dt > .18)
      return restart(raw, now);
    last = now;
    auto previous = history[count - 1];
    if (count == history.size()) {
      std::rotate(history.begin(), history.begin() + 1, history.end());
      --count;
    }
    history[count++] = raw;
    double gap = distance(position, raw);
    // Une mesure isolée ne doit pas déplacer l'anneau vers un bord.
    if (gap > 65) {
      if (distance(position, previous) > 65 &&
          distance(previous, raw) < std::max(55., gap * .35))
        return restart({(previous.x + raw.x) * .5, (previous.y + raw.y) * .5},
                       now);
      // Amorce très légère avant confirmation, sans suivre un pic isolé.
      return {position.x + 2 * (raw.x - position.x) / gap,
              position.y + 2 * (raw.y - position.y) / gap};
    }
    double path = 0, longest = 0;
    for (size_t i = 1; i < count; ++i) {
      double step = distance(history[i - 1], history[i]);
      path += step;
      longest = std::max(longest, step);
    }
    // Un contour parcouru régulièrement progresse presque aussi loin que
    // le chemin cumulé. En fixation, les allers-retours dominent.
    double coherence =
        count >= 4 && path > 0 ? distance(history[0], raw) / path : 0;
    if (count == history.size() && path > 0) {
      // La moyenne des deux extrémités réduit le poids d'une seule mesure.
      double drift =
          std::hypot(raw.x + previous.x - history[0].x - history[1].x,
                     raw.y + previous.y - history[0].y - history[1].y) *
          .5;
      coherence = drift * 1.2 / path;
    }
    if (longest > path * .55)
      coherence = 0;
    double motion = std::clamp((coherence - .27) / .6, 0., 1.);
    double gain =
        std::lerp(1 - std::exp(-dt / .32), 1 - std::exp(-dt / .04), motion);
    // Borner l'influence du bruit sans créer de zone morte.
    if (gap > 0)
      gain *= std::min(1., std::lerp(18., 65., motion) / gap);
    position.x += gain * (raw.x - position.x);
    position.y += gain * (raw.y - position.y);
    return position;
  }
};

// La cible est mesurée par la caméra. Cette position est calculée à chaque
// rendu, sans extrapolation au-delà de la cible ni rattrapage après une pause.
class GazeMotion {
  std::optional<Point> position;
  double last{}, speed{};

public:
  std::optional<Point> draw(std::optional<Point> target, double now) {
    if (!target) {
      speed = 0;
      if (now - last > .18)
        position.reset();
      return {};
    }
    if (!position) {
      last = now;
      position = target;
      return position;
    }
    double dt = std::clamp(now - last, 0., .018);
    last = now;
    double x = target->x - position->x, y = target->y - position->y;
    double gap = std::hypot(x, y);
    if (gap < .01) {
      speed = 0;
      return position;
    }
    speed = std::min({speed + dt * 180000., 3400., gap / .023});
    double step = std::min({speed * dt, 36., gap});
    position->x += step * x / gap;
    position->y += step * y / gap;
    return position;
  }
};
