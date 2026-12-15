#include "calibration.hpp"
#include "gaze.hpp"
#include <fstream>
#include <sys/wait.h>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      std::cerr << "Échec ligne " << __LINE__ << '\n';                         \
      return 1;                                                                \
    }                                                                          \
  } while (false)
namespace fs = std::filesystem;
int main(int argc, char **argv) {
  if (argc == 1) {
    // Exécutable de test isolé : ne jamais ouvrir la calibration de
    // l'utilisateur.
    char pattern[] = "/tmp/one-hand-profiles-XXXXXX";
    CHECK(mkdtemp(pattern));
    fs::path dir(pattern);
    fs::create_directory(dir / "bin");
    fs::copy_file("/proc/self/exe", dir / "bin/test");
    fs::create_symlink(dir / "bin/test", dir / "link");
    for (auto action : {"save", "reload"}) {
      pid_t pid = fork();
      CHECK(pid >= 0);
      if (!pid) {
        if (chdir(dir.c_str()))
          _exit(2);
        execl("./link", "./link", action, nullptr);
        _exit(3);
      }
      int status = 0;
      CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
            WEXITSTATUS(status) == 0);
      CHECK(!fs::exists(dir / "one-hand.calibration"));
    }
    fs::remove_all(dir);
    return 0;
  }
  auto file = CalibrationStore::besideExecutable();
  CHECK(file == fs::current_path() / "bin/one-hand.calibration");
  CalibrationStore store("camera-hd");
  auto data = store.load();
  if (std::string(argv[1]) == "save") {
    CHECK(!data.head && !data.gaze);
    Gaze g;
    g.begin(0);
    double t = 0;
    for (auto p : Grid::marks) {
      Eyes eye;
      eye.pose = {1, 2};
      double x = (p.x - 320) / 268, y = (p.y - 240) / 196;
      eye.contrast[0] = x * .5;
      eye.contrast[1] = y * .5;
      // Seuls les coins alimentent les deux coefficients suivants.
      eye.contrast[2] = x * std::abs(y) * .3;
      eye.contrast[3] = y * std::abs(x) * .3;
      g.update(eye, t + .5);
      CHECK(g.target && g.target->x == p.x);
      t += 1;
      for (int i = 0; i < Grid::samples; ++i)
        g.update(eye, t += .04);
    }
    CHECK(g.secondPass() && !g.completed && !g.ready());
    for (auto p : Grid::marks) {
      Eyes eye;
      eye.pose = {1, 2};
      double x = (p.x - 320 + 18) / 268, y = (p.y - 240 - 12) / 196;
      eye.contrast[0] = x * .5;
      eye.contrast[1] = y * .5;
      eye.contrast[2] = x * .2;
      eye.contrast[3] = y * .2;
      t += 1;
      for (int i = 0; i < Grid::samples; ++i)
        g.update(eye, t += .04);
    }
    CHECK(g.ready() && g.completed && g.report().applied);
    CHECK(std::abs(g.calibration().horizontal[2] - .2) < 1e-8);
    CHECK(std::abs(g.calibration().vertical[3] - .2) < 1e-8);
    data.head = Point{1, 2};
    data.marker = Point{111, 123};
    data.threshold = 189;
    data.gaze = g.calibration();
    CHECK(store.save(data));
    struct stat st{};
    CHECK(!stat(file.c_str(), &st) && (st.st_mode & 0777) == 0600);
    t = 50;
    g.begin(t);
    for (auto p : Grid::marks) {
      Eyes sample;
      sample.contrast[0] = (p.x - 320) / 268;
      sample.contrast[1] = (p.y - 240) / 196;
      t += 3;
      for (int i = 0; i < 20; ++i)
        g.update(sample, t += .04);
    }
    CHECK(g.secondPass());
    g.update(Eyes{}, t + 2);
    CHECK(!g.ready() && !g.completed);
    CalibrationStore other("camera-sd");
    CHECK(!other.load().head);
    Calibration sd;
    sd.head = Point{9, 9};
    CHECK(other.save(sd));
    return 0;
  }
  CHECK(data.head && data.head->x == 1 && data.marker &&
        data.marker->y == 123 && data.threshold == 189 && data.gaze);
  Gaze g;
  CHECK(g.restore(*data.gaze) && g.ready() && !g.cursor);
  Eyes eye;
  eye.pose = {1, 2};
  eye.contrast[0] = .5 * 18 / 268;
  eye.contrast[1] = -.5 * 12 / 196;
  eye.contrast[2] = .2 * 18 / 268;
  eye.contrast[3] = -.2 * 12 / 196;
  g.update(eye, 1);
  g.animate(1);
  CHECK(g.cursor && std::abs(g.cursor->x - 320) < .01 &&
        std::abs(g.cursor->y - 240) < .01);
  Tracker tracker(true);
  tracker.restore(*data.head);
  CHECK(!tracker.ready() && tracker.speedRatio() == 0);
  for (int i = 0; i < 30; ++i)
    CHECK(tracker.update(Point{15, 4}, .04, 600) == Motion{} &&
          !tracker.ready());
  for (int i = 0; i < 20; ++i)
    CHECK(tracker.update(*data.head, .04, 600) == Motion{});
  CHECK(tracker.ready() && tracker.origin().x == 1 &&
        tracker.update(Point{-10, 2}, .04, 600).x > 0);
  CHECK(tracker.update({}, .04, 600) == Motion{} && !tracker.ready() &&
        tracker.waiting());
  CHECK(!CalibrationStore("incompatible").load().head);
  auto bad = data;
  bad.gaze->horizontal = {};
  CHECK(!store.save(bad));
  CHECK(CalibrationStore("camera-hd").load().gaze);
  CHECK(
      !CalibrationStore("camera-hd", "/proc/one-hand-not-writable").save(data));
  std::ofstream(file, std::ios::app) << "corruption";
  CalibrationStore damaged("camera-hd");
  CHECK(!damaged.load().head && !damaged.save(data));
}
