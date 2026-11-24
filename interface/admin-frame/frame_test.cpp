/**
 * @file frame_test.cpp
 * @brief Tests the admin's decisions about a request (`frame.hpp`): which requests are served, the order of the checks, the routes about the session and the password, the routes of another set, and the time the sets are told.
 *
 * Each test sends a request as the connection would hand it over, reads the
 * answer's bytes back, and looks at the status, the cookie, the reason and the
 * state of the sessions, the attempts and the password file behind it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/memory_starts_file.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/request_head.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using prvsly::admin::Answer;
using prvsly::admin::kBodyBytesMax;
using prvsly::admin::kPasswordLongest;
using prvsly::admin::kPasswordShortest;
using prvsly::admin::kWrongWindowSeconds;
using prvsly::admin::CookieOf;
using prvsly::admin::NumberIn;
using prvsly::admin::ClaimBody;
using prvsly::admin::PasswordBody;
using prvsly::admin::ShownCode;
using prvsly::admin::PasswordState;
using prvsly::admin::RandomMode;
using prvsly::admin::ReadReply;
using prvsly::admin::Reply;
using prvsly::admin::Rig;
using prvsly::admin::RigOptions;
using prvsly::admin::RigPost;
using prvsly::admin::RigRequest;
using prvsly::admin::RigSent;
using prvsly::admin::SendThrough;
using prvsly::admin::SourceAddress;
using prvsly::admin::TextOf;
using prvsly::admin::TrueIn;
using prvsly::http::kStatusOk;
using prvsly::test::Check;

constexpr const char *kName = "frame";
constexpr std::string_view kThePassword = "the right password";
constexpr std::string_view kAnotherPassword = "the second password";
constexpr std::string_view kWrongPassword = "not the password";
constexpr SourceAddress kSource = prvsly::admin::kRigSource;
constexpr double kNow = prvsly::admin::kRigNow;
constexpr std::size_t kBodyBuffer = 512;
constexpr std::size_t kSessionChars = 64;

/**
 * @brief Sends a request through the frame, and fails the test if the parser does not read the test's own head.
 * @param rig The rig.
 * @param request The request.
 * @return What came back, `closing` saying whether the answer ends the connection.
 */
Reply Send(Rig &rig, const RigRequest &request) {
  const RigSent sent = SendThrough(rig, request);
  Check(sent.parsed, kName, "the test's own request is a head the parser reads");
  return sent.reply;
}

/** @brief Signs in with the right password. @param rig The rig. @return The session; empty if it was refused. */
std::string SignIn(Rig &rig) { return Send(rig, RigPost("/api/session", PasswordBody(kThePassword))).Session(); }

void TestReadingNeedsNoPassword() {
  Rig rig;
  rig.Claim(kThePassword);
  const Reply health = Send(rig, RigRequest{});
  Check(health.status == 200 && TextOf(health.body, "version") == "1.2.3-test", kName, "the health route answers the version without a session");
  Check(TextOf(health.body, "config_path") == "/previously.cfg" && TrueIn(health.body, "config_readable"), kName, "and where the configuration is and whether it reads");
  rig.platform.SetConfigReadable(false);
  Check(!TrueIn(Send(rig, RigRequest{}).body, "config_readable"), kName, "a configuration that cannot be read is said so");
  RigRequest unknown;
  unknown.target = "/api/nowhere";
  const Reply missing = Send(rig, unknown);
  Check(missing.status == 404 && TextOf(missing.body, "reason") == prvsly::admin::kReasonNotFound, kName, "a route nobody has is 404 with its reason");
  RigRequest query;
  query.target = "/api/health?x=1";
  Check(Send(rig, query).status == 200, kName, "a query does not change the route");
}

void TestEveryAnswerIsNotCached() {
  Rig rig;
  const Reply reply = Send(rig, RigRequest{});
  Check(reply.HeadHas("Cache-Control: no-store") && reply.HeadHas("X-Content-Type-Options: nosniff") && !reply.HeadHas("Server:"), kName,
        "nothing is cached or sniffed, and no banner names the server");
}

void TestChangingNeedsASession() {
  Rig rig;
  rig.Claim(kThePassword);
  const Reply none = Send(rig, RigPost("/api/anything"));
  Check(none.status == 403 && TextOf(none.body, "reason") == prvsly::admin::kReasonPasswordRequired, kName, "a change without a session is refused");
  Check(Send(rig, RigPost("/api/anything", {}, CookieOf("not a session"))).status == 403, kName, "a session that was never opened is refused");
  Check(Send(rig, RigPost("/api/anything", {}, CookieOf(std::string(kSessionChars, 'a')))).status == 403, kName, "so is one that looks like a session");
  Check(Send(rig, RigPost("/api/anything", {}, CookieOf(rig.OpenSession()))).status == 404, kName, "a session that was opened gets past the check and finds no route");
}

void TestSessionRouteSaysWhatTheMachineIs() {
  Rig rig;
  rig.Claim(kThePassword);
  RigRequest ask;
  ask.target = "/api/session";
  const Reply reply = Send(rig, ask);
  Check(reply.status == 200 && TrueIn(reply.body, "claimed") && !TrueIn(reply.body, "signed_in") && !TrueIn(reply.body, "locked"), kName,
        "a claimed machine says it is claimed, and that this browser is not signed in");
  Check(NumberIn(reply.body, "smallest") == static_cast<std::int64_t>(kPasswordShortest) && NumberIn(reply.body, "largest") == static_cast<std::int64_t>(kPasswordLongest),
        kName, "the rule for a password travels with the answer");
  ask.cookie = CookieOf(rig.OpenSession());
  Check(TrueIn(Send(rig, ask).body, "signed_in"), kName, "a browser with a session is said to be signed in");
  Rig fresh;
  Check(!TrueIn(Send(fresh, ask).body, "claimed"), kName, "a machine with no password says it is not claimed");
}

