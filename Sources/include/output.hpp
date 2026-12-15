#pragma once
#include "tracking.hpp"
#include <chrono>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

// La consigne est une vitesse en unités/s. Aucun déplacement n'est mis en file.
class RateIntegrator {
  Point velocity{}, rest{};
  double last{}, expiry{};

public:
  void set(Point next, double time, double deadline) {
    if (time >= expiry || (next.x == 0 && next.y == 0)) {
      rest = {};
      last = time;
    }
    velocity = next;
    expiry = deadline;
  }
  Motion tick(double time) {
    if (time >= expiry) {
      *this = {};
      return {};
    }
    // Ne jamais rattraper d'un coup une longue pause de l'ordonnanceur.
    double dt = std::clamp(time - last, 0., .012);
    last = time;
    auto axis = [&](double v, double &fraction) {
      fraction += v * dt;
      int delta = static_cast<int>(std::nearbyint(fraction));
      fraction -= delta;
      return delta;
    };
    return {axis(velocity.x, rest.x), axis(velocity.y, rest.y)};
  }
};

class MotionOutput {
  using Clock = std::chrono::steady_clock;
  static double seconds() {
    return std::chrono::duration<double>(Clock::now().time_since_epoch())
        .count();
  }
  std::mutex lock;
  RateIntegrator rate;
  std::exception_ptr error;
  std::jthread worker;

public:
  explicit MotionOutput(std::function<void(Motion)> emit)
      : worker([this, emit = std::move(emit)](std::stop_token stop) {
          constexpr auto period = std::chrono::milliseconds(4);
          auto next = Clock::now();
          while (!stop.stop_requested()) {
            next += period;
            std::this_thread::sleep_until(next);
            std::lock_guard guard(lock);
            if (stop.stop_requested())
              return;
            auto delta = rate.tick(seconds());
            try {
              if (delta != Motion{})
                emit(delta);
            } catch (...) {
              error = std::current_exception();
              return;
            }
            if (Clock::now() >= next + period)
              next = Clock::now();
          }
        }) {}
  void set(Point velocity, std::chrono::steady_clock::time_point deadline) {
    std::lock_guard guard(lock);
    if (error)
      std::rethrow_exception(error);
    double time = seconds();
    rate.set(
        velocity, time,
        std::chrono::duration<double>(deadline.time_since_epoch()).count());
  }
  void clear() { set({}, {}); }
};
