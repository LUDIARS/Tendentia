// Domain: native-foundation
#include "support/concepts.h"
#include "testing.h"

#include <memory>

using tendentia::support::Error;
using tendentia::support::ExpectedValue;

static_assert(ExpectedValue<int>);
static_assert(ExpectedValue<bool>);
static_assert(ExpectedValue<const char*>);
static_assert(ExpectedValue<std::unique_ptr<int>>);
static_assert(!ExpectedValue<int&>);
static_assert(!ExpectedValue<void>);
static_assert(!ExpectedValue<int[3]>);
static_assert(!ExpectedValue<Error>);

TENDENTIA_TEST("条件はコンパイルのときに確かめる") { TENDENTIA_CHECK(ExpectedValue<int>); }