void TestTheRightPasswordOpensASession() {
  Rig rig;
  rig.Claim(kThePassword);
  const Reply reply = Send(rig, RigPost("/api/session", PasswordBody(kThePassword)));
  const std::string session = reply.Session();
  Check(reply.status == 200 && session.size() == kSessionChars && rig.sessions.Holds(session, kNow), kName, "the right password opens a session");
  Check(reply.HeadHas("HttpOnly") && reply.HeadHas("SameSite=Strict") && reply.HeadHas("Path=/") && !reply.HeadHas("Secure"), kName,
        "whose cookie is closed to scripts and to other sites, and is not Secure on plain HTTP");
  Check(reply.HeadHas("Max-Age=2592000"), kName, "and lasts thirty days");
}

void TestAWrongPasswordOpensNothing() {
  Rig rig;
  rig.Claim(kThePassword);
  const Reply wrong = Send(rig, RigPost("/api/session", PasswordBody(kWrongPassword)));
  Check(wrong.status == 403 && wrong.Session().empty() && TextOf(wrong.body, "reason") == prvsly::admin::kReasonPasswordRefused, kName,
        "a wrong password opens nothing");
  Check(Send(rig, RigPost("/api/session", "{}")).status == 403, kName, "no password in the body is a wrong one");
  Check(Send(rig, RigPost("/api/session", R"({"password":12345678})")).status == 403 && Send(rig, RigPost("/api/session", R"({"password":null})")).status == 403, kName,
        "so is a password that is no string");
  Check(Send(rig, RigPost("/api/session")).status == 403, kName, "so is no body at all");
  Rig empty;
  Check(Send(empty, RigPost("/api/session", PasswordBody("anything at all"))).status == 403, kName, "a machine with no password refuses the same way");
}

void TestAGuessingSourceIsStopped() {
  Rig rig(RigOptions{.allowed = 2});
  rig.Claim(kThePassword);
  for (int guess = 0; guess < 2; ++guess) {
    Check(Send(rig, RigPost("/api/session", PasswordBody(kWrongPassword))).status == 403, kName, "a wrong guess is refused");
  }
  const Reply stopped = Send(rig, RigPost("/api/session", PasswordBody(kWrongPassword)));
  Check(stopped.status == 429 && TextOf(stopped.body, "reason") == prvsly::admin::kReasonTooManyAttempts, kName, "after the allowed guesses the source is stopped");
  Check(Send(rig, RigPost("/api/session", PasswordBody(kThePassword))).status == 429, kName, "also with the right password");
  RigRequest other = RigPost("/api/session", PasswordBody(kThePassword));
  other.source = kSource + 1;
  Check(Send(rig, other).status == 200, kName, "another source is not stopped");
  RigRequest later = RigPost("/api/session", PasswordBody(kThePassword));
  later.now = kNow + kWrongWindowSeconds + 1;
  Check(Send(rig, later).status == 200, kName, "and the source is let in when the window has passed");
}

void TestTheRightPasswordForgetsGuesses() {
  Rig rig(RigOptions{.allowed = 3});
  rig.Claim(kThePassword);
  Check(Send(rig, RigPost("/api/session", PasswordBody(kWrongPassword))).status == 403, kName, "one wrong guess");
  Check(Send(rig, RigPost("/api/session", PasswordBody(kThePassword))).status == 200, kName, "then the right password");
  Check(!rig.attempts.TooMany(kSource, kNow), kName, "forgets what came before it");
  for (int guess = 0; guess < 2; ++guess) {
    (void)Send(rig, RigPost("/api/session", PasswordBody(kWrongPassword)));
  }
  Check(Send(rig, RigPost("/api/session", PasswordBody(kThePassword))).status == 200, kName, "so two more wrong guesses do not stop the source");
}

void TestSigningOut() {
  Rig rig;
  rig.Claim(kThePassword);
  const std::string session = SignIn(rig);
  const Reply reply = Send(rig, RigPost("/api/session/end", {}, CookieOf(session)));
  Check(reply.status == 200 && !rig.sessions.Holds(session, kNow), kName, "signing out ends that session");
  Check(reply.HeadHas("previously_session=; Path=/; Max-Age=0"), kName, "and takes the cookie away");
  Check(Send(rig, RigPost("/api/session/end")).status == 200, kName, "signing out without a session is harmless");
}

void TestAnUnclaimedMachineTakesAPasswordWithTheCodeOnItsScreen() {
  Rig rig;
  const std::string code = ShownCode(rig);
  Check(code.size() == prvsly::admin::kClaimCodeDigits, kName, "an unclaimed machine shows a code of its digits");
  const Reply reply = Send(rig, RigPost("/api/password", ClaimBody("a brand new password", code)));
  Check(reply.status == 200 && rig.sessions.Holds(reply.Session(), kNow), kName, "it takes a password with the code and signs the browser in");
  Check(rig.password.Matches("a brand new password") && rig.password.State() == PasswordState::kClaimed, kName, "and keeps it");
  Check(ShownCode(rig).empty(), kName, "the code is spent by the claim, and shown no more");
}

