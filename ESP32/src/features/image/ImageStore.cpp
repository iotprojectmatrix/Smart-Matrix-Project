#include "ImageStore.h"

bool ImageStore::validName(const String &name) {
  if (name.length() == 0 || name.length() > NAME_CHARS) return false;
  for (char c : name)
    if (!isalnum(c) && c != '-' && c != '_') return false;
  return true;
}

bool ImageStore::save(const String &name, const uint8_t *data) {
  File file = fs.open(path(name), FILE_WRITE, true);
  if (!file) return false;
  bool ok = file.write(data, BYTES) == BYTES;
  file.close();
  if (!ok) fs.remove(path(name));
  return ok;
}

bool ImageStore::load(const String &name, uint16_t *pixels) {
  File file = fs.open(path(name));
  return file && file.size() == BYTES && file.read((uint8_t *)pixels, BYTES) == BYTES;
}

bool ImageStore::remove(const String &name) {
  return fs.remove(path(name));
}

std::vector<String> ImageStore::list() {
  std::vector<String> names;
  File dir = fs.open("/img");
  if (!dir || !dir.isDirectory()) return names;
  for (File file = dir.openNextFile(); file; file = dir.openNextFile()) names.push_back(file.name());
  return names;
}
