// Domain: service-runtime
#include "store/connection_pool.h"

#include "store/database.h"

#include <utility>

namespace tendentia::store {

ConnectionPool::ConnectionPool(std::filesystem::path data_dir) : data_dir_(std::move(data_dir)) {}

ConnectionPool::Lease ConnectionPool::borrow() {
    {
        const std::scoped_lock lock(mutex_);
        if (!idle_.empty()) {
            Lease lease(idle_.back().release(), Return{this});
            idle_.pop_back();
            return lease;
        }
    }
    auto opened = std::make_unique<lapilli::sqlite::Database>(open_database(data_dir_));
    return {opened.release(), Return{this}};
}

void ConnectionPool::Return::operator()(lapilli::sqlite::Database* database) const {
    std::unique_ptr<lapilli::sqlite::Database> returned(database);
    const std::scoped_lock lock(pool->mutex_);
    pool->idle_.push_back(std::move(returned));
}

} // namespace tendentia::store
