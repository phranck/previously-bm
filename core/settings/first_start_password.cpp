/**
 * @file first_start_password.cpp
 * @brief The admin password a card's first start takes: see
 *        `first_start_password.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/first_start_password.hpp"

#include "core/text/yaml_line.hpp"

#include <algorithm>
#include <optional>

namespace prvsly {

namespace {

/// The keys in `user-data` whose lines below describe the user cloud-init
/// makes: `"user:"`, one user, and `"users:"`, a list of them.
constexpr std::array<std::string_view, 2> kUserKeys{"user:", "users:"};
/// The key of a user's password line: `"passwd:"`.
constexpr std::string_view kPasswordKey = "passwd:";
/// What starts an entry of a list: `'-'`.
constexpr char kListEntry = '-';
/// What starts a comment: `'#'`.
constexpr char kComment = '#';

/**
 * @brief Whether the lines after a line that is not indented describe a user.
 * @param text The line's text, not empty.
 * @param in_user Whether the lines before it did.
 * @return `true` for one of `kUserKeys`, and for an entry of the list that
 *         `"users:"` began, which YAML allows without an indentation; `false`
 *         for any other key, which ends the user's lines.
 */
bool BeginsOrKeepsUser(std::string_view text, bool in_user) {
  const bool is_user_key = std::ranges::any_of(kUserKeys, [text](std::string_view key) { return StartsWithYamlKey(text, key); });
  return is_user_key || (in_user && text.front() == kListEntry);
}

}  // namespace

FirstStartPassword ChooseFirstStartPassword(std::string_view user_data, bool has_password_file) {
  if (has_password_file) {
    return {};
  }
  bool in_user = false;  // whether the line read belongs to `user:` or `users:`
  for (std::string_view rest = user_data; !rest.empty();) {
    const YamlLine line = TakeYamlLine(rest);
    if (line.text.empty() || line.text.front() == kComment) {
      continue;
    }
    if (line.indent == 0) {
      in_user = BeginsOrKeepsUser(line.text, in_user);
      continue;
    }
    if (!in_user || !StartsWithYamlKey(line.text, kPasswordKey)) {
      continue;
    }
    FirstStartPassword found{.choice = FirstStartPasswordChoice::kTake};
    const std::optional<std::size_t> size = ReadYamlValue(YamlValueAfter(line.text, kPasswordKey), found.line);
    if (!size) {
      return {.choice = FirstStartPasswordChoice::kUnreadable};
    }
    found.length = *size;
    return found;
  }
  return {.choice = FirstStartPasswordChoice::kNone};
}

}  // namespace prvsly
