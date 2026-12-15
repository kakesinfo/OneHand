#include "preview.hpp"
#include <iostream>

int main() try {
  Preview ui(1920, 1080, false);
  auto r = ui.output();
  auto pixel = [&](int x, int y) {
    Uint32 value{};
    SDL_Rect rect{x, y, 1, 1};
    if (SDL_RenderReadPixels(r, &rect, SDL_PIXELFORMAT_ARGB8888, &value, 4))
      throw std::runtime_error(SDL_GetError());
    return value & 0xffffff;
  };
  // YU12 avec remplissage des lignes et motif alterné à la résolution native.
  constexpr int stride = 1936;
  std::vector<unsigned char> data(1080 * stride, 60);
  for (int x = 0; x < 1920; x++)
    data[30 * stride + x] = (x % 2) ? 235 : 16;
  ui.upload(data, stride, 1);
  Tracker tracker(true);
  for (int i = 0; i < 20; ++i)
    tracker.update(Point{}, .04, 600);
  FaceBox box{{960, 540}, 480, 360};
  Gaze gaze;
  gaze.eyes = {{Point{840, 480}, Point{1080, 480}}};
  gaze.checking = true;
  auto draw = [&] {
    ui.draw(tracker, Point{}, false, 210, false, box, 600, &gaze);
  };
  std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> surface(
      nullptr, SDL_DestroyTexture);
  auto resize = [&](int w, int h) {
    SDL_SetRenderTarget(r, nullptr);
    surface.reset(SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_TARGET, w, h));
    if (!surface || SDL_SetRenderTarget(r, surface.get()))
      throw std::runtime_error(SDL_GetError());
    draw();
    int actualW = 0, actualH = 0;
    SDL_QueryTexture(surface.get(), nullptr, nullptr, &actualW, &actualH);
    std::cout << actualW << " x " << actualH << '\n';
    return w == actualW && h == actualH;
  };
  if (!resize(1920, 1164))
    return 1;
  if (pixel(100, 30) != 0x101010 || pixel(101, 30) != 0xebebeb)
    return 2;
  if (pixel(960, 540) != 0xffd750 || pixel(840, 480) != 0xff74ce ||
      pixel(720, 540) != 0x30ebb4 || pixel(960, 981) != 0xffc941)
    return 3;
  // La vidéo de 960 x 540 est centrée entre deux bandes de 90 pixels.
  if (!resize(960, 804))
    return 4;
  if (pixel(20, 89) != 0x0a1018 || pixel(20, 90) != 0x3c3c3c ||
      pixel(20, 629) != 0x3c3c3c || pixel(20, 630) != 0x0a1018)
    return 5;
  if (pixel(480, 360) != 0xffd750 || pixel(420, 330) != 0xff74ce ||
      pixel(360, 360) != 0x30ebb4 || pixel(480, 580) != 0xffc941)
    return 6;
  gaze.checking = false;
  for (auto p : Gaze::marks) {
    gaze.target = p;
    draw();
    for (auto other : Gaze::marks)
      if (other.x != p.x || other.y != p.y)
        if (pixel(int(1.5 * other.x), int(90 + 1.125 * other.y)) != 0xc2cdd8)
          return 10;
    if (pixel(int(1.5 * p.x) + 7, int(90 + 1.125 * p.y)) != 0xffc941)
      return 7;
  }
  gaze.target.reset();
  gaze.cursor = Point{160, 320};
  draw();
  if (pixel(247, 450) != 0x24f4b8)
    return 8;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 9;
}
