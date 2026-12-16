// Fuzzes a custom romaji/kana conversion table (the TSV a user supplies as
// Config.custom_roman_table; same format as data/preedit/*.tsv) loaded with
// composer::Table::LoadFromString, then types keys through a Composer that
// uses it (composition / char_chunk conversion over the loaded rules).
// Input: <table TSV> '\0' <typed keys>.  '\b' in the keys is a Backspace.
// The keys are typed one whole UTF-8 character per InsertCharacter call, as a
// client's KeyEvent.key_string / key_code delivers them.  Keys that are not
// valid UTF-8 are rejected: Composer counts characters with
// strings::CharsLen, which "REQUIRES: The UTF-8 string must be valid"
// (base/strings/unicode.h).  The table text is taken as is (a user file).
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "absl/strings/string_view.h"
#include "base/strings/unicode.h"
#include "composer/composer.h"
#include "composer/table.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const absl::string_view input(reinterpret_cast<const char*>(data), size);
  const size_t sep = input.find('\0');
  const absl::string_view table_text = input.substr(0, sep);
  const absl::string_view keys =
      sep == absl::string_view::npos ? absl::string_view() : input.substr(sep + 1);

  if (!mozc::strings::IsValidUtf8(keys)) {
    return -1;
  }

  auto table = std::make_shared<mozc::composer::Table>();
  table->LoadFromString(table_text);
  mozc::composer::Composer composer(table, mozc::commands::Request(),
                                    mozc::config::Config());
  for (const absl::string_view c : mozc::Utf8AsChars(keys)) {
    if (c == "\b") {
      composer.Backspace();
    } else {
      composer.InsertCharacter(std::string(c));
    }
  }
  (void)composer.GetStringForPreedit();
  (void)composer.GetQueryForConversion();
  return 0;
}