void TestAClaimWithoutTheCodeIsRefused() {
  Rig rig;
  const std::string code = ShownCode(rig);
  const Reply bare = Send(rig, RigPost("/api/password", PasswordBody("a brand new password")));
  Check(bare.status == 403 && TextOf(bare.body, "reason") == prvsly::admin::kReasonClaimCodeRefused && rig.password.State() == PasswordState::kUnclaimed, kName,
        "a claim without the code is refused, and the machine stays unclaimed");
  std::string wrong = code;
  wrong.back() = wrong.back() == '0' ? '1' : '0';
  const Reply guessed = Send(rig, RigPost("/api/password", ClaimBody("a brand new password", wrong)));
  Check(guessed.status == 403 && TextOf(guessed.body, "reason") == prvsly::admin::kReasonClaimCodeRefused && rig.password.State() == PasswordState::kUnclaimed, kName,
        "so is one with a code a digit off");
  Check(ShownCode(rig) == code, kName, "and the code stays as it was");
}

void TestGuessingTheCodeIsStopped() {
  Rig rig(RigOptions{.allowed = 2});
  const std::string code = ShownCode(rig);
  for (int guess = 0; guess < 2; ++guess) {
    Check(Send(rig, RigPost("/api/password", ClaimBody(kThePassword, "00000000"))).status == 403, kName, "a wrong code is refused");
  }
  const Reply stopped = Send(rig, RigPost("/api/password", ClaimBody(kThePassword, "00000000")));
  Check(stopped.status == 429 && TextOf(stopped.body, "reason") == prvsly::admin::kReasonTooManyAttempts, kName, "wrong codes count toward the guesses a source has");
  Check(Send(rig, RigPost("/api/password", ClaimBody(kThePassword, code))).status == 429 && rig.password.State() == PasswordState::kUnclaimed, kName,
        "and the source is stopped also with the right code");
  RigRequest other = RigPost("/api/password", ClaimBody(kThePassword, code));
  other.source = kSource + 1;
  Check(Send(rig, other).status == 200, kName, "another source with the right code claims the machine");
}

void TestAClaimedMachineShowsNoCode() {
  Rig rig;
  rig.Claim(kThePassword);
  Check(ShownCode(rig).empty(), kName, "a claimed machine shows no code");
  rig.file.Remove();
  Check(!ShownCode(rig).empty(), kName, "one whose password file is removed shows the code of this start again");
}

void TestAClaimedMachineTakesOneOnlyFromASignedInBrowser() {
  Rig rig;
  rig.Claim(kThePassword);
  const Reply refused = Send(rig, RigPost("/api/password", PasswordBody("somebody else's idea")));
  Check(refused.status == 403 && TextOf(refused.body, "reason") == prvsly::admin::kReasonPasswordRequired && rig.password.Matches(kThePassword), kName,
        "a claimed machine refuses a new password from a browser that is not signed in");
  const std::string session = SignIn(rig);
  const Reply reply = Send(rig, RigPost("/api/password", PasswordBody(kAnotherPassword), CookieOf(session)));
  Check(reply.status == 200 && rig.password.Matches(kAnotherPassword) && !rig.password.Matches(kThePassword), kName, "a signed-in browser can choose a new one");
}

void TestANewPasswordSignsEveryOtherBrowserOut() {
  Rig rig;
  rig.Claim(kThePassword);
  const std::string mine = SignIn(rig);
  const std::string theirs = rig.OpenSession();
  const Reply reply = Send(rig, RigPost("/api/password", PasswordBody(kAnotherPassword), CookieOf(mine)));
  Check(!rig.sessions.Holds(theirs, kNow) && !rig.sessions.Holds(mine, kNow), kName, "a new password ends every session that was open");
  Check(rig.sessions.Holds(reply.Session(), kNow), kName, "except the one it hands to the browser that chose it");
}

void TestWhatIsNoPasswordIsRefused() {
  const std::array<std::string, 6> passwords{R"("")", R"("short")", "null", "12345678", R"("1234567")", ""};
  for (const std::string &password : passwords) {
    Rig rig;
    const std::string code = R"("code":")" + ShownCode(rig) + R"(")";
    const std::string body = password.empty() ? "{" + code + "}" : R"({"password":)" + password + "," + code + "}";
    const Reply refused = Send(rig, RigPost("/api/password", body));
    Check(refused.status == 400 && TextOf(refused.body, "reason") == prvsly::admin::kReasonNotAcceptable && rig.password.State() == PasswordState::kUnclaimed, kName,
          "something that is no password is refused, also with the right code, and the machine stays unclaimed");
  }
  Rig rig;
  const std::string longest(kPasswordLongest, 'x');
  Check(Send(rig, RigPost("/api/password", ClaimBody(longest, ShownCode(rig)))).status == 200, kName, "a password of the most code points is taken");
  Rig other;
  Check(Send(other, RigPost("/api/password", ClaimBody(longest + "x", ShownCode(other)))).status == 400, kName, "one code point more is refused");
}

void TestABodyThatCannotBeReadIsRefused() {
  Rig rig;
  rig.Claim(kThePassword);
  const std::array<std::string, 5> bodies{"not json", "[]", R"({"password":"x","extra":1})", R"({"pass":"x"})", R"({"password":"unterminated)"};
  for (const std::string &body : bodies) {
    const Reply reply = Send(rig, RigPost("/api/session", body));
    Check(reply.status == 400 && TextOf(reply.body, "reason") == prvsly::admin::kReasonUnreadable, kName, "a body that is no object with the one key is refused with 400");
  }
  Check(!rig.attempts.TooMany(kSource, kNow) && Send(rig, RigPost("/api/session", PasswordBody(kThePassword))).status == 200, kName,
        "and does not count as a wrong password");
  const std::string session = SignIn(rig);
  const Reply unreadable = Send(rig, RigPost("/api/password", "not json", CookieOf(session)));
  Check(unreadable.status == 400 && TextOf(unreadable.body, "reason") == prvsly::admin::kReasonUnreadable, kName, "the password route refuses one the same way");
}

