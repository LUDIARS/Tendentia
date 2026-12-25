// Domain: service-runtime
#pragma once
// ログインに要るもの一式。サービスに 1 つ
#include "login/cernere_client.h"
#include "login/login_config.h"
#include "login/pending_logins.h"
#include "login/sessions.h"

#include <utility>

namespace tendentia::login {

struct LoginService {
    explicit LoginService(LoginConfig written)
        : config(std::move(written)), client(config), sessions(client) {}
    LoginService(const LoginService&) = delete;
    LoginService& operator=(const LoginService&) = delete;
    ~LoginService() = default;

    const LoginConfig config;
    CernereClient client;
    Sessions sessions;
    PendingLogins pending;
};

} // namespace tendentia::login
