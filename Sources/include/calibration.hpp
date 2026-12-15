#pragma once
#include "grid.hpp"
#include <fcntl.h>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

struct Calibration {
  std::optional<Point> head, marker;
  int threshold = 210;
  std::optional<GazeModel> gaze;
};

// Un profil par caméra, format et inversion. Le fichier ne contient ni images
// ni observations individuelles, uniquement les paramètres nécessaires.
class CalibrationStore {
  std::filesystem::path file;
  std::string key;
  std::map<std::string, std::string> records;
  bool writable = true;
  static uint64_t checksum(std::string_view bytes) {
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : bytes)
      hash = (hash ^ c) * 1099511628211ULL;
    return hash;
  }
  static std::string encode(const Calibration &p) {
    std::ostringstream s;
    s << std::setprecision(17) << p.threshold;
    auto point = [&](Point a) { s << ' ' << a.x << ' ' << a.y; };
    for (auto center : {p.head, p.marker}) {
      s << ' ' << bool(center);
      if (center)
        point(*center);
    }
    s << ' ' << bool(p.gaze);
    if (p.gaze) {
      point(p.gaze->reference);
      point(p.gaze->bias);
      for (auto &axis : {&p.gaze->horizontal, &p.gaze->vertical})
        for (double v : *axis)
          s << ' ' << v;
    }
    return s.str();
  }
  static std::optional<Calibration> decode(const std::string &data) {
    Calibration p;
    std::istringstream s(data);
    if (!(s >> p.threshold) || p.threshold < 1 || p.threshold > 254)
      return {};
    auto point = [&](Point &a) {
      return bool(s >> a.x >> a.y) && std::isfinite(a.x) && std::isfinite(a.y);
    };
    bool present;
    for (auto center : {&p.head, &p.marker}) {
      if (!(s >> present))
        return {};
      if (present && !point(center->emplace()))
        return {};
    }
    if (p.head && (std::abs(p.head->x) > 65 || std::abs(p.head->y) > 50))
      return {};
    if (p.marker && (p.marker->x < 0 || p.marker->y < 0 ||
                     p.marker->x >= 4096 || p.marker->y >= 2160))
      return {};
    if (!(s >> present))
      return {};
    if (present) {
      auto &g = p.gaze.emplace();
      if (!p.head || !point(g.reference) || !point(g.bias))
        return {};
      for (auto *axis : {&g.horizontal, &g.vertical})
        for (auto &v : *axis)
          if (!(s >> v))
            return {};
      if (!g.prepare())
        return {};
    }
    s >> std::ws;
    if (!s.eof())
      return {};
    return p;
  }
  bool readRecords() {
    int fd = open(file.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
      return errno == ENOENT;
    struct stat st{};
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & 077) || st.st_size <= 0 || st.st_size > 4000000) {
      close(fd);
      return false;
    }
    std::string data(st.st_size, '\0');
    auto n = read(fd, data.data(), data.size());
    close(fd);
    if (n != st.st_size)
      return false;
    auto pos = data.find('\n');
    if (pos == std::string::npos)
      return false;
    auto body = data.substr(pos + 1);
    if (data.substr(0, pos) != "ONE-HAND 1 " + std::to_string(checksum(body)))
      return false;
    std::istringstream lines(body);
    std::string line;
    while (std::getline(lines, line)) {
      auto split = line.find(' ');
      if (split == std::string::npos ||
          !records.emplace(line.substr(0, split), line.substr(split + 1))
               .second)
        return false;
    }
    return !records.empty();
  }

public:
  static std::filesystem::path besideExecutable() {
    std::error_code err;
    auto exe = std::filesystem::read_symlink("/proc/self/exe", err);
    return err ? std::filesystem::path{}
               : exe.parent_path() / "one-hand.calibration";
  }
  CalibrationStore(const std::string &configuration,
                   std::filesystem::path path = besideExecutable())
      : file(std::move(path)), key(std::to_string(checksum(configuration))) {}
  Calibration load() {
    records.clear();
    if (file.empty() || !readRecords()) {
      writable = false;
      std::cerr << "Calibration illisible, non privée ou incompatible. Fichier "
                   "conservé : "
                << file << '\n';
      return {};
    }
    auto it = records.find(key);
    if (it == records.end()) {
      if (!records.empty())
        std::cerr << "Aucun profil pour cette configuration.\n";
      return {};
    }
    auto profile = decode(it->second);
    if (!profile) {
      writable = false;
      std::cerr << "Calibration invalide, fichier conservé.\n";
      return {};
    }
    std::cerr << "Calibration chargée depuis " << file << '\n';
    return *profile;
  }
  bool save(const Calibration &profile) {
    if (!writable)
      return false;
    auto record = encode(profile);
    if (!decode(record))
      return false;
    records[key] = record;
    std::string body;
    for (auto &[id, data] : records)
      body += id + " " + data + "\n";
    auto bytes = "ONE-HAND 1 " + std::to_string(checksum(body)) + "\n" + body;
    std::string temp = file.string() + ".XXXXXX";
    int fd = mkstemp(temp.data());
    if (fd < 0)
      return false;
    bool ok = bytes.size() <= 4000000 && fchmod(fd, 0600) == 0 &&
              write(fd, bytes.data(), bytes.size()) == ssize_t(bytes.size()) &&
              fsync(fd) == 0;
    if (close(fd))
      ok = false;
    if (!ok || rename(temp.c_str(), file.c_str()) != 0) {
      unlink(temp.c_str());
      return false;
    }
    return true;
  }
};