void TestAPostFromAnotherPageIsRefused() {
  Rig rig;
  rig.Claim(kThePassword);
  const std::string session = rig.OpenSession();
  RigRequest foreign = RigPost("/api/anything", {}, CookieOf(session));
  foreign.origin = "http://somewhere.else";
  const Reply refused = Send(rig, foreign);
  Check(refused.status == 403 && TextOf(refused.body, "reason") == prvsly::admin::kReasonAnotherOrigin, kName, "a POST that names another page is refused");
  Check(Send(rig, RigPost("/api/anything", {}, CookieOf(session))).status == 404, kName, "the same from this page gets past the check");
  RigRequest cased = RigPost("/api/anything", {}, CookieOf(session));
  cased.host = "LOCALHOST:8810";
  cased.origin = "http://localhost:8810";
  Check(Send(rig, cased).status == 404, kName, "a host name means the same in any case");
  RigRequest none = RigPost("/api/anything", {}, CookieOf(session));
  none.origin.clear();
  Check(Send(rig, none).status == 403, kName, "a POST that names no page is refused");
  RigRequest signing_in = RigPost("/api/session", PasswordBody(kThePassword));
  signing_in.origin = "http://somewhere.else";
  Check(Send(rig, signing_in).status == 403 && rig.sessions.Holds(session, kNow), kName, "also the routes that stand before the session check");
  RigRequest reading;
  reading.target = "/api/session";
  reading.origin = "http://somewhere.else";
  Check(Send(rig, reading).status == 200, kName, "a GET is open to any page, since it changes nothing");
}

void TestAHostThatIsNotThisMachineIsRefused() {
  Rig rig;
  RigRequest rebound;
  rebound.host = "evil.example:8810";
  const Reply refused = Send(rig, rebound);
  Check(refused.status == 421 && TextOf(refused.body, "reason") == prvsly::admin::kReasonAnotherHost, kName, "a GET addressed to another name is 421");
  RigRequest post = RigPost("/api/session", PasswordBody(kThePassword));
  post.host = "evil.example:8810";
  post.origin = "http://evil.example:8810";
  Check(Send(rig, post).status == 421, kName, "so is a POST from a page that points its own name at this machine");
  RigRequest named;
  named.host = "next5.local";
  Check(Send(rig, named).status == 200, kName, "the hostname under .local is this machine");
  rig.platform.SetHostname("next5.fritz.box");
  named.host = "next5.fritz.box:8810";
  Check(Send(rig, named).status == 200, kName, "so is the hostname with the domain the network gave it");
  rig.platform.SetHostname("other");
  Check(Send(rig, named).status == 421, kName, "a hostname its owner changed counts at the next request");
  RigRequest address;
  address.host = "192.168.1.20";
  Check(Send(rig, address).status == 200, kName, "an address is this machine");
}

void TestABodyThatIsTooLargeIsRefused() {
  Rig rig;
  rig.Claim(kThePassword);
  RigRequest large = RigPost("/api/session");
  large.declared_length = std::to_string(kBodyBytesMax + 1);
  const Reply refused = Send(rig, large);
  Check(refused.status == 413 && refused.closing && TextOf(refused.body, "reason") == prvsly::admin::kReasonTooLarge, kName,
        "a body above the limit is 413 and the connection ends");
  Check(!rig.attempts.TooMany(kSource, kNow) && refused.HeadHas("Connection: close"), kName, "and nothing was done with the request");
  RigRequest at_the_limit = RigPost("/api/session");
  at_the_limit.declared_length = std::to_string(kBodyBytesMax);
  Check(Send(rig, at_the_limit).status != 413, kName, "a body of exactly the limit is not too large");
  RigRequest foreign = large;
  foreign.origin = "http://somewhere.else";
  const Reply other = Send(rig, foreign);
  Check(other.status == 403 && other.closing, kName, "a refusal for another reason also ends the connection, since the body is not read");
  RigRequest get;
  get.declared_length = std::to_string(kBodyBytesMax + 1);
  Check(Send(rig, get).status == 413, kName, "a GET that declares a large body is refused too");
  RigRequest taken = RigPost(prvsly::admin::kRigPathSink);
  taken.declared_length = std::to_string(kBodyBytesMax + 1);
  const Reply sunk = Send(rig, taken);
  Check(sunk.status == kStatusOk && sunk.closing && rig.routes.Sink().finishes == 1, kName,
        "a body above the limit goes to a route that takes it as it arrives, and the connection ends after its answer");
}

void TestALockedMachineRefusesSignInAndClaim() {
  Rig rig;
  rig.file.SetUnreadable(true);
  RigRequest ask;
  ask.target = "/api/session";
  const Reply state = Send(rig, ask);
  Check(TrueIn(state.body, "locked") && !TrueIn(state.body, "claimed"), kName, "a machine whose password file cannot be read says it is locked");
  const Reply sign_in = Send(rig, RigPost("/api/session", PasswordBody(kThePassword)));
  Check(sign_in.status == 503 && TextOf(sign_in.body, "reason") == prvsly::admin::kReasonPasswordUnreadable, kName, "signing in is refused with 503 and not 403");
  const Reply claim = Send(rig, RigPost("/api/password", PasswordBody(kThePassword)));
  Check(claim.status == 503 && TextOf(claim.body, "reason") == prvsly::admin::kReasonPasswordUnreadable, kName, "and so is choosing a password, which anybody could do otherwise");
  Check(!rig.attempts.TooMany(kSource, kNow), kName, "a locked machine counts no wrong answers");
  Rig garbled;
  garbled.file.Put("not a stored hash");
  Check(Send(garbled, RigPost("/api/session", PasswordBody(kThePassword))).status == 503 && Send(garbled, RigPost("/api/password", PasswordBody(kThePassword))).status == 503, kName,
        "a file that is no stored hash locks the machine as well");
}

