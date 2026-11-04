# core/mdns: Multicast DNS for a host's address: its messages, and the responder's schedule of what to send when.

MODULES += core/mdns
core/mdns.interface := core/mdns/message.hpp core/mdns/responder.hpp
core/mdns.sources := core/mdns/message.cpp core/mdns/responder.cpp
core/mdns.depends := core/text
core/mdns.test_depends := core/testing
core/mdns.tests := core/mdns/message_test core/mdns/responder_test
core/mdns/message_test.sources := core/mdns/message_test.cpp core/mdns/message.cpp core/text/any_case.cpp
core/mdns/responder_test.sources := core/mdns/responder_test.cpp core/mdns/message.cpp core/mdns/responder.cpp core/text/text_line.cpp core/text/any_case.cpp
