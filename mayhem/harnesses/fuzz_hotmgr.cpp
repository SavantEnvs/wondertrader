// Fuzzes WTSHotMgr::loadHots / loadSeconds / loadCustomRules (hot-contract switch rules) and the
// rule queries. Byte 0 picks the loader and format; the rest is the rules file.
#include <stdint.h>
#include <stddef.h>
#include "fuzz_common.h"
#include "WTSTools/WTSHotMgr.h"
#include "yaml.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  uint8_t sel = data[0] % 3;
  const char* suffix = (data[0] & 0x80) ? ".yaml" : ".json";
  std::string path = fuzz_write_temp(data + 1, size - 1, suffix);
  if (path.empty()) return 0;
  WTSHotMgr* mgr = new WTSHotMgr();
  bool ok = false;
  try {
    if (sel == 0) ok = mgr->loadHots(path.c_str());
    else if (sel == 1) ok = mgr->loadSeconds(path.c_str());
    else ok = mgr->loadCustomRules("CUSTOM", path.c_str());
  } catch (const YAML::Exception&) {
    // yaml-cpp's documented parse exception, not caught by WTSCfgLoader.
  }
  if (ok) {
    static const char* pids[][2] = {{"SHFE", "rb"}, {"CFFEX", "IF"}, {"DCE", "m"}, {"CZCE", "SR"}};
    static const uint32_t dts[] = {0, 20100101, 20210104, 20991231};
    volatile size_t sink = 0;
    for (auto& p : pids) {
      for (uint32_t dt : dts) {
        const char* raw = mgr->getRawCode(p[0], p[1], dt);
        if (raw) { sink += strlen(raw); sink += mgr->isHot(p[0], raw, dt); }
        const char* prev = mgr->getPrevRawCode(p[0], p[1], dt);
        if (prev) sink += strlen(prev);
        sink += mgr->isSecond(p[0], "rb2105", dt);
        std::string full = std::string(p[0]) + "." + p[1];
        const char* c = mgr->getCustomRawCode("CUSTOM", full.c_str(), dt);
        if (c) sink += strlen(c);
      }
    }
    HotSections secs;
    mgr->splitHotSecions("SHFE", "rb", 20100101, 20991231, secs);
    sink += secs.size();
  }
  mgr->release();
  unlink(path.c_str());
  return 0;
}
