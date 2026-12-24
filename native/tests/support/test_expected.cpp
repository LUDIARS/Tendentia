// Domain: native-foundation
#include "support/expected.h"
#include "testing.h"

#include <memory>
#include <string>

using tendentia::support::Expected;
using tendentia::support::failure;

TENDENTIA_TEST("値か、理由のどちらかを持つ") {
    const Expected<int> value = 3;
    TENDENTIA_CHECK(value.has_value());
    TENDENTIA_CHECK(*value == 3);
    const Expected<int> none = failure("だめ");
    TENDENTIA_CHECK(!none);
    TENDENTIA_CHECK_TEXT(none.error().message, "だめ");
}

TENDENTIA_TEST("写せない値は、取り出して渡せる") {
    Expected<std::unique_ptr<int>> boxed = std::make_unique<int>(7);
    const std::unique_ptr<int> taken = std::move(boxed).value();
    TENDENTIA_CHECK(taken && *taken == 7);
}
