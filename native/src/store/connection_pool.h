// Domain: service-runtime
#pragma once
// HTTP の要求が 1 つずつ借りる接続。lapilli::sqlite::Database は 1 つのスレッドでしか使えないので、
// 使っている間は 1 つの要求だけが持つ
// Thread-safety: thread-safe (借りた接続は、借りたスレッドだけで使う)
#include <lapilli/sqlite.hpp>

#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

namespace tendentia::store {

class ConnectionPool {
public:
    explicit ConnectionPool(std::filesystem::path data_dir);
    ConnectionPool(const ConnectionPool&) = delete;
    ConnectionPool& operator=(const ConnectionPool&) = delete;
    ~ConnectionPool() = default; // 借りられた接続がすべて返ってから

    struct Return {
        ConnectionPool* pool;
        void operator()(lapilli::sqlite::Database* database) const;
    };
    using Lease = std::unique_ptr<lapilli::sqlite::Database, Return>;
    // 空いている接続が無ければ、新しく開く。開けなければ例外
    [[nodiscard]] Lease borrow();

private:
    std::filesystem::path data_dir_;
    std::mutex mutex_;
    std::vector<std::unique_ptr<lapilli::sqlite::Database>> idle_;
};

} // namespace tendentia::store
