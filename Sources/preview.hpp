#include "gaze.hpp"
#pragma once
#include "tracking.hpp"
#include <SDL.h>
#include <cairo.h>
#include <memory>
#include <stdexcept>
#include <string>

class Preview {
  template <typename T, auto destroy>
  using Handle = std::unique_ptr<T, decltype(destroy)>;
  Handle<SDL_Window, SDL_DestroyWindow> window{nullptr, SDL_DestroyWindow};
  Handle<SDL_Renderer, SDL_DestroyRenderer> renderer{nullptr,
                                                     SDL_DestroyRenderer};
  Handle<SDL_Texture, SDL_DestroyTexture> video{nullptr, SDL_DestroyTexture},
      bar{nullptr, SDL_DestroyTexture};
  Handle<cairo_surface_t, cairo_surface_destroy> surface{nullptr,
                                                         cairo_surface_destroy};
  Handle<cairo_t, cairo_destroy> ctx{nullptr, cairo_destroy};
  int width, height;
  SDL_Rect view;
  bool live, hasFrame = false;
  static void require(bool ok) {
    if (!ok)
      throw std::runtime_error(
          std::string("Aperçu OpenGL (essayer --no-window) : ") +
          SDL_GetError());
  }
  void text(int x, int y, int size, const std::string &value) {
    auto c = ctx.get();
    cairo_set_font_size(c, size);
    cairo_move_to(c, x, y);
    cairo_show_text(c, value.c_str());
  }

public:
  Preview(int w, int h, bool active) : width(w), height(h), live(active) {
    require(SDL_Init(SDL_INIT_VIDEO) == 0);
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengl",
                            SDL_HINT_OVERRIDE);
    window.reset(SDL_CreateWindow("One Hand", SDL_WINDOWPOS_CENTERED,
                                  SDL_WINDOWPOS_CENTERED, 640, 564,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE));
    require(bool(window));
    renderer.reset(
        SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_ACCELERATED));
    require(bool(renderer));
    SDL_RendererInfo info{};
    require(SDL_GetRendererInfo(renderer.get(), &info) == 0 &&
            std::string(info.name) == "opengl");
    require(SDL_RenderSetLogicalSize(renderer.get(), 640, 564) == 0);
    auto scale = std::min(640. / w, 480. / h);
    int vw = std::round(w * scale), vh = std::round(h * scale);
    view = {(640 - vw) / 2, (480 - vh) / 2, vw, vh};
    video.reset(SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_STREAMING, w, h));
    bar.reset(SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ARGB8888,
                                SDL_TEXTUREACCESS_STREAMING, 640, 84));
    require(video && bar);
    surface.reset(cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 84));
    ctx.reset(cairo_create(surface.get()));
    cairo_select_font_face(ctx.get(), "sans", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_BOLD);
  }
  bool events(Tracker &tracker, int &threshold, int &speed,
              Gaze *gaze = nullptr, double time = 0) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT)
        return false;
      if (e.type == SDL_KEYDOWN) {
        if (gaze) {
          if (e.key.keysym.sym == SDLK_ESCAPE)
            return false;
          if (e.key.keysym.sym == SDLK_SPACE && !e.key.repeat) {
            tracker.reset();
            gaze->begin(time);
          }
          if (e.key.keysym.sym == SDLK_b && !e.key.repeat)
            gaze->checkBottom(time);
          continue;
        }
        switch (e.key.keysym.sym) {
        case SDLK_ESCAPE:
          return false;
        case SDLK_SPACE:
          tracker.reset();
          break;
        case SDLK_LEFT:
          tracker.deadzone = std::max(1, tracker.deadzone - 1);
          break;
        case SDLK_RIGHT:
          tracker.deadzone = std::min(15, tracker.deadzone + 1);
          break;
        case SDLK_UP:
          if (tracker.face()) {
            speed = std::min(2000, speed + 50);
            break;
          }
          threshold = std::min(254, threshold + 2);
          tracker.reset();
          break;
        case SDLK_DOWN:
          if (tracker.face()) {
            speed = std::max(1, speed - 50);
            break;
          }
          threshold = std::max(1, threshold - 2);
          tracker.reset();
          break;
        }
      }
    }
    return true;
  }
  // Copier la luminance avant de restituer le tampon au pilote.
  void upload(std::span<const unsigned char> frame, int stride, int step) {
    if (frame.size() < size_t(stride) * height)
      return;
    void *data;
    int pitch;
    require(SDL_LockTexture(video.get(), nullptr, &data, &pitch) == 0);
    for (int y = 0; y < height; ++y) {
      auto row = reinterpret_cast<Uint32 *>(static_cast<unsigned char *>(data) +
                                            y * pitch);
      for (int x = 0; x < width; ++x)
        row[x] = 0xff000000u + 0x10101u * frame[y * stride + x * step];
    }
    SDL_UnlockTexture(video.get());
    hasFrame = true;
  }
  void draw(const Tracker &tracker, std::optional<Point> point, bool stale,
            int threshold, bool present = true, FaceBox box = {},
            int speed = 600, const Gaze *gaze = nullptr) {
    auto r = renderer.get();
    SDL_SetRenderDrawColor(r, 10, 16, 24, 255);
    SDL_RenderClear(r);
    if (hasFrame)
      require(SDL_RenderCopy(r, video.get(), nullptr, &view) == 0);
    auto c = ctx.get();
    cairo_set_source_rgb(c, .055, .09, .14);
    cairo_paint(c);
    cairo_set_source_rgb(c, .9, .94, 1);
    if (!gaze) {
      text(16, 30, 17, live ? "SOURIS ACTIVE" : "SIMULATION");
      if (tracker.face())
        text(16, 66, 14,
             "↑ ↓ Vitesse " + std::to_string(speed) + "     ← → Zone " +
                 std::to_string(tracker.deadzone) +
                 "°     Espace Recentrer     Échap Quitter");
      else
        text(16, 66, 14,
             "↑ ↓   Seuil " + std::to_string(threshold) +
                 "          Espace   Recentrer          Échap   Quitter");
    }
    std::string label;
    SDL_Color color{255, 119, 107, 255};
    if (stale)
      label =
          hasFrame ? "Flux figé ou image trop ancienne" : "En attente du flux";
    else if (!point || !tracker.progress())
      label = tracker.face() ? "Visage perdu · regarder la caméra"
                             : "Suivi perdu · point absent ou ambigu";
    else {
      if (tracker.ready()) {
        label = "Point suivi";
        if (tracker.face()) {
          auto d = tracker.offset();
          auto ratio = tracker.speedRatio();
          label = (ratio == 0
                       ? std::string("Neutre")
                       : "Rotation " +
                             std::to_string(std::lround(100 * ratio)) + " %") +
                  "   H " + std::to_string(std::lround(d.x)) + "°   V " +
                  std::to_string(std::lround(d.y)) + "°";
        }
        color = {48, 235, 180, 255};
      } else {
        label = "Calibration   " + std::to_string(tracker.progress()) + " / 20";
        color = {255, 198, 74, 255};
      }
      auto pos = [&](Point p) {
        return SDL_Point{view.x + int((p.x + .5) * view.w / width),
                         view.y + int((p.y + .5) * view.h / height)};
      };
      if (tracker.face()) {
        auto [x, y] = pos(box.center);
        int w = std::lround(box.width * view.w / width),
            h = std::lround(box.height * view.h / height);
        SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
        for (int i = 0; i < 2; ++i) {
          SDL_Rect rect{x - w / 2 + i, y - h / 2 + i, w - i * 2, h - i * 2};
          SDL_RenderDrawRect(r, &rect);
        }
        if (tracker.ready()) {
          auto d = tracker.offset();
          int zone = tracker.deadzone * 3;

          SDL_SetRenderDrawColor(r, 70, 185, 255, 255);
          for (int i = -zone; i <= zone; ++i) {
            int j = std::lround(std::sqrt(zone * zone - i * i));
            for (int sign : {-1, 1}) {
              SDL_RenderDrawPoint(r, x + i, y + sign * j);
              SDL_RenderDrawPoint(r, x + sign * j, y + i);
            }
          }
          SDL_SetRenderDrawColor(r, 255, 215, 80, 255);
          int u = x + std::lround(3 * d.x), v = y + std::lround(3 * d.y);
          SDL_RenderDrawLine(r, x, y, u, v);
          if (gaze) {
            SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
            SDL_RenderDrawLine(r, x - 4, y, x + 4, y);
            SDL_RenderDrawLine(r, x, y - 4, x, y + 4);
            SDL_SetRenderDrawColor(r, 255, 215, 80, 255);
          }
          SDL_Rect tip{u - 3, v - 3, 7, 7};
          SDL_RenderFillRect(r, &tip);
        }
      } else {
        if (tracker.ready()) {
          auto [x, y] = pos(tracker.origin());
          SDL_SetRenderDrawColor(r, 60, 185, 255, 255);
          SDL_RenderDrawLine(r, x - 8, y, x + 8, y);
          SDL_RenderDrawLine(r, x, y - 8, x, y + 8);
        }
        auto [x, y] = pos(*point);
        for (int i = 0; i < 3; ++i) {
          SDL_Rect rect{x - 14 + i, y - 14 + i, 29 - 2 * i, 29 - 2 * i};
          SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
          SDL_RenderDrawRect(r, &rect);
        }
      }
    }
    if (gaze) {
      drawGaze(*gaze, label, color);
    } else {
      cairo_set_source_rgb(c, color.r / 255., color.g / 255., color.b / 255.);
      text(202, 30, 18, label);
    }
    finishBar(present);
  }
  void drawGaze(const Gaze &gaze, const std::string &label, SDL_Color color) {
    auto r = renderer.get();
    auto dot = [&](Point p, int radius, SDL_Color color) {
      SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
      for (int y = -radius; y <= radius; y++) {
        int dx = std::sqrt(radius * radius - y * y);
        SDL_RenderDrawLine(r, int(p.x) - dx, int(p.y) + y, int(p.x) + dx,
                           int(p.y) + y);
      }
    };
    if (gaze.eyes) {
      for (auto eye : {gaze.eyes->first, gaze.eyes->second})
        dot({view.x + eye.x * view.w / width, view.y + eye.y * view.h / height},
            3, {255, 116, 206, 255});
    }
    if (gaze.target || gaze.cursor) {
      Point p = gaze.target ? *gaze.target : *gaze.cursor;
      dot(p, 12, {10, 16, 24, 255});
      dot(p, 10,
          gaze.target ? SDL_Color{255, 201, 65, 255}
                      : SDL_Color{36, 244, 184, 255});
      dot(p, 4, {10, 16, 24, 255});
    }
    if (gaze.checking) {
      int x = Gaze::marks.back().x, y = Gaze::marks.back().y;
      SDL_SetRenderDrawColor(r, 255, 201, 65, 255);
      SDL_RenderDrawLine(r, x - 16, y, x + 16, y);
      SDL_RenderDrawLine(r, x, y - 16, x, y + 16);
    }
    auto c = ctx.get();
    cairo_set_source_rgb(c, color.r / 255., color.g / 255., color.b / 255.);
    text(16, 22, 15, "Tête    " + label);
    cairo_set_source_rgb(c, .9, .94, 1);
    text(493, 22, 14, "Souris coupée");
    if (gaze.cursor)
      cairo_set_source_rgb(c, .2, .9, .7);
    else if (!gaze.eyes)
      cairo_set_source_rgb(c, 1, .48, .42);
    else
      cairo_set_source_rgb(c, 1, .8, .3);
    text(16, 47, 15, "Yeux    " + gaze.status);
    cairo_set_source_rgb(c, .84, .88, .95);
    text(16, 72, 14,
         "Espace   Recalibrer          B   Tester le bas          Échap   "
         "Quitter");
  }
  void finishBar(bool present) {
    auto r = renderer.get();
    cairo_surface_flush(surface.get());
    require(SDL_UpdateTexture(
                bar.get(), nullptr, cairo_image_surface_get_data(surface.get()),
                cairo_image_surface_get_stride(surface.get())) == 0);
    SDL_Rect dest{0, 480, 640, 84};
    require(SDL_RenderCopy(r, bar.get(), nullptr, &dest) == 0);
    if (present)
      SDL_RenderPresent(r);
  }
  SDL_Renderer *output() const { return renderer.get(); }
};