void TestARandomnessThatFailsRefusesSignInAndClaim() {
  for (const RandomMode mode : {RandomMode::kFailing, RandomMode::kStuck}) {
    Rig rig(RigOptions{.random = mode});
    rig.Claim(kThePassword);
    const Reply sign_in = Send(rig, RigPost("/api/session", PasswordBody(kThePassword)));
    Check(sign_in.status == 503 && TextOf(sign_in.body, "reason") == prvsly::admin::kReasonNoRandomness && sign_in.Session().empty(), kName,
          "a source of randomness that does not work refuses to sign in, also with the right password");
    Check(Send(rig, RigPost("/api/password", PasswordBody(kAnotherPassword), CookieOf(rig.OpenSession()))).status == 503 && rig.password.Matches(kThePassword), kName,
          "and to choose a password, which stays as it was");
    Check(Send(rig, RigRequest{}).status == 200, kName, "reading still works");
  }
}

void TestARandomnessThatFailsLaterChangesNothing() {
  Rig rig;
  rig.Claim(kThePassword);
  const std::string session = rig.OpenSession();
  rig.platform.SetRandom(RandomMode::kFailing);
  const Reply sign_in = Send(rig, RigPost("/api/session", PasswordBody(kThePassword)));
  Check(sign_in.status == 503 && TextOf(sign_in.body, "reason") == prvsly::admin::kReasonNoRandomness && sign_in.Session().empty(), kName,
        "a right password gets no session when none can be drawn");
  const Reply choose = Send(rig, RigPost("/api/password", PasswordBody(kAnotherPassword), CookieOf(session)));
  Check(choose.status == 503 && TextOf(choose.body, "reason") == prvsly::admin::kReasonNoRandomness && rig.password.Matches(kThePassword), kName,
        "a new password is not taken when no salt can be drawn, and the old one stands");
  Check(rig.sessions.Holds(session, kNow), kName, "and nobody is signed out");
}

void TestAMachineWithNowhereToKeepAPassword() {
  Rig rig(RigOptions{.has_password = false});
  const Reply claim = Send(rig, RigPost("/api/password", PasswordBody(kThePassword)));
  Check(claim.status == 503 && TextOf(claim.body, "reason") == prvsly::admin::kReasonNowhereToKeep, kName, "a machine with nowhere to keep a password refuses to take one");
  Check(Send(rig, RigPost("/api/session", PasswordBody(kThePassword))).status == 403, kName, "and refuses every sign in as a wrong password");
  RigRequest ask;
  ask.target = "/api/session";
  Check(!TrueIn(Send(rig, ask).body, "claimed"), kName, "and says it is not claimed");
}

void TestAPasswordThatCannotBeWritten() {
  Rig rig;
  rig.Claim(kThePassword);
  const std::string session = SignIn(rig);
  rig.file.SetFailingToReplace(true);
  const Reply reply = Send(rig, RigPost("/api/password", PasswordBody(kAnotherPassword), CookieOf(session)));
  Check(reply.status == 503 && TextOf(reply.body, "reason") == prvsly::admin::kReasonCannotBeKept, kName, "a password that cannot be written is 503");
  Check(rig.password.Matches(kThePassword) && rig.sessions.Holds(session, kNow), kName, "the old password stands and nobody was signed out");
}

void TestRestartsTheAdminAsksForLeaveItOn() {
  Rig rig;
  prvsly::admin::MemoryStartsFile starts;
  prvsly::admin::Frame frame(rig.platform, &rig.password, rig.sessions, rig.attempts, rig.route_sets, &starts);
  for (int boot = 0; boot < 3; ++boot) {
    Check(starts.Boot(), kName, "the admin starts at this boot");
    frame.Power(boot % 2 == 0 ? prvsly::admin::PowerAction::kRestart : prvsly::admin::PowerAction::kRestartAtOnce);
    Check(starts.written == "starts=0\n", kName, "a restart the admin asks for ends the boot cleanly: the count is cleared before it");
  }
  Check(starts.Boot() && rig.platform.Powered().size() == 3, kName, "so restarts in a row never switch the admin off, and each still reaches the machine");
}

void TestTheFirstRequestIsCountedBeforeItIsAnswered() {
  Rig rig;
  prvsly::admin::MemoryStartsFile starts;
  starts.Boot();
  prvsly::admin::StartProof proof(starts, 0);
  static_cast<void>(proof.Step(prvsly::admin::kProofSeconds));
  rig.frame.emplace(rig.platform, &rig.password, rig.sessions, rig.attempts, rig.route_sets, &starts, nullptr, &proof);
  RigRequest health;
  health.target = "/api/health";
  Check(Send(rig, health).status == 200 && starts.written == "starts=1\n", kName, "the first request after a proven start is counted like a start");
}

