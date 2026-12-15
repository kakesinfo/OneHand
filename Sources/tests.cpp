#include "cameras.hpp"
#include "tracking.hpp"
#include <iostream>
#include <unistd.h>
#define VERIFY(test)                                                           \
  do {                                                                         \
    if (!(test)) {                                                             \
      std::cerr << "Échec ligne " << __LINE__ << '\n';                         \
      return 1;                                                                \
    }                                                                          \
  } while (false)
int main() {
  char temp[] = "/tmp/one-hand-test-XXXXXX";
  VERIFY(mkdtemp(temp));
  std::filesystem::path root(temp);
  VERIFY(cameras(root).empty());
  std::filesystem::create_directory(root / "video7");
  std::ofstream(root / "video7/name") << "DroidCam Video";
  auto list = cameras(root);
  std::filesystem::remove_all(root);
  VERIFY(selectCamera(list, "droidcam") == "/dev/video7");
  VERIFY(selectCamera(list, "/dev/video7") == "/dev/video7");
  list.push_back({"/dev/video8", "DroidCam"});
  try {
    selectCamera(list, "DroidCam");
    return 1;
  } catch (const std::runtime_error &) {
  }
  std::vector<unsigned char> planar(100);
  for (int i = 0; i < 9; ++i)
    planar[22 + i % 3 + 10 * (i / 3)] = 235;
  VERIFY(detect(planar, 10, 10, 10, 210, 1)->x == 3);
  constexpr int w = 240, h = 160, stride = 512;
  std::vector<unsigned char> frame(h * stride);
  auto spot = [&](int x, int y) {
    for (int j = y - 2; j <= y + 2; ++j)
      for (int i = x - 2; i <= x + 2; ++i)
        frame[j * stride + 2 * i] = 235;
  };
  auto readPoint = [&] { return detect(frame, w, h, stride, 210); };
  Tracker t;
  auto step = [&] { return t.update(readPoint(), 1. / 30, 600); };
  VERIFY(!readPoint());
  spot(120, 80);
  auto p = readPoint();
  VERIFY(p && p->x == 120 && p->y == 80);
  VERIFY(!detect(frame, w, h, stride, 240));
  VERIFY(!detect(std::span(frame).first(500), w, h, stride, 210));
  for (int i = 0; i < 19; ++i)
    VERIFY(step() == Motion{} && !t.ready());
  VERIFY(step() == Motion{} && t.ready());
  VERIFY(t.update(Point{124, 76}, 0.03, 600) == Motion{});
  std::fill(frame.begin(), frame.end(), 0);
  spot(85, 115);
  VERIFY((step() == Motion{8, 8}));
  VERIFY((step() == Motion{8, 8}));
  spot(60, 40);
  VERIFY(!readPoint() && step() == Motion{} && !t.ready());
  std::fill(frame.begin(), frame.end(), 0);
  spot(2, 80);
  VERIFY(!readPoint());
  auto calibrate = [&] {
    for (int i = 0; i < 20; ++i)
      t.update(p, 0.03, 600);
  };
  calibrate();
  VERIFY(t.ready() && t.update({}, 0.03, 600) == Motion{} && !t.ready());
  calibrate();
  VERIFY(t.update(Point{180, 20}, 0.03, 600) == Motion{} && !t.ready());
  calibrate();
  VERIFY(t.update(Point{140, 60}, 0.2, 600) == Motion{} && !t.ready());
  calibrate();
  VERIFY((t.update(Point{155, 45}, 0.03, 600) == Motion{-7, -7}));
}
