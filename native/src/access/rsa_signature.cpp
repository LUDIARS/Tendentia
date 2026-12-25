// Domain: service-runtime
#include "access/rsa_signature.h"

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <portus/crypto.hpp>

#include <string>

namespace tendentia::access {
namespace {

template <auto Free>
struct FreeWith {
    template <class T>
    void operator()(T* value) const {
        Free(value);
    }
};

using Number = std::unique_ptr<BIGNUM, FreeWith<BN_free>>;
using ParamBuilder = std::unique_ptr<OSSL_PARAM_BLD, FreeWith<OSSL_PARAM_BLD_free>>;
using Params = std::unique_ptr<OSSL_PARAM, FreeWith<OSSL_PARAM_free>>;
using KeyContext = std::unique_ptr<EVP_PKEY_CTX, FreeWith<EVP_PKEY_CTX_free>>;
using DigestContext = std::unique_ptr<EVP_MD_CTX, FreeWith<EVP_MD_CTX_free>>;

const unsigned char* bytes_of(std::string_view text) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): OpenSSL のバイト列 (§C2.5)
    return reinterpret_cast<const unsigned char*>(text.data());
}

Number read_number(const portus::Json& text) {
    std::string bytes;
    constexpr std::size_t kMaxBytes = 2048; // 16384 ビット。実際の鍵は 2048 か 4096 ビット
    if (!portus::base64url_decode_strict(text.as_string(), bytes) || bytes.empty() ||
        bytes.size() > kMaxBytes) {
        return nullptr;
    }
    return Number(BN_bin2bn(bytes_of(bytes), static_cast<int>(bytes.size()), nullptr));
}

} // namespace

std::shared_ptr<EVP_PKEY> read_rsa_key(const portus::Json& jwk) {
    const Number modulus = read_number(jwk.at("n"));
    const Number exponent = read_number(jwk.at("e"));
    const ParamBuilder builder(OSSL_PARAM_BLD_new());
    const KeyContext context(EVP_PKEY_CTX_new_from_name(nullptr, "RSA", nullptr));
    if (!modulus || !exponent || !builder || !context ||
        OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_N, modulus.get()) != 1 ||
        OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_E, exponent.get()) != 1 ||
        EVP_PKEY_fromdata_init(context.get()) != 1) {
        return nullptr;
    }
    const Params params(OSSL_PARAM_BLD_to_param(builder.get()));
    EVP_PKEY* key = nullptr;
    if (!params || EVP_PKEY_fromdata(context.get(), &key, EVP_PKEY_PUBLIC_KEY, params.get()) != 1) {
        return nullptr;
    }
    return {key, EVP_PKEY_free};
}

bool verify_rs256(EVP_PKEY& key, std::string_view message, std::string_view signature) {
    const DigestContext context(EVP_MD_CTX_new());
    return context &&
           EVP_DigestVerifyInit(context.get(), nullptr, EVP_sha256(), nullptr, &key) == 1 &&
           EVP_DigestVerify(context.get(), bytes_of(signature), signature.size(), bytes_of(message),
                            message.size()) == 1;
}

} // namespace tendentia::access
