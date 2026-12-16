// Fuzzes the user dictionary file reader: the bytes of user_dictionary.db (a
// serialized UserDictionaryStorage) go through UserDictionary::Load(istream),
// the streaming wire-format reader the engine uses on the user's profile file.
// It validates entries, maps user POS names to POS ids, expands each entry
// into tokens and builds the suppression set. The loaded dictionary is then
// queried with keys and values taken from the same input (predictive, prefix,
// exact and reverse lookups, comments, suppression checks).
//
// State: the dictionary is built per input. Kept across inputs (read-only):
// the test data manager's POS tables.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>

#include "absl/strings/string_view.h"
#include "base/container/tuple.h"
#include "data_manager/testing/test_data_manager.h"
#include "dictionary/dictionary_interface.h"
#include "dictionary/dictionary_token.h"
#include "dictionary/pos_matcher.h"
#include "dictionary/user_dictionary.h"
#include "dictionary/user_pos.h"
#include "protocol/user_dictionary_storage.pb.h"

namespace {

using ::mozc::dictionary::DictionaryInterface;

class CountingCallback : public DictionaryInterface::Callback {
 public:
  ResultType OnToken(absl::string_view key, absl::string_view expanded_key,
                     mozc::dictionary::Token token) override {
    if (++count_ > 1000) return TRAVERSE_DONE;
    return TRAVERSE_CONTINUE;
  }

 private:
  int count_ = 0;
};

const mozc::testing::TestDataManager* g_data_manager = nullptr;

void Query(const mozc::dictionary::UserDictionary& dic, absl::string_view key,
           absl::string_view value) {
  CountingCallback cb1, cb2, cb3, cb4;
  dic.LookupPredictive(key, &cb1);
  dic.LookupPrefix(key, &cb2);
  dic.LookupExact(key, &cb3);
  dic.LookupReverse(value, &cb4);
  std::string comment;
  (void)dic.LookupComment(key, value, &comment);
  (void)dic.IsSuppressedEntry(key, value);
  (void)dic.HasKey(key);
  (void)dic.HasValue(value);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
  g_data_manager = new mozc::testing::TestDataManager();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string bytes(reinterpret_cast<const char*>(data), size);
  mozc::dictionary::UserDictionary dic(
      mozc::make_unique_from_tuples<mozc::dictionary::UserPos>(
          g_data_manager->GetUserPosData()),
      mozc::dictionary::PosMatcher(g_data_manager->GetPosMatcherData()));
  std::istringstream ifs(bytes);
  if (!dic.Load(ifs)) return 0;
  (void)dic.HasSuppressedEntries();

  // Query with the entries' own readings and words, so lookups hit the loaded
  // tokens. A failed parse here just leaves the fixed queries below.
  mozc::user_dictionary::UserDictionaryStorage storage;
  int queries = 0;
  if (storage.ParseFromString(bytes)) {
    for (const auto& d : storage.dictionaries()) {
      for (const auto& e : d.entries()) {
        if (++queries > 16) break;
        Query(dic, e.key(), e.value());
        if (!e.key().empty()) {
          Query(dic, absl::string_view(e.key()).substr(0, 3), e.value());
        }
      }
    }
  }
  Query(dic, "", "");
  Query(dic, "\xE3\x81\x82", "\xE4\xBA\x9C");  // "あ", "亜"
  return 0;
}
