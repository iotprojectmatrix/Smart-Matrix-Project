#pragma once
#include <FS.h>
#include <vector>

class ImageStore {
public:
  static const int SIZE = 64;
  static const size_t BYTES = SIZE * SIZE * 2;
  static const unsigned NAME_CHARS = 24;
  static const size_t MAX_IMAGES = 3;

  explicit ImageStore(fs::FS &fs) : fs(fs) {}
  static bool validName(const String &name);
  bool save(const String &name, const uint8_t *data);
  bool load(const String &name, uint16_t *pixels);
  bool remove(const String &name);
  std::vector<String> list();

private:
  String path(const String &name) { return "/img/" + name; }
  fs::FS &fs;
};
