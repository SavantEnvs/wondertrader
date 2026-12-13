// Walks a parsed WTSVariant tree through its public getters, the way config consumers read it.
// getInt32/getUInt32 are left out on purpose: they cast atof() of ANY numeric value to a 32-bit
// int (WTSVariant.hpp asInt32/asUInt32), which is UB for every out-of-range number and would halt
// on the first large value, hiding the parser behind it.
#pragma once
#include "Includes/WTSVariant.hpp"
USING_NS_WTP;

static inline void walk_variant(WTSVariant* v, int depth) {
  if (v == nullptr || depth > 64) return;
  volatile size_t sink = 0;
  if (v->type() == WTSVariant::VT_Object) {
    for (const std::string& k : v->memberNames()) {
      WTSVariant* c = v->get(k.c_str());
      sink += v->getString(k.c_str()).size();
      sink += v->getDouble(k.c_str()) != 0.0;
      sink += (size_t)v->getBoolean(k.c_str());
      walk_variant(c, depth + 1);
    }
  } else if (v->type() == WTSVariant::VT_Array) {
    for (uint32_t i = 0; i < v->size(); i++) walk_variant(v->get(i), depth + 1);
  } else {
    sink += v->asString().size();
    sink += (uint64_t)v->asInt64();
    sink += v->asDouble() != 0.0;
  }
  (void)sink;
}
