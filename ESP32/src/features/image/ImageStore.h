#pragma once
#include <FS.h>
#include <vector>

class ImageStore {
public:
  static const int SIZE = 64;
  static const size_t BYTES = SIZE * SIZE * 2;
  static const size_t GIF_BYTES = 300 * 1024;
  static const unsigned NAME_CHARS = 24;
  static const size_t MAX_IMAGES = 3;

  ImageStore(fs::FS &fs, const char *dir) : fs(fs), dir(dir) {}
  static bool validName(const String &name);
  bool write(const String &name, size_t at, const uint8_t *data, size_t len, bool last);
  bool load(const String &name, uint16_t *pixels);
  File open(const String &name) { return fs.open(path(name)); }
  bool remove(const String &name);
  std::vector<String> list();

private:
  String path(const String &name) { return String(dir) + "/" + name; }
  fs::FS &fs;
  const char *dir;
};
