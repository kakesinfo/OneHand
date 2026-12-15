#include "cameras.hpp"
#include "eyes.hpp"
#include "face.hpp"
#include "output.hpp"
#include "preview.hpp"
#include "tracking.hpp"
#include <array>
#include <atomic>
#include <charconv>
#include <csignal>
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
  bool live = false, windowed = true, gazeMode = false;
  for (int i = 1; i < argc; ++i) {
    std::string_view a = argv[i];
    if (a == "--live")
      live = true;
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
    else if (a == "--threshold" && i + 1 < argc)
      threshold = number(argv[++i], 254);
    else if (a == "--speed" && i + 1 < argc)
      speed = number(argv[++i], 2000);
    else {
      std::cerr << "one-hand [--list | --watch] [--device /dev/video0 | --name "
                   "DroidCam] [--wait] [--threshold 1..254] "
                   "[--invert-x] [--invert-y] [--point] [--deadzone 1..15] "
                   "[--speed 1..2000] [--live | --gaze] "
                   "[--no-window]\n";
      return a == "--help" ? 0 : 1;
    }
  }
  if (gazeMode && (live || !face || !windowed))
    throw std::runtime_error(
        "--gaze exige une fenêtre et exclut --live et --point");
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
  }
  std::optional<Preview> preview;
  if (windowed)
    preview.emplace(f.width, f.height, live);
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
  if (live && !gazeMode)
    mouse.emplace();
  std::cerr
      << (live ? "SOURIS ACTIVE" : "Simulation") << " " << f.width << "x"
      << f.height
      << (gazeMode
              ? " — test regard, Espace pour commencer.\n"
              : " — restez immobile pour calibrer. Ctrl+C pour quitter.\n");
  Tracker tracker(face, zone);
  FaceBox box{};
  std::atomic<int> dx{}, dy{};
  std::optional<MotionOutput> output;
  if (face && !gazeMode)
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
  double last = now();
  bool stale = false;
  unsigned gazeFrames = 0, eyePairs = 0, heads = 0;
  while (!stopped) {
    if (preview && !preview->events(tracker, threshold, speed,
                                    gaze ? &*gaze : nullptr, now()))
      break;
    if (output && !tracker.ready())
      output->clear();
    pollfd poller{camera.fd, POLLIN, 0};
    int n = poll(&poller, 1, 150);
    if (stopped)
      break;
    check(n, "poll");
    if (!n) {
      if (output)
        output->clear();
      if (!stale)
        std::cerr << "Flux en attente ou figé, suivi suspendu\n";
      stale = true;
      tracker.reset();
      if (gaze) {
        gaze->update({}, now(), true);
        preview->draw(tracker, {}, true, threshold, true, {}, speed, &*gaze);
      } else if (preview)
        preview->draw(tracker, {}, true, threshold, true, {}, speed);
      continue;
    }
    if (!(poller.revents & POLLIN))
      throw std::runtime_error("Caméra déconnectée");
    auto b = buffer();
    if (ioctl(camera.fd, VIDIOC_DQBUF, &b) < 0) {
      if (errno == EAGAIN)
        continue;
      check(-1, "VIDIOC_DQBUF");
    }
    auto &map = buffers.at(b.index);
    std::optional<Point> point;
    std::optional<Eyes> observation;
    if (!(b.flags & V4L2_BUF_FLAG_ERROR) && b.bytesused <= map.size &&
        b.bytesused >= size_t(f.bytesperline) * f.height) {
      if (preview)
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
    bool expired = age < 0 || age > 0.15;
    if (expired && !stale)
      std::cerr
          << "Image trop ancienne ou horodatage invalide, suivi suspendu\n";
    stale = expired;
    if (stale)
      point.reset();
    if (gaze) {
      ++gazeFrames;
      heads += point.has_value();
      eyePairs += observation.has_value() && !stale;
      gaze->update(observation, t, stale);
      tracker.update(point, t - last, speed);
      last = t;
      preview->draw(tracker, point, stale, threshold, true, box, speed, &*gaze);
      continue;
    }
    bool active = tracker.ready();
    auto m = tracker.update(point, t - last, speed);
    last = t;
    if (output) {
      if (!active || !tracker.ready() || tracker.speedRatio() == 0)
        output->clear();
      else
        output->set(
            tracker.velocity(speed),
            sampled +
                std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>(.15 - age)));
      m = {dx.exchange(0), dy.exchange(0)};
    }
    if (active != tracker.ready())
      std::cerr << (active ? "Suivi perdu, recalibration" : "Calibré") << '\n';
    if (!live && !preview && !stale)
      std::cerr << (point ? (face ? "Visage " : "Point ") : "Absent ou ambigu ")
                << (point ? point->x : 0) << ' ' << (point ? point->y : 0)
                << " delta " << m.x << ' ' << m.y << '\n';
    if (!face && mouse && !stopped && m != Motion{})
      mouse->move(m);
    if (preview)
      preview->draw(tracker, point, stale, threshold, true, box, speed);
  }
  if (gaze)
    std::cerr << "Test regard : " << gazeFrames << " images, " << heads
              << " têtes détectées, " << eyePairs
              << " paires d’yeux exploitables.\n";
  output.reset();
  camera.ctl(VIDIOC_STREAMOFF, &fmt.type, "VIDIOC_STREAMOFF");
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
