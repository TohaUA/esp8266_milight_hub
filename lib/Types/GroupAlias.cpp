#include <GroupAlias.h>
#include <DebugSerial.h>

bool GroupAlias::isValidName(const char* name) {
  if (name == nullptr) {
    return false;
  }

  const size_t len = strlen(name);
  return len > 0 && len <= MAX_ALIAS_LEN;
}

// reads a GroupAlias from a stream in the format:
// <id>\0<alias>\0<deviceType>\0<deviceId>\0<groupId>\0
bool GroupAlias::load(Stream &stream) {
  // read id
  id = stream.parseInt();

  // expect null terminator
  char c = stream.read();
  if (c != 0) {
    DebugSerial.printf("ERROR: alias file invalid. expected null after id but got %c (0x%02x)\n", c, c);
    return false;
  }

  // Read alias up to and including its terminator, so that the next field starts in the right
  // place. A name that is too long (older versions could save one) is cut to MAX_ALIAS_LEN.
  size_t len = 0;
  bool terminated = false;
  while (stream.available()) {
    c = stream.read();
    if (c == 0) {
      terminated = true;
      break;
    }
    if (len < MAX_ALIAS_LEN) {
      alias[len++] = c;
    }
  }
  alias[len] = 0;

  if (!terminated || !bulbId.load(stream)) {
    DebugSerial.println(F("ERROR: alias file invalid. incomplete alias"));
    return false;
  }

  return true;
}

void GroupAlias::dump(Stream &stream) const {
  // write id and alias
  stream.print(id);
  stream.print(static_cast<char>(0));
  stream.print(alias);
  stream.print(static_cast<char>(0));

  // write bulbId
  bulbId.dump(stream);
}

bool GroupAlias::loadAliases(Stream &stream, std::map<String, GroupAlias> &aliases) {
  return readFile(stream, &aliases);
}

bool GroupAlias::isValidFile(Stream &stream) {
  return readFile(stream, nullptr);
}

bool GroupAlias::readFile(Stream &stream, std::map<String, GroupAlias> *aliases) {
  // The file starts with the number of aliases. parseInt() would skip any text before a number.
  const int first = stream.peek();
  if (first < '0' || first > '9') {
    DebugSerial.println(F("ERROR: alias file invalid. expected the number of aliases"));
    return false;
  }
  const uint16_t numAliases = stream.parseInt();

  // expect null terminator
  if (stream.read() != 0) {
    DebugSerial.println(F("ERROR: alias file invalid. expected null after the number of aliases"));
    return false;
  }

  DebugSerial.printf("Reading %d aliases\n", numAliases);

  for (size_t i = 0; i < numAliases; i++) {
    GroupAlias alias;
    if (!stream.available() || !alias.load(stream)) {
      // There is no way to find the start of the next alias, so anything read from here on
      // would be garbage.
      DebugSerial.printf("ERROR: stopped reading aliases at %d of %d\n", static_cast<int>(i + 1), numAliases);
      return false;
    }
    if (aliases != nullptr) {
      (*aliases)[String(alias.alias)] = alias;
    }
  }

  return true;
}

void GroupAlias::saveAliases(Stream &stream, const std::map<String, GroupAlias> &aliases) {
  // Write number of aliases
  stream.print(aliases.size());
  stream.write((uint8_t)0);

  DebugSerial.printf("Saving %d aliases\n", aliases.size());

  for (auto & alias : aliases) {
    alias.second.dump(stream);
  }
}