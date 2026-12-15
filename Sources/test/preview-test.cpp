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
  int threshold = 210, speed = 600;
  if (!ui.events(t, threshold, speed) || t.ready())
    return 4;
  Tracker face(true);
  for (int i = 0; i < 20; ++i)
    face.update(Point{}, .033, 600);
  FaceBox box{{320, 240}, 120, 160};
  ui.draw(face, Point{}, false, 210, false, box, speed);
  if (pixel(260, 240) != 0x30ebb4 || pixel(320, 240) != 0xffd750 ||
      pixel(311, 240) != 0x46b9ff)
    return 6;
  e.key.keysym.sym = SDLK_UP;
  SDL_PushEvent(&e);
  e.key.keysym.sym = SDLK_RIGHT;
  SDL_PushEvent(&e);
  if (!ui.events(face, threshold, speed) || speed != 650 || face.deadzone != 4)
    return 7;
  ui.draw(face, {}, false, 210, false, box, speed);
  if (pixel(260, 240) != 0x303030)
    return 8;
  Gaze gaze;
  e.key.keysym.sym = SDLK_SPACE;
  SDL_PushEvent(&e);
  if (!ui.events(face, threshold, speed, &gaze, 1) || !gaze.target)
    return 9;
  ui.draw(face, Point{}, false, 210, false, box, speed, &gaze);
  if (pixel(327, 240) != 0xffc941)
    return 10;
  gaze.target.reset();
  gaze.cursor = Point{100, 100};
  gaze.eyes = {{Point{290, 215}, Point{350, 215}}};
  for (int i = 0; i < 20; ++i)
    face.update(Point{}, .033, speed);
  Point turned{-10, 5};
  face.update(turned, .033, speed);
  gaze.checking = true;
  ui.draw(face, turned, false, 210, false, box, speed, &gaze);
  if (pixel(107, 100) != 0x24f4b8 || pixel(290, 215) != 0xff74ce ||
      pixel(350, 215) != 0xff74ce || pixel(260, 240) != 0x30ebb4 ||
      pixel(320, 240) != 0xffffff || pixel(308, 240) != 0x46b9ff ||
      pixel(350, 255) != 0xffd750 || pixel(320, 436) != 0xffc941)
    return 11;
  gaze.update({}, 2);
  ui.draw(face, turned, false, 210, false, box, speed, &gaze);
  if (pixel(107, 100) == 0x24f4b8 || pixel(290, 215) == 0xff74ce ||
      pixel(350, 255) != 0xffd750)
    return 12;
  gaze.update({}, 3, true);
  ui.draw(face, {}, true, 210, false, box, speed, &gaze);
  if (pixel(260, 240) == 0x30ebb4)
    return 13;
  // Mesurer le centre réellement dessiné sur une ligne du fond synthétique.
  GazeMotion motion;
  GazeFilter filter;
  gaze = Gaze{};
  Point destination{100, 100};
  int lastX = 100, peak = 0, steps = 0;
  for (int i = 0; i < 48; ++i) {
    double t = i / 120.;
    if (i % 5 == 0)
      destination = filter.update({i < 5 ? 100. : 540., 100}, t);
    gaze.cursor = motion.draw(destination, t);
    ui.draw(face, turned, false, 210, false, box, speed, &gaze);
    SDL_Rect line{0, 100, 640, 1};
    std::array<Uint32, 640> pixels{};
    if (SDL_RenderReadPixels(ui.output(), &line, SDL_PIXELFORMAT_ARGB8888,
                             pixels.data(), sizeof(pixels)))
      return 14;
    int sum = 0, n = 0;
    for (int x = 0; x < 640; ++x)
      if ((pixels[x] & 0xffffff) == 0x24f4b8) {
        sum += x;
        ++n;
      }
    if (!n)
      return 15;
    int center = sum / n;
    if (center < lastX || center > 540)
      return 16;
    peak = std::max(peak, center - lastX);
    steps += center != lastX;
    lastX = center;
  }
  std::cout << "OpenGL : " << steps << " déplacements, pas maximal " << peak
            << " px\n";
  if (peak > 30 || steps < 16 || lastX < 538)
    return 17;
  ui.hybrid = true;
  e.key.keysym.sym = SDLK_SPACE;
  SDL_PushEvent(&e);
  if (!ui.events(face, threshold, speed, &gaze, 4) || !ui.paused || face.ready())
    return 19;
  ui.draw(face, turned, false, 210, false, box, speed, &gaze);
  SDL_PushEvent(&e);
  if (!ui.events(face, threshold, speed, &gaze, 4) || ui.paused)
    return 20;
  e.key.keysym.sym = SDLK_ESCAPE;
  SDL_PushEvent(&e);
  if (ui.events(face, threshold, speed, &gaze, 4))
    return 18;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 5;
}
