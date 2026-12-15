#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
struct CameraInfo {
  std::string path, name;
  bool accessible = false;
  bool operator==(const CameraInfo &) const = default;
};
inline std::vector<CameraInfo>
cameras(const std::filesystem::path &root = "/sys/class/video4linux") {
  std::vector<CameraInfo> result;
  if (std::filesystem::exists(root))
    for (const auto &item : std::filesystem::directory_iterator(root)) {
      std::string name;
      std::ifstream input(item.path() / "name");
      if (std::getline(input, name))
        result.push_back({"/dev/" + item.path().filename().string(), name});
    }
  std::ranges::sort(result, {}, &CameraInfo::path);
  return result;
}
inline std::string selectCamera(const std::vector<CameraInfo> &list,
                                std::string query) {
  auto lower = [](std::string value) {
    for (char &c : value)
      c = std::tolower(static_cast<unsigned char>(c));
    return value;
  };
  if (query.empty())
    throw std::runtime_error("Nom vide");
  std::string result;
  for (auto &c : list) {
    if (query.starts_with("/") ? c.path == query
                               : lower(c.name).contains(lower(query))) {
      if (!result.empty())
        throw std::runtime_error(
            "Plusieurs flux correspondent, préciser --device");
      result = c.path;
    }
  }
  return result;
}