/** @brief A check of the kernel the firmware would start, whose answer a test sets. */
class FixedStartCheck final : public prvsly::admin::StartCheck {
public:
  bool startable = true;  ///< What `KernelStartable()` answers; `true` by default.
  int asked = 0;          ///< How often it was asked; `0` at the start.

  /** @brief Whether the kernel the firmware would start is there and whole. @return `startable`. */
  bool KernelStartable() override {
    ++asked;
    return startable;
  }
};

void TestARestartIsRefusedWithoutAKernelThatStarts() {
  auto made = std::make_unique<FixedStartCheck>();
  FixedStartCheck &check = *made;
  const std::unique_ptr<prvsly::admin::StartCheck> owner = std::move(made);  // Ends through the interface, as an owner of any check would end it, and after the frame.
  Rig rig;
  check.startable = false;
  rig.frame.emplace(rig.platform, &rig.password, rig.sessions, rig.attempts, rig.route_sets, nullptr, &check);
  const std::string session = rig.OpenSession();
  const RigSent refused = SendThrough(rig, RigPost("/api/reboot", {}, CookieOf(session)));
  Check(refused.reply.status == 409 && TextOf(refused.reply.body, "reason") == prvsly::admin::kReasonKernelNotStartable && !refused.power.has_value() && check.asked == 1, kName,
        "a restart is refused while the place config.txt names holds no kernel of the expected digest, and the machine is not asked to go down");
  check.startable = true;
  const RigSent allowed = SendThrough(rig, RigPost("/api/reboot", {}, CookieOf(session)));
  Check(allowed.reply.status == 200 && allowed.power == prvsly::admin::PowerAction::kRestart, kName, "with a kernel that starts there, the restart goes ahead");
}

void TestRoutesOfAnotherSetAreServed() {
  Rig rig;
  rig.Claim(kThePassword);
  RigRequest file;
  file.target = std::string(prvsly::admin::kRigPathBig);
  const Reply served = Send(rig, file);
  Check(served.status == 200 && served.HeadHas("Content-Length: " + std::to_string(prvsly::admin::kRigBigBytes)) && served.HeadHas("Content-Type: application/octet-stream"), kName,
        "a route of another set is served without a session when it is public, with the length of its source");
  Check(served.HeadHas("Cache-Control: no-cache") && !served.HeadHas("no-store") && served.HeadHas("ETag: \"v1\""), kName, "and with the cache control and the field the route set");
  RigRequest same;
  same.target = std::string(prvsly::admin::kRigPathSame);
  const Reply not_modified = Send(rig, same);
  Check(not_modified.status == 304 && not_modified.HeadHas("ETag: \"v1\"") && !not_modified.HeadHas("Content-Length") && !not_modified.HeadHas("\r\nContent-Type:"), kName,
        "a file the browser holds is 304 with its tag and no length");
  RigRequest unknown;
  unknown.target = "/files/nowhere";
  Check(Send(rig, unknown).status == 404 && rig.routes.Handled() == 2, kName, "a route no set has is 404 and no set is asked to answer it");
}

void TestARouteThatNeedsASession() {
  Rig rig;
  rig.Claim(kThePassword);
  RigRequest get;
  get.target = std::string(prvsly::admin::kRigPathSecret);
  const Reply refused = Send(rig, get);
  Check(refused.status == 403 && TextOf(refused.body, "reason") == prvsly::admin::kReasonPasswordRequired && rig.routes.Handled() == 0, kName,
        "a GET that needs a session is refused before the set sees it");
  get.cookie = CookieOf(rig.OpenSession());
  Check(Send(rig, get).status == 200 && rig.routes.Handled() == 1, kName, "and is answered with one");
  Check(Send(rig, RigPost(prvsly::admin::kRigPathSecret)).status == 403 && rig.routes.Handled() == 1, kName, "so is a POST");
  Check(Send(rig, RigPost(prvsly::admin::kRigPathSecret, {}, CookieOf(rig.OpenSession()))).status == 200 && rig.routes.Handled() == 2, kName, "and is answered with a session");
  Check(Send(rig, RigPost(prvsly::admin::kRigPathBig, {}, CookieOf(rig.OpenSession()))).status == 404 && rig.routes.Handled() == 2, kName,
        "a POST to a route the set has only for GET finds no route");
  Check(Send(rig, RigPost(prvsly::admin::kRigPathBig)).status == 403, kName, "and says nothing about it to a browser without a session");
}

/** @brief A route by its method and its path, which `TestServesAsHandleAnswers()` asks the frame about and sends a request for. */
struct AskedRoute {
  prvsly::http::Method method = prvsly::http::Method::kGet;  ///< The method; `GET` by default.
  std::string_view path{};                                    ///< The path without a query; empty by default.
};

/** @brief `Frame::Serves()` names the frame's own routes and those of its sets, each with its method only. */
void TestTheFrameSaysWhichRoutesItServes() {
  using prvsly::http::Method;
  Rig rig;
  const prvsly::admin::Frame &frame = *rig.frame;
  Check(frame.Serves(Method::kGet, "/api/health") && frame.Serves(Method::kGet, "/api/session"), kName, "the frame says it serves the routes it reads itself");
  Check(frame.Serves(Method::kPost, "/api/session") && frame.Serves(Method::kPost, "/api/session/end") && frame.Serves(Method::kPost, "/api/password"), kName,
        "and the routes about the session and the password");
  Check(frame.Serves(Method::kGet, prvsly::admin::kRigPathBig) && frame.Serves(Method::kPost, prvsly::admin::kRigPathSecret) && frame.Serves(Method::kGet, "/api/status"), kName,
        "and every route of the sets it holds");
  Check(!frame.Serves(Method::kPost, "/api/health") && !frame.Serves(Method::kGet, "/api/password") && !frame.Serves(Method::kPost, prvsly::admin::kRigPathBig), kName,
        "but none with a method its route does not take");
  Check(!frame.Serves(Method::kGet, "/api/nowhere") && !frame.Serves(Method::kPost, "/api/nowhere"), kName, "and no route nobody has");
}

