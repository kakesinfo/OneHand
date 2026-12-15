#include "calibration.hpp"
#include "cameras.hpp"
#include "eyes.hpp"
#include "face.hpp"
#include "hybrid.hpp"
#include "output.hpp"
#include "preview.hpp"
#include "tracking.hpp"
#include <array>
#include <atomic>
#include <charconv>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <linux/uinput.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <string_view>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <system_error>
#include <unistd.h>
#include <utility>

static_assert(std::atomic<bool>::is_always_lock_free);
std::atomic<bool> stopped{false};
void stop(int) { stopped = 1; }
int check(int result, const char *op) {
  if (result < 0)
    throw std::system_error(errno, std::generic_category(), op);
  return result;
}
struct File {
  int fd;
  File(const char *path, int mode)
      : fd(check(open(path, mode | O_CLOEXEC | O_NONBLOCK), path)) {}
  ~File() { close(fd); }
  File(const File &) = delete;
  template <class T> void ctl(unsigned long cmd, T arg, const char *name) {
    check(ioctl(fd, cmd, arg), name);
  }
};
struct Mapping {
  unsigned char *data = nullptr;
  size_t size = 0;
  ~Mapping() {
    if (data)
      munmap(data, size);
  }
};
struct Mouse : File {
  Mouse() : File("/dev/uinput", O_WRONLY) {
    ctl(UI_SET_EVBIT, EV_KEY, "EV_KEY");
    ctl(UI_SET_KEYBIT, BTN_LEFT, "BTN_LEFT");
    ctl(UI_SET_EVBIT, EV_REL, "EV_REL");
    ctl(UI_SET_RELBIT, REL_X, "REL_X");
    ctl(UI_SET_RELBIT, REL_Y, "REL_Y");
    uinput_setup setup{
        .id = {BUS_VIRTUAL, 1, 1, 1}, .name = "One Hand", .ff_effects_max = 0};
    ctl(UI_DEV_SETUP, &setup, "UI_DEV_SETUP");
    ctl(UI_DEV_CREATE, 0, "UI_DEV_CREATE");
  }
  void move(Motion m) {
    input_event events[] = {{{}, EV_REL, REL_X, m.x},
                            {{}, EV_REL, REL_Y, m.y},
                            {{}, EV_SYN, SYN_REPORT, 0}};
    if (check(write(fd, events, sizeof events), "uinput") != sizeof events)
      throw std::runtime_error("Écriture incomplète");
  }
};
double now(clockid_t clock = CLOCK_MONOTONIC) {
  timespec t{};
  check(clock_gettime(clock, &t), "horloge");
  return t.tv_sec + t.tv_nsec * 1e-9;
}
int number(std::string_view s, int max) {
  int n;
  auto [end, error] = std::from_chars(s.begin(), s.end(), n);
  if (error != std::errc{} || end != s.end() || n < 1 || n > max)
    throw std::runtime_error("Valeur hors limites");
  return n;
}
int main(int argc, char **argv) try {
  std::string path = "/dev/video0", name;
  bool list = false, watch = false, wait = false;
  int threshold = 210, speed = 600, zone = 3;
  bool face = true, invertX = false, invertY = false;
  bool hybrid = false, live = false, windowed = true, gazeMode = false,
       explicitThreshold = false;
  for (int i = 1; i < argc; ++i) {
    std::string_view a = argv[i];
    if (a == "--live")
      live = true;
    else if (a == "--hybrid")
      hybrid = true;
    else if (a == "--gaze")
      gazeMode = true;
    else if (a == "--invert-x")
      invertX = true;
    else if (a == "--invert-y")
      invertY = true;
    else if (a == "--point")
      face = false;
    else if (a == "--deadzone" && i + 1 < argc)
      zone = number(argv[++i], 15);
    else if (a == "--no-window")
      windowed = false;
    else if (a == "--list")
      list = true;
    else if (a == "--watch")
      watch = true;
    else if (a == "--wait")
      wait = true;
    else if (a == "--name" && i + 1 < argc)
      name = argv[++i];
    else if (a == "--device" && i + 1 < argc)
      path = argv[++i];
    else if (a == "--threshold" && i + 1 < argc) {
      threshold = number(argv[++i], 254);
      explicitThreshold = true;
    } else if (a == "--speed" && i + 1 < argc)
      speed = number(argv[++i], 2000);
    else {
      std::cerr << "one-hand [--list | --watch] [--device /dev/video0 | --name "
                   "DroidCam] [--wait] [--threshold 1..254] "
                   "[--invert-x] [--invert-y] [--point] [--deadzone 1..15] "
                   "[--speed 1..2000] [--gaze | [--hybrid] [--live]] "
                   "[--no-window]\n";
      return a == "--help" ? 0 : 1;
    }
  }
  if (gazeMode && (live || !face || !windowed))
    throw std::runtime_error(
        "--gaze exige une fenêtre et exclut --live et --point");
  if (hybrid && (gazeMode || !face || !windowed))
    throw std::runtime_error(
        "--hybrid exige une fenêtre et exclut --gaze et --point");
  gazeMode |= hybrid;
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  if (list || watch) {
    std::vector<CameraInfo> previous;
    bool first = true;
    do {
      auto current = cameras();
      for (auto &c : current)
        c.accessible = access(c.path.c_str(), R_OK | W_OK) == 0;
      if (first || previous != current) {
        std::cout << "Périphériques V4L2 (" << current.size() << ")\n";
        for (auto &c : current)
          std::cout << c.path << "  " << c.name
                    << (c.accessible ? "" : " (inaccessible)") << '\n';
        std::cout.flush();
        previous = current;
        first = false;
      }
      if (watch)
        poll(nullptr, 0, 1000);
    } while (watch && !stopped);
    return 0;
  }
  if (!name.empty() || wait) {
    std::cerr << "Recherche de " << (name.empty() ? path : name) << "...\n";
    while (!stopped) {
      auto selected = name.empty() ? (std::filesystem::exists(path) ? path : "")
                                   : selectCamera(cameras(), name);
      if (!selected.empty() && (!wait || std::filesystem::exists(selected))) {
        path = selected;
        break;
      }
      if (!wait)
        throw std::runtime_error("Flux introuvable, essayer --list ou --wait");
      poll(nullptr, 0, 1000);
    }
    if (stopped)
      return 0;
  }
  std::cerr << path << '\n';
  File camera(path.c_str(), O_RDWR);
  v4l2_format fmt{};
  fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  auto &f = fmt.fmt.pix;
  v4l2_capability cap{};
  camera.ctl(VIDIOC_QUERYCAP, &cap, "VIDIOC_QUERYCAP");
  auto caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps
                                                        : cap.capabilities;
  // Respecter le format négocié par le producteur du périphérique virtuel.
  if (caps & V4L2_CAP_VIDEO_OUTPUT) {
    camera.ctl(VIDIOC_G_FMT, &fmt, "VIDIOC_G_FMT");
  } else {
    f.width = 640;
    f.height = 480;
    f.pixelformat = V4L2_PIX_FMT_YUYV;
    f.field = V4L2_FIELD_ANY;
    if (ioctl(camera.fd, VIDIOC_S_FMT, &fmt) < 0)
      camera.ctl(VIDIOC_G_FMT, &fmt, "VIDIOC_G_FMT");
  }
  unsigned pixelStep = f.pixelformat == V4L2_PIX_FMT_YUYV ? 2 : 1;
  if (pixelStep == 1 && f.pixelformat != V4L2_PIX_FMT_YUV420 &&
      f.pixelformat != V4L2_PIX_FMT_YVU420 &&
      f.pixelformat != V4L2_PIX_FMT_NV12 && f.pixelformat != V4L2_PIX_FMT_GREY)
    throw std::runtime_error("Format vidéo incompatible");
  if (!f.width || !f.height || f.width > 4096 || f.height > 2160 ||
      f.bytesperline < pixelStep * f.width || f.bytesperline > 32768)
    throw std::runtime_error("Dimensions incompatibles");
  auto device = path + "|" +
                std::string(reinterpret_cast<const char *>(cap.card),
                            strnlen(reinterpret_cast<const char *>(cap.card),
                                    sizeof cap.card)) +
                "|" + std::to_string(f.width) + "x" + std::to_string(f.height) +
                "|" + std::to_string(f.pixelformat) + "|" +
                std::to_string(invertX) + std::to_string(invertY);
  CalibrationStore store(device);
  auto profile = store.load();
  if (!explicitThreshold)
    threshold = profile.threshold;
  auto save = [&] {
    if (store.save(profile))
      std::cerr << "Calibration enregistrée.\n";
    else
      std::cerr << "Enregistrement impossible, calibration active en mémoire "
                   "uniquement.\n";
  };
  std::optional<FaceEstimator> estimator;
  if (face) {
    cv::setNumThreads(2);
    estimator.emplace();
  }
  std::optional<EyeDetector> detector;
  std::optional<Gaze> gaze;
  if (gazeMode) {
    detector.emplace();
    gaze.emplace();
    if (profile.gaze)
      gaze->restore(*profile.gaze);
    if (hybrid && (!profile.head || !gaze->ready()))
      throw std::runtime_error("Calibration incompatible ou absente. Lancez "
                               "--gaze et appuyez sur Espace.");
  }
  std::optional<Preview> preview;
  if (windowed)
    preview.emplace(f.width, f.height, live);
  if (hybrid)
    preview->hybrid = true;
  v4l2_requestbuffers req{};
  req.count = 4;
  req.type = fmt.type;
  req.memory = V4L2_MEMORY_MMAP;
  camera.ctl(VIDIOC_REQBUFS, &req, "VIDIOC_REQBUFS");
  std::array<Mapping, 4> buffers{};
  if (!req.count || req.count > buffers.size())
    throw std::runtime_error("Tampons incompatibles");
  auto buffer = [&] {
    v4l2_buffer b{};
    b.type = req.type;
    b.memory = req.memory;
    return b;
  };
  for (unsigned i = 0; i < req.count; ++i) {
    auto b = buffer();
    b.index = i;
    camera.ctl(VIDIOC_QUERYBUF, &b, "VIDIOC_QUERYBUF");
    auto ptr = mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED,
                    camera.fd, b.m.offset);
    if (ptr == MAP_FAILED)
      check(-1, "mmap");
    buffers[i].data = static_cast<unsigned char *>(ptr);
    buffers[i].size = b.length;
    camera.ctl(VIDIOC_QBUF, &b, "VIDIOC_QBUF");
  }
  camera.ctl(VIDIOC_STREAMON, &fmt.type, "VIDIOC_STREAMON");
  std::optional<Mouse> mouse;
  if (live && (!gazeMode || hybrid))
    mouse.emplace();
  std::cerr << (live ? "SOURIS ACTIVE" : "Simulation") << " " << f.width << "x"
            << f.height
            << (hybrid ? " — hybride, Espace pour suspendre dans la fenêtre.\n"
                : gazeMode ? (profile.gaze
                                  ? " — test regard, Espace pour recalibrer.\n"
                                  : " — test regard, Espace pour commencer.\n")
                           : " — restez au centre. Ctrl+C pour quitter.\n");
  Tracker tracker(face, zone);
  if (face && profile.head)
    tracker.restore(*profile.head);
  if (!face && profile.marker && threshold == profile.threshold &&
      profile.marker->x < f.width && profile.marker->y < f.height)
    tracker.restore(*profile.marker);
  FaceBox box{};
  std::atomic<int> dx{}, dy{};
  std::optional<MotionOutput> output;
  auto startOutput = [&](auto &output) {
    output.emplace([&](Motion step) {
      if (stopped)
        return;
      if (mouse)
        mouse->move(step);
      else {
        dx += step.x;
        dy += step.y;
      }
    });
  };
  if (face && !gazeMode)
    startOutput(output);
  struct Sample {
    std::vector<unsigned char> pixels;
    std::optional<Point> point;
    std::optional<Eyes> eyes;
    FaceBox box;
    bool retry = false;
    double time{}, age{}, processing{};
    std::chrono::steady_clock::time_point sampled;
  };
  auto captureFrame = [&]() -> std::optional<Sample> {
    pollfd poller{camera.fd, POLLIN, 0};
    int n = poll(&poller, 1, 150);
    if (stopped)
      return {};
    check(n, "poll");
    if (!n)
      return {};
    if (!(poller.revents & POLLIN))
      throw std::runtime_error("Caméra déconnectée");
    auto b = buffer();
    if (ioctl(camera.fd, VIDIOC_DQBUF, &b) < 0) {
      if (errno == EAGAIN) {
        Sample retry;
        retry.retry = true;
        return retry;
      }
      check(-1, "VIDIOC_DQBUF");
    }
    auto &map = buffers.at(b.index);
    double started = gazeMode ? now() : 0;
    Sample result;
    auto &point = result.point;
    auto &observation = result.eyes;
    auto &box = result.box;
    if (!(b.flags & V4L2_BUF_FLAG_ERROR) && b.bytesused <= map.size &&
        b.bytesused >= size_t(f.bytesperline) * f.height) {
      if (gazeMode)
        result.pixels.assign(map.data,
                             map.data + size_t(f.bytesperline) * f.height);
      else if (preview)
        preview->upload({map.data, b.bytesused}, f.bytesperline, pixelStep);
      if (face)
        point = estimator->run(map.data, f.width, f.height, f.bytesperline,
                               pixelStep, box);
      else
        point = detect({map.data, b.bytesused}, f.width, f.height,
                       f.bytesperline, threshold, pixelStep);
    }
    if (detector && point)
      observation = detector->run(map.data, f.width, f.height, f.bytesperline,
                                  pixelStep, box, *point);
    if (face && point) {
      if (invertX)
        point->x *= -1;
      if (invertY)
        point->y *= -1;
    }
    const auto capture = b;
    camera.ctl(VIDIOC_QBUF, &b, "VIDIOC_QBUF");
    auto sampled = std::chrono::steady_clock::now();
    double t = now();
    double age =
        t - (capture.timestamp.tv_sec + capture.timestamp.tv_usec * 1e-6);
    if (age < 0 || age > 0.15)
      age = now(CLOCK_REALTIME) -
            (capture.timestamp.tv_sec + capture.timestamp.tv_usec * 1e-6);
    result.time = t;
    if (gazeMode)
      result.processing = t - started;
    result.age = age;
    result.sampled = sampled;
    return result;
  };
  double last = now();
  bool stale = false;
  if (gaze) {
    // SDL et OpenGL restent sur le fil principal. Une seule image en attente.
    std::mutex guard;
    std::optional<Sample> pending;
    std::exception_ptr failure;
    std::jthread reader([&](std::stop_token token) {
      try {
        while (!token.stop_requested() && !stopped) {
          auto sample = captureFrame();
          if (!sample || sample->retry)
            continue;
          std::lock_guard lock(guard);
          pending = std::move(sample);
        }
      } catch (...) {
        std::lock_guard lock(guard);
        failure = std::current_exception();
      }
    });
    std::optional<MotionOutput> hybridOutput;
    if (hybrid)
      startOutput(hybridOutput);
    Hybrid control;
    unsigned gazeFrames = 0, heads = 0, eyePairs = 0, renders = 0;
    std::optional<Point> point;
    double expires = last;
    double startTime = now(), processing = 0;
    unsigned fresh = 0;
    using Clock = std::chrono::steady_clock;
    auto next = Clock::now();
    while (!stopped &&
           preview->events(tracker, threshold, speed, &*gaze, now())) {
      if (hybrid && preview->paused) {
        hybridOutput->clear();
        control.reset("Pause");
        preview->command = "Pause";
      }
      std::optional<Sample> frame;
      {
        std::lock_guard lock(guard);
        if (failure)
          std::rethrow_exception(failure);
        frame = std::exchange(pending, std::nullopt);
      }
      double t = now();
      if (frame) {
        ++gazeFrames;
        processing += frame->processing;
        if (!frame->pixels.empty())
          preview->upload(frame->pixels, f.bytesperline, pixelStep);
        expires = frame->age < 0 ? 0 : frame->time + .15 - frame->age;
        if (t < expires) {
          ++fresh;
          stale = false;
          point = frame->point;
          box = frame->box;
          heads += point.has_value();
          eyePairs += frame->eyes.has_value();
          gaze->update(frame->eyes, frame->time);
          tracker.update(point, frame->time - last, speed);
          last = frame->time;
          if (hybrid && !preview->paused) {
            auto v = control.update(tracker, speed, gaze->raw, gaze->filtered(),
                                    frame->time);
            preview->command = control.label;
            if (v.x == 0 && v.y == 0)
              hybridOutput->clear();
            else {
              double deadline =
                  control.until ? std::min(expires, control.until) : expires;
              hybridOutput->set(v,
                                frame->sampled +
                                    std::chrono::duration_cast<Clock::duration>(
                                        std::chrono::duration<double>(
                                            deadline - frame->time)));
              preview->command += " " + std::to_string(std::lround(v.x)) + "/" +
                                  std::to_string(std::lround(v.y)) + " u/s";
            }
          }
          if (!hybrid && gaze->completed && tracker.ready()) {
            profile.head = tracker.origin();
            profile.gaze = gaze->calibration();
            tracker.accept();
            gaze->completed = false;
            std::cerr << "Dispersion de calibration en pixels logiques (pas "
                         "une validation indépendante)\n";
            for (size_t i = 0; i < Grid::marks.size(); ++i) {
              auto r = gaze->dispersion()[i];
              std::cerr << "Cible " << i + 1 << " (" << Grid::marks[i].x << ", "
                        << Grid::marks[i].y << ") : " << r.accepted
                        << "/20, écart type X " << r.rmsX << ", Y " << r.rmsY
                        << '\n';
            }
            auto &report = gaze->report();
            std::cerr << "Passe 2 : biais médian X/Y et distance moyenne en "
                         "pixels logiques, avant lissage\n";
            for (size_t i = 0; i < report.targets.size(); ++i) {
              auto &r = report.targets[i];
              std::cerr << "Cible " << i + 1 << " (" << r.accepted
                        << "/20) : X " << r.bias.x << ", Y " << r.bias.y
                        << ", avant " << r.before << ", validation croisée "
                        << r.heldOut << '\n';
            }
            std::cerr << "Erreur moyenne avant : " << report.before
                      << " px, validation croisée : " << report.heldOut
                      << " px. "
                      << (report.applied ? "Correction retenue."
                                         : "Modèle initial conservé.")
                      << '\n';
            save();
          }
        }
      }
      if (t >= expires) {
        point.reset();
        stale = true;
        tracker.suspend();
        gaze->update({}, t, true);
        if (hybrid) {
          hybridOutput->clear();
          control.reset();
          preview->command = "Flux perdu";
        }
      }
      gaze->animate(t);
      preview->draw(tracker, point, stale, threshold, true, box, speed, &*gaze);
      ++renders;
      next += std::chrono::microseconds(8333);
      if (next < Clock::now())
        next = Clock::now();
      std::this_thread::sleep_until(next);
    }
    std::cerr << "Test regard : " << gazeFrames << " images, " << heads
              << " têtes, " << eyePairs << " paires d’yeux, " << renders
              << " rendus, " << fresh << " images récentes.\n";
    double duration = now() - startTime;
    if (gazeFrames && duration > 0)
      std::cerr << "Traitement moyen hors rendu : "
                << 1000 * processing / gazeFrames << " ms, "
                << gazeFrames / duration << " images/s, " << renders / duration
                << " rendus/s.\n";
  } else {
    while (!stopped) {
      if (preview && !preview->events(tracker, threshold, speed))
        break;
      if (output && !tracker.ready())
        output->clear();
      auto frame = captureFrame();
      if (stopped)
        break;
      if (!frame) {
        if (output)
          output->clear();
        if (!stale)
          std::cerr << "Flux en attente ou figé, suivi suspendu\n";
        stale = true;
        tracker.suspend();
        if (preview)
          preview->draw(tracker, {}, true, threshold, true, {}, speed);
        continue;
      }
      if (frame->retry)
        continue;
      auto point = frame->point;
      box = frame->box;
      double age = frame->age, t = frame->time;
      auto sampled = frame->sampled;
      bool expired = age < 0 || age > 0.15;
      if (expired && !stale)
        std::cerr
            << "Image trop ancienne ou horodatage invalide, suivi suspendu\n";
      stale = expired;
      if (stale)
        point.reset();
      bool active = tracker.ready();
      auto m = tracker.update(point, t - last, speed);
      last = t;
      if (tracker.newlyCalibrated()) {
        tracker.accept();
        if (face)
          profile.head = tracker.origin();
        else {
          profile.marker = tracker.origin();
          profile.threshold = threshold;
        }
        save();
      }
      if (output) {
        if (!active || !tracker.ready() || tracker.speedRatio() == 0)
          output->clear();
        else
          output->set(tracker.velocity(speed),
                      sampled + std::chrono::duration_cast<
                                    std::chrono::steady_clock::duration>(
                                    std::chrono::duration<double>(.15 - age)));
        m = {dx.exchange(0), dy.exchange(0)};
      }
      if (active != tracker.ready())
        std::cerr << (active ? "Suivi perdu, recalibration" : "Calibré")
                  << '\n';
      if (!live && !preview && !stale)
        std::cerr << (point ? (face ? "Visage " : "Point ")
                            : "Absent ou ambigu ")
                  << (point ? point->x : 0) << ' ' << (point ? point->y : 0)
                  << " delta " << m.x << ' ' << m.y << '\n';
      if (!face && mouse && !stopped && m != Motion{})
        mouse->move(m);
      if (preview)
        preview->draw(tracker, point, stale, threshold, true, box, speed);
    }
  }
  output.reset();
  camera.ctl(VIDIOC_STREAMOFF, &fmt.type, "VIDIOC_STREAMOFF");
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
