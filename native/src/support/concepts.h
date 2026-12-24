// Domain: native-foundation
#pragma once
// support の型の条件
#include <concepts>
#include <string>
#include <type_traits>

namespace tendentia::support {

struct Error {
    std::string message; // 人が読む文。Node 版の Error#message と同じ
};

// Expected に入れられる値。参照と void は持てない。失敗と見分けがつかない Error も断る
template <class T>
concept ExpectedValue =
    std::is_object_v<T> && std::move_constructible<T> && !std::same_as<T, Error>;

} // namespace tendentia::support
