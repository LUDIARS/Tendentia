// Domain: service-runtime
#pragma once
// RSA の公開鍵 (JWK) と RS256 の署名の確かめ。計算は OpenSSL が行う
#include <portus/json.hpp>

#include <memory>
#include <string_view>

using EVP_PKEY = struct evp_pkey_st;

namespace tendentia::access {

// 壊れた鍵なら nullptr
[[nodiscard]] std::shared_ptr<EVP_PKEY> read_rsa_key(const portus::Json& jwk);
[[nodiscard]] bool verify_rs256(EVP_PKEY& key, std::string_view message,
                                std::string_view signature);

} // namespace tendentia::access
