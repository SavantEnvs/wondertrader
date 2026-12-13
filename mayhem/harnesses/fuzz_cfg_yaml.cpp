// Fuzzes WTSCfgLoader::load_from_content(content, isYaml=true): the YAML config loader
// (vendored yaml-cpp in src/WTSUtils/yamlcpp -> yaml_to_variant -> WTSVariant).
#include <stdint.h>
#include <stddef.h>
#include <string>
#include "fuzz_variant_walk.h"
#include "WTSUtils/WTSCfgLoader.h"
#include "yaml.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string content((const char*)data, size);
  WTSVariant* v = nullptr;
  try {
    // yaml-cpp reports malformed documents by throwing YAML::Exception (its documented API);
    // load_from_content does not catch it, so a parse error is not a defect.
    v = WTSCfgLoader::load_from_content(content, true);
  } catch (const YAML::Exception&) {
    return 0;
  }
  if (v) {
    walk_variant(v, 0);
    v->release();
  }
  return 0;
}
