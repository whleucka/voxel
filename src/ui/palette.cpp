#include "ui/palette.hpp"
#include <algorithm>
#include <string>

namespace {

std::string lower(std::string_view s) {
  std::string out(s);
  for (char &c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return out;
}

} // namespace

std::vector<ItemId> paletteMatches(std::string_view search) {
  std::vector<std::string> words;
  std::string word;
  for (char c : lower(search) + " ") {
    if (c != ' ') word += c;
    else if (!word.empty()) words.push_back(std::move(word)), word.clear();
  }
  std::vector<ItemId> out;
  for (ItemId id : paletteItems()) {
    const std::string name = lower(itemDef(id).name);
    if (std::ranges::all_of(words, [&](const std::string &w) { return name.find(w) != std::string::npos; }))
      out.push_back(id);
  }
  return out;
}
