#pragma once

// ESP8266 stack bookkeeping, used by AboutHelper
extern "C" {
typedef struct cont_ {
  int unused;
} cont_t;

inline int cont_get_free_stack(cont_t*) { return 4096; }
}
