// Callbacks for the WtDtHelper C API readers. Each one reads every item it is handed (as a
// consumer such as the Python wrapper does), so a count that runs past the buffer is caught.
#pragma once
#include <stdint.h>
#include "Includes/WTSStruct.h"
USING_NS_WTP;

static volatile uint64_t g_sink;
template <typename T>
static void touch_items(T* items, WtUInt32 count) {
  uint64_t s = 0;
  const unsigned char* p = (const unsigned char*)items;
  for (uint64_t i = 0; i < (uint64_t)count * sizeof(T); i += 8) s += p[i];
  g_sink += s;
}
static void cb_bars(WTSBarStruct* b, WtUInt32 n, bool) { touch_items(b, n); }
static void cb_ticks(WTSTickStruct* b, WtUInt32 n, bool) { touch_items(b, n); }
static void cb_orddtl(WTSOrdDtlStruct* b, WtUInt32 n, bool) { touch_items(b, n); }
static void cb_ordque(WTSOrdQueStruct* b, WtUInt32 n, bool) { touch_items(b, n); }
static void cb_trans(WTSTransStruct* b, WtUInt32 n, bool) { touch_items(b, n); }
static void cb_count(WtUInt32) {}
static void cb_log(WtString) {}
