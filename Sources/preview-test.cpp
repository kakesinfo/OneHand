#include "preview.hpp"
#include <iostream>
int main() try {
  Preview ui(640, 480, false);
  Tracker t;
  std::vector<unsigned char> frame(640 * 480, 48);
  for (int y = 238; y <= 242; ++y)
    for (int x = 318; x <= 322; ++x)
      frame[y * 640 + x] = 235;
  ui.upload(frame, 640, 1);
  auto p = detect(frame, 640, 480, 640, 210, 1);
  auto pixel = [&](int x, int y) {
    Uint32 value{};
    SDL_Rect rect{x, y, 1, 1};
    if (SDL_RenderReadPixels(ui.output(), &rect, SDL_PIXELFORMAT_ARGB8888,
                             &value, 4))
      throw std::runtime_error(SDL_GetError());
    return value & 0xffffff;
  };
  for (int i = 1; i <= 20; ++i) {
    t.update(p, 0.033, 600);
    ui.draw(t, p, false, 210, false);
    if (pixel(320, 226) != (i == 20 ? 0x30ebb4u : 0xffc64au))
      return 1;
  }
  if (pixel(10, 10) != 0x303030)
    return 2;
  ui.draw(t, p, true, 210, false);
  if (pixel(320, 226) != 0x303030)
    return 3;
  ui.draw(t, {}, false, 210);
  SDL_Event e{};
  e.type = SDL_KEYDOWN;
  e.key.keysym.sym = SDLK_SPACE;
  SDL_PushEvent(&e);
  int threshold = 210;
  if (!ui.events(t, threshold) || t.ready())
    return 4;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 5;
}
