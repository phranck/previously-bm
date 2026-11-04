# core/numbers: Rounding up that can't wrap, the best fraction within limits, and a text as a whole number.

MODULES += core/numbers
core/numbers.interface := core/numbers/fraction.hpp core/numbers/rounding.hpp core/numbers/whole_number.hpp
core/numbers.sources := 
core/numbers.depends := 
core/numbers.test_depends := core/testing
core/numbers.tests := core/numbers/fraction_test core/numbers/rounding_test core/numbers/whole_number_test
core/numbers/fraction_test.sources := core/numbers/fraction_test.cpp
core/numbers/rounding_test.sources := core/numbers/rounding_test.cpp
core/numbers/whole_number_test.sources := core/numbers/whole_number_test.cpp
