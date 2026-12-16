#include "ImageStore.h"

bool ImageStore::validName(const String &name) {
  if (name.length() == 0 || name.length() > NAME_CHARS) return false;
  for (char c : name)
    if (!isalnum(c) && c != '-' && c != '_') return false;
  return true;
}

bool ImageStore::write(const String &name, size_t at, const uint8_t *data, size_t len, bool last) {
  String part = path(".part");
  File file = fs.open(part, at ? FILE_APPEND : FILE_WRITE, true);
  bool ok = file && file.size() == at && file.write(data, len) == len;
  file.close();
  if (ok && last) {
    fs.remove(path(name));
    ok = fs.rename(part, path(name));
  }
  if (!ok) fs.remove(part);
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
  File dir = fs.open(this->dir);
  if (!dir || !dir.isDirectory()) return names;
  for (File file = dir.openNextFile(); file; file = dir.openNextFile())
    if (file.name()[0] != '.') names.push_back(file.name());
  return names;
}
