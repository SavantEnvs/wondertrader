// Fuzzes WTSCfgLoader::load_from_content(content, isYaml=false): the JSON config loader every
// WonderTrader runner uses (rapidjson -> json_to_variant -> WTSVariant, incl. the
// WTSVariant::create(double) real-value formatting fixed in upstream 72448b29).
#include <stdint.h>
#include <stddef.h>
#include <string>
#include "fuzz_variant_walk.h"
#include "WTSUtils/WTSCfgLoader.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string content((const char*)data, size);
  WTSVariant* v = WTSCfgLoader::load_from_content(content, false);
  if (v) {
    walk_variant(v, 0);
    v->release();
  }
  return 0;
}
