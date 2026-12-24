// Domain: service-runtime
#pragma once
// tendentia.db の表と索引。文は Node 版 (src/runtime/db.ts, src/trend/schema.ts) と 1
// 文字も変えない
//   sqlite_schema に残るので、Node 版と C++ 版の DB を見比べられる。何度呼んでも同じ結果になる
#include <lapilli/sqlite.hpp>

namespace tendentia::store {

void ensure_schema(lapilli::sqlite::Database& database);

} // namespace tendentia::store
