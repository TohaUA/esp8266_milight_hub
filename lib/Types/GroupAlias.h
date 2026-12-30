#include <Stream.h>
#include <BulbId.h>

#include <map>

#ifndef ESP8266_MILIGHT_HUB_GROUPALIAS_H
#define ESP8266_MILIGHT_HUB_GROUPALIAS_H

#define MAX_ALIAS_LEN 32

struct GroupAlias {
    size_t id;
    char alias[MAX_ALIAS_LEN + 1];
    BulbId bulbId;

    GroupAlias(size_t id, const char* alias, const BulbId& bulbId)
      : id(id)
      , bulbId(bulbId)
    {
      strncpy(this->alias, alias, MAX_ALIAS_LEN);
      this->alias[MAX_ALIAS_LEN] = 0;
    }
    GroupAlias() = default;

    ~GroupAlias() = default;

    // An alias name is 1 to MAX_ALIAS_LEN bytes long. nullptr is not a valid name.
    static bool isValidName(const char* name);

    bool load(Stream& stream);
    void dump(Stream& stream) const;

    // Returns false if the file is damaged. Aliases before the damage are still loaded.
    static bool loadAliases(Stream& stream, std::map<String, GroupAlias>& aliases);

    // Checks a whole aliases file without keeping its contents in memory
    static bool isValidFile(Stream& stream);

    static void saveAliases(Stream& stream, const std::map<String, GroupAlias>& aliases);

private:
    static bool readFile(Stream& stream, std::map<String, GroupAlias>* aliases);
};

#endif //ESP8266_MILIGHT_HUB_GROUPALIAS_H