/** @brief `Frame::Serves()` and `Frame::Handle()` agree: a route the frame says it serves is never answered as one nobody has, and every other is. */
void TestServesAsHandleAnswers() {
  using prvsly::http::Method;
  Rig rig;
  rig.Claim(kThePassword);
  const std::array<AskedRoute, 12> asked{{
      {Method::kGet, "/api/health"},
      {Method::kGet, "/api/session"},
      {Method::kPost, "/api/session"},
      {Method::kPost, "/api/password"},
      {Method::kPost, "/api/session/end"},
      {Method::kGet, prvsly::admin::kRigPathBig},
      {Method::kPost, prvsly::admin::kRigPathSecret},
      {Method::kGet, "/api/status"},
      {Method::kPost, "/api/health"},
      {Method::kGet, "/api/password"},
      {Method::kGet, "/api/nowhere"},
      {Method::kPost, "/api/nowhere"},
  }};
  for (const AskedRoute &route : asked) {
    const std::string cookie = CookieOf(rig.OpenSession());
    RigRequest request = route.method == Method::kPost ? RigPost(route.path, {}, cookie) : RigRequest{};
    if (route.method == Method::kGet) {
      request.target = std::string(route.path);
      request.cookie = cookie;
    }
    const Reply reply = Send(rig, request);
    const bool nobody_has = reply.status == 404 && TextOf(reply.body, "reason") == prvsly::admin::kReasonNotFound;
    Check(rig.frame->Serves(route.method, route.path) == !nobody_has, kName, "the frame says it serves exactly the routes a signed-in browser does not find missing");
  }
}

void TestTheStatusOfTheMachine() {
  Rig rig;
  rig.Claim(kThePassword);
  RigRequest get;
  get.target = "/api/status";
  Check(Send(rig, get).status == 403, kName, "the status of the machine needs a session");
  get.cookie = CookieOf(rig.OpenSession());
  const Reply status = Send(rig, get);
  Check(status.status == 200 && TextOf(status.body, "model") == "Test Machine" && TextOf(status.body, "commit") == "abc1234", kName, "and gives the model and the commit of the build");
  Check(TextOf(status.body, "boot") == prvsly::admin::FixedPlatform::kBoot && TrueIn(status.body, "test_build"), kName, "the boot the machine is in, and whether the build is a test build");
  Check(status.body.find("\"uptime_secs\"") == std::string::npos, kName, "and not the board's uptime, which is not the page's and goes to GET /api/pi");
  rig.platform.SetBoot({});
  Check(Send(rig, get).body.find("\"boot\":null") != std::string::npos, kName, "a machine that names no boot answers null");
}

/** @brief A part of the status that says one thing. */
class TestPart final : public prvsly::admin::StatusPart {
public:
  /** @brief Writes `"from_a_part": true`. @param body The writer, inside the status. */
  void WriteStatus(prvsly::json::Writer &body) const override {
    body.Key("from_a_part");
    body.Bool(true);
  }
};

void TestTheStatusCarriesItsParts() {
  Rig rig;
  const TestPart part;
  const std::array<const prvsly::admin::StatusPart *, 1> parts{&part};
  prvsly::admin::MachineRoutes machine(rig.platform, parts);
  rig.route_sets.at(1) = &machine;
  RigRequest get;
  get.target = "/api/status";
  get.cookie = CookieOf(rig.OpenSession());
  const Reply status = Send(rig, get);
  Check(status.status == 200 && TextOf(status.body, "model") == "Test Machine" && TrueIn(status.body, "from_a_part"), kName, "the status carries what its parts add after the machine's facts");
}

void TestTheRebootAsksForARestartAfterItsAnswer() {
  Rig rig;
  rig.Claim(kThePassword);
  Check(Send(rig, RigPost("/api/reboot")).status == 403, kName, "a reboot needs a session");
  RigRequest reboot = RigPost("/api/reboot", {}, CookieOf(rig.OpenSession()));
  const Reply answered = Send(rig, reboot);
  Check(answered.status == 200 && TrueIn(answered.body, "ok") && answered.closing, kName, "a reboot is answered and ends the connection");
  Check(rig.platform.Powered().empty(), kName, "the frame leaves the restart to the server, which does it once the answer is out");
  RigRequest get = reboot;
  get.method = "GET";
  get.origin.clear();
  Check(Send(rig, get).status == 404, kName, "a reboot is not a GET");
}

void TestTheUpdateHasNoSource() {
  Rig rig;
  rig.Claim(kThePassword);
  RigRequest update;
  update.target = "/api/update";
  RigRequest updates;
  updates.target = "/api/updates";
  for (const RigRequest &get : {update, updates}) {
    const Reply refused = Send(rig, get);
    Check(refused.status == 403 && TextOf(refused.body, "reason") == prvsly::admin::kReasonPasswordRequired, kName, "what the update says needs a session, as the status does");
  }
  const std::string cookie = CookieOf(rig.OpenSession());
  update.cookie = cookie;
  updates.cookie = cookie;
  const Reply told = Send(rig, update);
  Check(told.status == 200 && TextOf(told.body, "reason") == prvsly::admin::kReasonUpdateNoSource, kName, "the update says it has no source");
  Check(TextOf(told.body, "installed") == "abc1234" && told.body.find("\"published\":null") != std::string::npos && !TrueIn(told.body, "newer") &&
            told.body.find("\"progress\":null") != std::string::npos,
        kName, "with the build that runs, no release, nothing newer and no run, the members the page reads");
  update.target = "/api/update?check=1";
  Check(Send(rig, update).body == told.body, kName, "asking it to look again changes nothing, since there is nowhere to look");
  const Reply mode = Send(rig, updates);
  Check(mode.status == 200 && TextOf(mode.body, "reason") == prvsly::admin::kReasonUpdateNoSource && mode.body.find("\"automatic\":false") != std::string::npos, kName,
        "and it does not look on its own");
}

