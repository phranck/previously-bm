/**
 * @file origin_test.cpp
 * @brief Tests which `Host` names this machine and which `Origin` is its own page (`origin.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/origin.hpp"
#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::admin::FromThisPage;
using prvsly::admin::NamesThisMachine;
using prvsly::test::Check;

constexpr const char *kName = "origin";
constexpr std::string_view kHostname = "next5";

void TestAddresses() {
  Check(NamesThisMachine("127.0.0.1:8810", kHostname), kName, "an IPv4 address with a port");
  Check(NamesThisMachine("192.168.1.20", kHostname), kName, "an IPv4 address without one");
  Check(NamesThisMachine("[::1]:8810", kHostname), kName, "an IPv6 address in brackets with a port");
  Check(NamesThisMachine("[fe80::2]", kHostname), kName, "an IPv6 address in brackets without one");
  Check(!NamesThisMachine("::1", kHostname) && !NamesThisMachine("[::1", kHostname) && !NamesThisMachine("[evil.example]", kHostname), kName,
        "an IPv6 address without brackets, brackets left open, brackets round a name");
  Check(!NamesThisMachine("300.1.1.1", kHostname), kName, "numbers that are no address are a name that is none of ours");
}

void TestNames() {
  Check(NamesThisMachine("localhost:8810", kHostname) && NamesThisMachine("LocalHost", kHostname), kName, "localhost in any case");
  Check(NamesThisMachine("next5", kHostname) && NamesThisMachine("NEXT5", kHostname), kName, "the hostname in any case");
  Check(NamesThisMachine("next5.local:8810", kHostname) && NamesThisMachine("NEXT5.LOCAL", kHostname), kName, "the hostname under .local in any case");
  Check(!NamesThisMachine("evil.example:8810", kHostname) && !NamesThisMachine("next5.lokal", kHostname), kName,
        "another name, also one as long as the hostname under .local");
  Check(!NamesThisMachine("next5.evil.example", kHostname) && !NamesThisMachine("next5.local.evil.example", kHostname), kName,
        "this machine's name inside another name");
  Check(!NamesThisMachine("", kHostname) && !NamesThisMachine(":8810", kHostname), kName, "no name");
  Check(!NamesThisMachine("localhost.", kHostname) && !NamesThisMachine("next5.", kHostname), kName, "a name with a dot at its end is another name");
}

void TestDomainOfTheHostname() {
  constexpr std::string_view kQualified = "next5.fritz.box";
  Check(NamesThisMachine("next5.fritz.box:8810", kQualified), kName, "the hostname with the domain the network gave it");
  Check(NamesThisMachine("next5.local", kQualified) && NamesThisMachine("next5", kQualified), kName, "its short name and the short name under .local");
  Check(!NamesThisMachine("other.fritz.box", kQualified), kName, "another name in the same domain");
  Check(!NamesThisMachine("next5.attacker.example", kQualified) && !NamesThisMachine("fritz.box", kQualified) && !NamesThisMachine("next5.fritz.box.attacker.example", kQualified),
        kName, "the short name under another domain, the domain alone, and the qualified name under another domain");
}

void TestNoHostname() {
  Check(NamesThisMachine("localhost", "") && NamesThisMachine("10.0.0.2", ""), kName, "without a hostname localhost and addresses still name this machine");
  Check(!NamesThisMachine(".local", "") && !NamesThisMachine("local", "") && !NamesThisMachine("x", ""), kName,
        "without a hostname no other name does, and .local alone is no name");
}

void TestPorts() {
  Check(NamesThisMachine("localhost:1", kHostname) && NamesThisMachine("localhost:65535", kHostname), kName, "the ports from 1 to 65535");
  Check(!NamesThisMachine("localhost:", kHostname) && !NamesThisMachine("localhost:80a", kHostname) && !NamesThisMachine("localhost:65536", kHostname) &&
            !NamesThisMachine("localhost:-1", kHostname) && !NamesThisMachine("localhost:80:80", kHostname),
        kName, "an empty port, a port with a letter, above 65535, with a sign, or two");
  Check(!NamesThisMachine("localhost:0", kHostname) && !NamesThisMachine("localhost:000080", kHostname), kName, "port 0, and a port of more than five digits");
  Check(!NamesThisMachine("[::1]:", kHostname) && !NamesThisMachine("[::1]x", kHostname) && !NamesThisMachine("[::1]x80", kHostname) &&
            !NamesThisMachine("[::1]:80:80", kHostname),
        kName, "a bad port after brackets");
}

void TestOddHosts() {
  Check(!NamesThisMachine("user@localhost", kHostname) && !NamesThisMachine("localhost/", kHostname) && !NamesThisMachine("local host", kHostname), kName,
        "a user, a path or a blank in the host");
  Check(!NamesThisMachine(" localhost", kHostname) && !NamesThisMachine("localhost ", kHostname), kName, "blanks round the host");
}

void TestFromThisPage() {
  Check(FromThisPage("http://192.168.1.20:8810", "192.168.1.20:8810"), kName, "the origin that is the host");
  Check(FromThisPage("http://localhost:8810", "LOCALHOST:8810"), kName, "a host name means the same in any case");
  Check(!FromThisPage("", "localhost"), kName, "no origin");
  Check(!FromThisPage("null", "localhost"), kName, "an origin of null");
  Check(!FromThisPage("http://somewhere.else", "localhost"), kName, "another host");
  Check(!FromThisPage("https://localhost", "localhost") && !FromThisPage("file://localhost", "localhost"), kName, "another scheme, also one as long as http");
  Check(!FromThisPage("http://localhost:8810", "localhost"), kName, "another port");
  Check(!FromThisPage("http://localhost/", "localhost"), kName, "an origin with a path");
  Check(!FromThisPage("http://", ""), kName, "an origin and a host that are both empty");
  Check(!FromThisPage("http:/localhost", "localhost"), kName, "a scheme that is not followed by two slashes");
}

}  // namespace

int main() {
  TestAddresses();
  TestNames();
  TestDomainOfTheHostname();
  TestNoHostname();
  TestPorts();
  TestOddHosts();
  TestFromThisPage();
  return prvsly::test::Finish();
}
