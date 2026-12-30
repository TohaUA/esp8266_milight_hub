#pragma once

#include <Arduino.h>
#include <memory>

namespace fs {

struct FileHandle;

enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };

struct FSInfo {
  size_t totalBytes;
  size_t usedBytes;
};

// Copies share one open file, and the last one to go closes it
class File : public Stream {
public:
  File() {}
  explicit File(std::shared_ptr<FileHandle> handle) : handle(handle) {}

  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* buffer, size_t size) override;
  using Print::write;

  int available() override;
  int read() override;
  int read(uint8_t* buffer, size_t size) override;
  using Stream::read;
  int peek() override;
  void flush() override;
  size_t readBytes(char* buffer, size_t size) override { return read(reinterpret_cast<uint8_t*>(buffer), size); }
  using Stream::readBytes;
  String readString() override;

  bool seek(uint32_t pos, SeekMode mode = SeekSet);
  size_t position() const;
  size_t size() const;
  void close();
  operator bool() const { return handle != nullptr; }
  const char* name() const;
  const char* fullName() const;

private:
  std::shared_ptr<FileHandle> handle;
};

// In-memory filesystem that behaves like LittleFS on the ESP8266:
//   - a leading slash is optional, "/a" and "a" are the same file
//   - open("w") truncates at once, but written data is stored only by flush() or close()
//   - creating a file creates its directories, removing the last file removes them
//   - rename() replaces an existing target
// NativeFS.h clears it, looks inside it, and makes it fail.
class FS {
public:
  bool begin() { return true; }
  void end() {}
  bool format();
  bool info(FSInfo& info);

  File open(const char* path, const char* mode = "r");
  File open(const String& path, const char* mode = "r") { return open(path.c_str(), mode); }
  bool exists(const char* path);
  bool exists(const String& path) { return exists(path.c_str()); }
  bool remove(const char* path);
  bool remove(const String& path) { return remove(path.c_str()); }
  bool rename(const char* from, const char* to);
  bool rename(const String& from, const String& to) { return rename(from.c_str(), to.c_str()); }
  bool mkdir(const char* path);
  bool mkdir(const String& path) { return mkdir(path.c_str()); }
};

} // namespace fs

using fs::File;
using fs::FS;
using fs::FSInfo;
using fs::SeekCur;
using fs::SeekEnd;
using fs::SeekMode;
using fs::SeekSet;
