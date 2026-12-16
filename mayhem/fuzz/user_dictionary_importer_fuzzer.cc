// Fuzzes the user dictionary importer: the text dictionary formats a user
// imports (Mozc TSV, MS-IME, ATOK, Kotoeri, Gboard) through the public
// user_dictionary_importer API -- encoding guess, IME type guess, line
// parsing, POS mapping and entry validation.
#include <cstddef>
#include <cstdint>

#include "absl/strings/string_view.h"
#include "absl/status/status.h"
#include "client/user_dictionary/user_dictionary_importer.h"
#include "protocol/user_dictionary_storage.pb.h"

namespace udi = mozc::user_dictionary;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const absl::string_view input(reinterpret_cast<const char*>(data), size);
  (void)udi::GuessEncodingType(input);

  // Same flow as the dictionary tool: guess the IME type from the first line,
  // then import every line with the final type.
  udi::StringTextLineIterator iter(input);
  std::string first_line;
  udi::IMEType guessed = udi::IME_AUTO_DETECT;
  if (iter.Next(&first_line)) guessed = udi::GuessIMEType(first_line);
  iter.Reset();
  for (udi::IMEType type :
       {udi::DetermineFinalIMEType(udi::IME_AUTO_DETECT, guessed), udi::MOZC,
        udi::MSIME, udi::ATOK, udi::KOTOERI, udi::GBOARD_V1}) {
    if (type == udi::NUM_IMES || type == udi::IME_AUTO_DETECT) continue;
    mozc::user_dictionary::UserDictionary dic;
    iter.Reset();
    (void)udi::ImportFromTextLineIterator(type, &iter, &dic);
  }
  return 0;
}
