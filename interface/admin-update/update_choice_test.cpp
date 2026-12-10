/**
 * @file update_choice_test.cpp
 * @brief Tests of how a kept choice to look for releases reads, how a choice somebody sends reads, and the choice in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-update/update_choice.hpp"

#include <string_view>

namespace {

using prvsly::admin::AutomaticIn;
using prvsly::admin::ChoiceIn;
using prvsly::admin::MemoryUpdateChoice;
using prvsly::admin::UpdateChoiceText;
using prvsly::test::Check;

/** @brief The kept texts read back as the choice they keep. */
void TestKeptTextsReadBack() {
  constexpr const char *kName = "kept texts";
  Check(AutomaticIn(UpdateChoiceText(true)), kName, "the text of looking reads as looking");
  Check(!AutomaticIn(UpdateChoiceText(false)), kName, "the text of not looking reads as not looking");
  Check(!AutomaticIn(" { \"automatic\" : false , \"other\": 1 }\n"), kName, "the Python admin's file with white space and another member reads as not looking");
}

/** @brief Anything else reads as looking, as the Python admin's `automatic()` reads it. */
void TestAnythingElseLooks() {
  constexpr const char *kName = "anything else";
  Check(AutomaticIn(""), kName, "no text looks");
  Check(AutomaticIn("not json"), kName, "a text that is no JSON looks");
  Check(AutomaticIn("false"), kName, "a value that is no object looks");
  Check(AutomaticIn("{}"), kName, "an object without the member looks");
  Check(AutomaticIn("{\"automatic\":0}"), kName, "a member that is not false looks");
  Check(AutomaticIn("{\"automatic\":null}"), kName, "a member that is null looks");
  Check(AutomaticIn("{\"automatic\":false,\"a\":[1,2,3,4,5,6,7,8]}"), kName, "an object larger than a kept choice looks");
}

/** @brief A choice somebody sends names `true` or `false`, and anything else names none. */
void TestSentChoices() {
  constexpr const char *kName = "sent choices";
  Check(ChoiceIn("{\"automatic\":true}") == true && ChoiceIn(" {\"automatic\": false} ") == false, kName, "a boolean automatic is the choice");
  for (const std::string_view text : {"", "{", "true", "[]", "{}", "{\"automatic\":1}", "{\"automatic\":\"true\"}", "{\"automatic\":null}"}) {
    Check(!ChoiceIn(text), kName, "anything else is a choice nobody made");
  }
}

/** @brief The choice in memory looks at the start and keeps what it is given. */
void TestMemoryChoice() {
  constexpr const char *kName = "memory";
  MemoryUpdateChoice choice;
  Check(choice.Automatic(), kName, "it looks at the start");
  Check(choice.Keep(false) && !choice.Automatic(), kName, "it keeps not looking");
  Check(choice.Keep(true) && choice.Automatic(), kName, "it keeps looking again");
}

}  // namespace

int main() {
  TestKeptTextsReadBack();
  TestAnythingElseLooks();
  TestSentChoices();
  TestMemoryChoice();
  return prvsly::test::Finish();
}
