#pragma once

#include <string>

// Test controls for the in-memory filesystem behind ProjectFS.
namespace NativeFS {

struct Faults {
  // Bytes that can still be written before the filesystem is full. The write that crosses the
  // limit is short: it stores what fits and returns that count. Later writes return 0.
  // Negative means no limit.
  long writeBudget = -1;

  // Path whose operation fails, or "*" for every path. Empty means none.
  std::string failOpenForWrite;
  std::string failRemove;
  std::string failRename; // matches the source or the target

  // Power loss: this many further changes reach the flash, then every later one is lost.
  // Changes are: open for writing, storing written data (flush or close), remove, rename, mkdir.
  // Negative means the power stays on. Clear the faults before "booting" again.
  long powerCutAfter = -1;
};

// Active faults, change them directly
extern Faults faults;

// Empty the filesystem and clear the faults. Call it from setUp().
void reset();

bool exists(const char* path);
// Whole content as stored on "flash", empty if the file does not exist
std::string read(const char* path);
// Store a file directly. Faults do not apply.
void write(const char* path, const std::string& content);

}
