#include <FS.h>
#include <LittleFS.h>
#include <NativeFS.h>

#include <map>
#include <set>

fs::FS LittleFS;
NativeFS::Faults NativeFS::faults;

using Content = std::shared_ptr<std::string>;

static std::map<std::string, Content> files;
static std::set<std::string> dirs;

static std::string normalize(const char* path) {
  std::string p(path ? path : "");
  p.erase(0, p.find_first_not_of('/'));
  return p;
}

static bool matches(const std::string& fault, const std::string& path) {
  return !fault.empty() && (fault == "*" || normalize(fault.c_str()) == path);
}

// Accounts for one change to the flash. False if the power is already gone.
static bool powered() {
  long& left = NativeFS::faults.powerCutAfter;
  if (left == 0) {
    return false;
  }
  if (left > 0) {
    --left;
  }
  return true;
}

static void createParents(const std::string& path) {
  for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1)) {
    dirs.insert(path.substr(0, at));
  }
}

static bool isEmptyDir(const std::string& dir) {
  const std::string prefix = dir + "/";
  auto file = files.lower_bound(prefix);
  auto sub = dirs.lower_bound(prefix);
  return (file == files.end() || file->first.compare(0, prefix.size(), prefix) != 0)
    && (sub == dirs.end() || sub->compare(0, prefix.size(), prefix) != 0);
}

namespace fs {

struct FileHandle {
  std::string path;
  Content stored;
  std::string data;
  size_t pos = 0;
  bool readable = false;
  bool writable = false;
  bool append = false;
  bool dirty = false;

  void store() {
    if (dirty && powered()) {
      *stored = data;
    }
    dirty = false;
  }
  ~FileHandle() { store(); }
};

size_t File::write(const uint8_t* buffer, size_t size) {
  if (!handle || !handle->writable || !buffer) {
    return 0;
  }
  long& budget = NativeFS::faults.writeBudget;
  if (budget >= 0) {
    size = std::min(size, static_cast<size_t>(budget));
    budget -= size;
  }
  if (size == 0) {
    return 0;
  }
  if (handle->append) {
    handle->pos = handle->data.size();
  }
  handle->data.replace(handle->pos, size, reinterpret_cast<const char*>(buffer), size);
  handle->pos += size;
  handle->dirty = true;
  return size;
}

int File::available() {
  return handle ? handle->data.size() - handle->pos : 0;
}

int File::peek() {
  return handle && handle->readable && available() > 0 ? static_cast<uint8_t>(handle->data[handle->pos]) : -1;
}

int File::read() {
  int c = peek();
  if (c >= 0) {
    ++handle->pos;
  }
  return c;
}

int File::read(uint8_t* buffer, size_t size) {
  if (!handle || !handle->readable) {
    return 0;
  }
  size = std::min(size, static_cast<size_t>(available()));
  memcpy(buffer, handle->data.data() + handle->pos, size);
  handle->pos += size;
  return size;
}

String File::readString() {
  String r;
  for (int c; (c = read()) >= 0;) {
    r += static_cast<char>(c);
  }
  return r;
}

void File::flush() {
  if (handle) {
    handle->store();
  }
}

bool File::seek(uint32_t pos, SeekMode mode) {
  if (!handle) {
    return false;
  }
  // SeekEnd counts back from the end, as on the ESP8266
  size_t target = mode == SeekSet ? pos : mode == SeekCur ? handle->pos + pos : handle->data.size() - pos;
  if (target > handle->data.size()) {
    return false;
  }
  handle->pos = target;
  return true;
}

size_t File::position() const { return handle ? handle->pos : 0; }
size_t File::size() const { return handle ? handle->data.size() : 0; }

void File::close() {
  if (handle) {
    handle->store();
    handle.reset();
  }
}

const char* File::fullName() const { return handle ? handle->path.c_str() : nullptr; }

const char* File::name() const {
  if (!handle) {
    return nullptr;
  }
  size_t slash = handle->path.rfind('/');
  return handle->path.c_str() + (slash == std::string::npos ? 0 : slash + 1);
}

bool FS::format() {
  files.clear();
  dirs.clear();
  return true;
}

bool FS::info(FSInfo& info) {
  info.totalBytes = 1024 * 1024;
  info.usedBytes = 0;
  for (auto& file : files) {
    info.usedBytes += file.second->size();
  }
  return true;
}

File FS::open(const char* rawPath, const char* mode) {
  const std::string path = normalize(rawPath);
  const bool plus = strchr(mode, '+') != nullptr;
  const bool writable = mode[0] != 'r' || plus;
  auto it = files.find(path);

  if (path.empty() || dirs.count(path) || (mode[0] == 'r' && it == files.end())) {
    return File();
  }
  if (writable) {
    if (matches(NativeFS::faults.failOpenForWrite, path) || !powered()) {
      return File();
    }
    createParents(path);
    Content& content = files[path];
    if (!content) {
      content = std::make_shared<std::string>();
    }
    if (mode[0] == 'w') {
      content->clear();
    }
    it = files.find(path);
  }

  auto handle = std::make_shared<FileHandle>();
  handle->path = path;
  handle->stored = it->second;
  handle->data = *it->second;
  handle->readable = mode[0] == 'r' || plus;
  handle->writable = writable;
  handle->append = mode[0] == 'a';
  return File(handle);
}

bool FS::exists(const char* path) { return NativeFS::exists(path); }

bool FS::remove(const char* rawPath) {
  std::string path = normalize(rawPath);
  if (matches(NativeFS::faults.failRemove, path)) {
    return false;
  }
  const bool isDir = dirs.count(path) && isEmptyDir(path);
  if ((!files.count(path) && !isDir) || !powered()) {
    return false;
  }
  files.erase(path);
  dirs.erase(path);
  for (size_t at; (at = path.rfind('/')) != std::string::npos && isEmptyDir(path.substr(0, at));) {
    path.resize(at);
    dirs.erase(path);
  }
  return true;
}

// Files only
bool FS::rename(const char* rawFrom, const char* rawTo) {
  const std::string from = normalize(rawFrom);
  const std::string to = normalize(rawTo);
  const size_t slash = to.rfind('/');
  if (matches(NativeFS::faults.failRename, from) || matches(NativeFS::faults.failRename, to)) {
    return false;
  }
  if (!files.count(from) || to.empty() || dirs.count(to)
    || (slash != std::string::npos && !dirs.count(to.substr(0, slash))) || !powered()) {
    return false;
  }
  Content content = files[from];
  files.erase(from);
  files[to] = content;
  return true;
}

bool FS::mkdir(const char* rawPath) {
  const std::string path = normalize(rawPath);
  const size_t slash = path.rfind('/');
  if (path.empty() || NativeFS::exists(rawPath)
    || (slash != std::string::npos && !dirs.count(path.substr(0, slash))) || !powered()) {
    return false;
  }
  return dirs.insert(path).second;
}

} // namespace fs

void NativeFS::reset() {
  faults = Faults();
  LittleFS.format();
}

bool NativeFS::exists(const char* path) {
  return files.count(normalize(path)) || dirs.count(normalize(path));
}

std::string NativeFS::read(const char* path) {
  auto it = files.find(normalize(path));
  return it == files.end() ? std::string() : *it->second;
}

void NativeFS::write(const char* path, const std::string& content) {
  const std::string p = normalize(path);
  createParents(p);
  files[p] = std::make_shared<std::string>(content);
}
