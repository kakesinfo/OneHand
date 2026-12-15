#include "output.hpp"
#include <atomic>
#include <iostream>
#define CHECK(expr)                                                            \
  do {                                                                         \
    if (!(expr)) {                                                             \
      std::cerr << "Échec ligne " << __LINE__ << ": " << #expr << '\n';        \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main() {
  using namespace std::chrono;
  RateIntegrator r;
  for (int fps : {15, 24, 30, 60, 120}) {
    r = {};
    int frames = 0, x = 0, y = 0;
    for (int tick = 1; tick <= 250; ++tick) {
      double t = tick * .004;
      while (double(frames) / fps < t) {
        double capture = double(frames++) / fps;
        r.set({180, -240}, capture, capture + .15);
      }
      auto d = r.tick(t);
      x += d.x;
      y += d.y;
      CHECK(std::abs(d.x) <= 1 && std::abs(d.y) <= 1);
    }
    CHECK(x == 180 && y == -240);
  }
  r = {};
  r.set({600, 0}, 0, .15);
  CHECK(r.tick(.004).x == 2);
  r.set({}, .005, .005);
  CHECK(r.tick(.008) == Motion{});
  r.set({600, 0}, .01, .16);
  CHECK(r.tick(.014).x == 2);
  CHECK(r.tick(.155).x <= 8);
  CHECK(r.tick(.16) == Motion{} && r.tick(.2) == Motion{});
  // Simulation à horloge réelle avec une caméra à 24 Hz, sans uinput.
  std::atomic<int> total{}, packets{}, peak{};
  {
    MotionOutput output([&](Motion d) {
      total += d.x;
      peak = std::max(peak.load(), d.x);
      ++packets;
    });
    auto start = steady_clock::now();
    for (int i = 1; i <= 24; ++i) {
      output.set({600, 0}, steady_clock::now() + milliseconds(150));
      std::this_thread::sleep_until(start + nanoseconds(i * 1000000000LL / 24));
    }
    output.clear();
    int atStop = total;
    std::this_thread::sleep_for(milliseconds(20));
    CHECK(atStop == total);
    std::cout << "24 images, " << packets << " mouvements, " << total
              << " unités, maximum " << peak << " par mouvement\n";
    CHECK(packets > 24 && total > 0 && peak <= 8);
    output.set({600, 0}, steady_clock::now() + milliseconds(20));
    std::this_thread::sleep_for(milliseconds(40));
    int expired = total;
    std::this_thread::sleep_for(milliseconds(20));
    CHECK(expired == total);
    output.set({600, 0}, steady_clock::now() + milliseconds(150));
  }
  int final = total;
  std::this_thread::sleep_for(milliseconds(10));
  CHECK(final == total);
}