void TestTheChecksComeBeforeTheRoutes() {
  Rig rig;
  RigRequest foreign_host;
  foreign_host.target = std::string(prvsly::admin::kRigPathBig);
  foreign_host.host = "evil.example:8810";
  Check(Send(rig, foreign_host).status == 421 && rig.routes.Handled() == 0, kName, "a file is not served to a name that is not this machine's");
  RigRequest foreign_page = RigPost(prvsly::admin::kRigPathSecret, {}, CookieOf(rig.OpenSession()));
  foreign_page.origin = "http://somewhere.else";
  Check(Send(rig, foreign_page).status == 403 && rig.routes.Handled() == 0, kName, "and a change from another page is refused before the set sees it");
}

void TestEverySetIsToldTheTime() {
  Rig rig;
  if (rig.frame.has_value()) {
    rig.frame->Tick(kNow);
  }
  Check(rig.routes.Ticks() == 1 && rig.streams.Ticks() == 1, kName, "the frame tells every set it holds the time, once each");
  RigRequest stream;
  stream.target = std::string(prvsly::admin::kRigPathStream);
  const Reply opened = Send(rig, stream);
  Check(opened.status == kStatusOk && opened.closing && opened.HeadHas("Content-Type: text/event-stream") && opened.body == "retry: 2000\n\n", kName,
        "a route of another set opens a stream through the frame");
  Check(rig.routes.Ticks() == 1 && rig.streams.Ticks() == 1, kName, "and a request tells no set the time");
}

void TestAHeadThatWasRefused() {
  std::array<char, kBodyBuffer> body_buffer{};
  Answer answer(body_buffer);
  prvsly::admin::RefuseHead(prvsly::http::kStatusUriTooLong, answer);
  Check(answer.Status() == prvsly::http::kStatusUriTooLong && answer.Closing() && answer.Reason() == prvsly::admin::kReasonUnreadable, kName,
        "a head the parser refused is answered with its status and ends the connection");
}

}  // namespace

void TestTheRigReadsWhatIsNotThere() {
  Check(ReadReply("").status == 0 && ReadReply("HTTP/1.1 200 OK").body.empty(), kName, "bytes without a whole head are no reply");
  Check(TextOf("not json", "key").empty() && TextOf(R"({"other":"x"})", "key").empty(), kName, "a text that is not there is empty");
  Check(!TrueIn("not json", "key") && !TrueIn(R"({"key":false})", "key"), kName, "a boolean that is not true is false");
  Check(NumberIn("not json", "key") == -1 && NumberIn(R"({"key":"x"})", "key") == -1, kName, "a number that is not there is -1");
}

int main() {
  TestReadingNeedsNoPassword();
  TestEveryAnswerIsNotCached();
  TestChangingNeedsASession();
  TestSessionRouteSaysWhatTheMachineIs();
  TestTheRightPasswordOpensASession();
  TestAWrongPasswordOpensNothing();
  TestAGuessingSourceIsStopped();
  TestTheRightPasswordForgetsGuesses();
  TestSigningOut();
  TestAnUnclaimedMachineTakesAPasswordWithTheCodeOnItsScreen();
  TestAClaimWithoutTheCodeIsRefused();
  TestGuessingTheCodeIsStopped();
  TestAClaimedMachineShowsNoCode();
  TestAClaimedMachineTakesOneOnlyFromASignedInBrowser();
  TestANewPasswordSignsEveryOtherBrowserOut();
  TestWhatIsNoPasswordIsRefused();
  TestABodyThatCannotBeReadIsRefused();
  TestAPostFromAnotherPageIsRefused();
  TestAHostThatIsNotThisMachineIsRefused();
  TestABodyThatIsTooLargeIsRefused();
  TestALockedMachineRefusesSignInAndClaim();
  TestARandomnessThatFailsRefusesSignInAndClaim();
  TestARandomnessThatFailsLaterChangesNothing();
  TestAMachineWithNowhereToKeepAPassword();
  TestAPasswordThatCannotBeWritten();
  TestRestartsTheAdminAsksForLeaveItOn();
  TestTheFirstRequestIsCountedBeforeItIsAnswered();
  TestARestartIsRefusedWithoutAKernelThatStarts();
  TestRoutesOfAnotherSetAreServed();
  TestARouteThatNeedsASession();
  TestTheFrameSaysWhichRoutesItServes();
  TestServesAsHandleAnswers();
  TestTheStatusOfTheMachine();
  TestTheStatusCarriesItsParts();
  TestTheRebootAsksForARestartAfterItsAnswer();
  TestTheUpdateHasNoSource();
  TestTheChecksComeBeforeTheRoutes();
  TestEverySetIsToldTheTime();
  TestAHeadThatWasRefused();
  TestTheRigReadsWhatIsNotThere();
  return prvsly::test::Finish();
}
