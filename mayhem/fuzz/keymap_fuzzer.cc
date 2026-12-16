// Fuzzes a custom keymap table (the TSV a user edits in the keymap editor and
// stores as Config.custom_keymap_table; same format as data/keymap/*.tsv).
// keymap::KeyMapManager(config) parses each "<status>\t<key>\t<command>" line
// of the custom table, including KeyParser key specs.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "base/system_util.h"
#include "protocol/config.pb.h"
#include "session/keymap.h"

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
  // Debug builds copy the custom table into the profile dir; keep it in scratch.
  const char* tmp = std::getenv("TMPDIR");
  std::string dir = std::string(tmp && *tmp ? tmp : "/tmp") + "/mozc_keymap_XXXXXX";
  std::vector<char> buf(dir.begin(), dir.end());
  buf.push_back('\0');
  if (mkdtemp(buf.data()) == nullptr) abort();
  mozc::SystemUtil::SetUserProfileDirectory(buf.data());
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // An empty custom table falls back to the default keymap (not user input).
  if (size == 0) return -1;
  mozc::config::Config config;
  config.set_session_keymap(mozc::config::Config::CUSTOM);
  config.set_custom_keymap_table(std::string(reinterpret_cast<const char*>(data), size));
  mozc::keymap::KeyMapManager manager(config);
  return 0;
}
