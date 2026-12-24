#pragma once
#include <stdint.h>
uint32_t sysBootCountIncrement();  // au boot, compteur en NVS
uint32_t sysBootCount();
const char* sysResetReason();
