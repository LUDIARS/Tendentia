// Domain: service-runtime
#include "store/database.h"

#include "store/schema.h"
#include "support/path_text.h"

namespace tendentia::store {

lapilli::sqlite::Database open_database(const std::filesystem::path& data_dir) {
    std::filesystem::create_directories(data_dir);
    lapilli::sqlite::OpenOptions options;
    options.create = true;
    options.wal = true;
    options.foreign_keys = true;
    lapilli::sqlite::Database database =
        lapilli::sqlite::Database::open(support::utf8_from_path(data_dir / kDatabaseFile), options);
    ensure_schema(database);
    return database;
}

} // namespace tendentia::store
