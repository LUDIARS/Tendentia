# native/ の依存。取得するものはすべて、コミットか SHA-256 で固定する
#   - Lorica / Portus / Lapilli: リポの submodule (lib/*)
#   - SQLite 3.53.4: Node 版 (better-sqlite3 13.0.3) が同梱するものと同じ実体。静的にリンクする
#     手元の展開先を使うときは -DFETCHCONTENT_SOURCE_DIR_TENDENTIA_SQLITE=<better-sqlite3 の展開先>
include_guard(GLOBAL)
include(FetchContent)

get_filename_component(tendentia_lib "${CMAKE_CURRENT_LIST_DIR}/../../lib" ABSOLUTE)
foreach(check IN ITEMS lorica/CMakeLists.txt portus/cpp/CMakeLists.txt lapilli/cpp/sqlite/CMakeLists.txt lapilli/native/CMakeLists.txt)
  if(NOT EXISTS "${tendentia_lib}/${check}")
    message(FATAL_ERROR "lib/${check} がありません。`git submodule update --init lib/portus lib/lapilli lib/lorica` を実行してください")
  endif()
endforeach()

# --- Lorica ------------------------------------------------------------------------------------
# Portus と Lapilli は find_package(Lorica) で探すので、submodule を指す FetchContent で答える
set(LORICA_BUILD_PROTECTION OFF CACHE BOOL "" FORCE)
set(LORICA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(Lorica SOURCE_DIR "${tendentia_lib}/lorica" OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(Lorica)

# --- SQLite ------------------------------------------------------------------------------------
FetchContent_Declare(tendentia_sqlite
  URL https://registry.npmjs.org/better-sqlite3/-/better-sqlite3-13.0.3.tgz
  URL_HASH SHA256=77e0513dc1a469fb3bceec4c7fb5ad3f403109787eda05be047ec17fd56868cb
  SOURCE_SUBDIR tendentia-no-build)
FetchContent_MakeAvailable(tendentia_sqlite)
add_library(tendentia_sqlite STATIC "${tendentia_sqlite_SOURCE_DIR}/deps/sqlite3/sqlite3.c")
target_include_directories(tendentia_sqlite SYSTEM PUBLIC "${tendentia_sqlite_SOURCE_DIR}/deps/sqlite3")
# 定義は better-sqlite3 の deps/defines.gypi と同じ (Node 版と同じ振る舞い)。拡張は読み込まないので口を閉じる
target_compile_definitions(tendentia_sqlite PRIVATE
  HAVE_INT16_T=1 HAVE_INT32_T=1 HAVE_INT8_T=1 HAVE_STDINT_H=1 HAVE_UINT16_T=1 HAVE_UINT32_T=1 HAVE_UINT8_T=1
  SQLITE_DEFAULT_CACHE_SIZE=-16000 SQLITE_DEFAULT_FOREIGN_KEYS=1 SQLITE_DEFAULT_MEMSTATUS=0
  SQLITE_DEFAULT_WAL_SYNCHRONOUS=1 SQLITE_DQS=0 SQLITE_ENABLE_COLUMN_METADATA SQLITE_ENABLE_DBSTAT_VTAB
  SQLITE_ENABLE_DESERIALIZE SQLITE_ENABLE_FTS3 SQLITE_ENABLE_FTS3_PARENTHESIS SQLITE_ENABLE_FTS4
  SQLITE_ENABLE_FTS5 SQLITE_ENABLE_GEOPOLY SQLITE_ENABLE_JSON1 SQLITE_ENABLE_MATH_FUNCTIONS
  SQLITE_ENABLE_PERCENTILE SQLITE_ENABLE_RTREE SQLITE_ENABLE_STAT4 SQLITE_ENABLE_UPDATE_DELETE_LIMIT
  SQLITE_LIKE_DOESNT_MATCH_BLOBS SQLITE_OMIT_DEPRECATED SQLITE_OMIT_PROGRESS_CALLBACK SQLITE_OMIT_SHARED_CACHE
  SQLITE_OMIT_TCL_VARIABLE SQLITE_SOUNDEX SQLITE_THREADSAFE=2 SQLITE_TRACE_SIZE_LIMIT=32 SQLITE_USE_URI=0
  SQLITE_OMIT_LOAD_EXTENSION)
if(MSVC)
  target_compile_options(tendentia_sqlite PRIVATE /w)
else()
  # 第三者の C なので警告は見ない (直すのは上流)
  target_compile_options(tendentia_sqlite PRIVATE -w)
  target_link_libraries(tendentia_sqlite PUBLIC m)
endif()
find_package(Threads REQUIRED)
target_link_libraries(tendentia_sqlite PUBLIC Threads::Threads)
lorica_harden_target(tendentia_sqlite)
add_library(SQLite::SQLite3 ALIAS tendentia_sqlite)

# --- Lapilli cpp/sqlite ------------------------------------------------------------------------
# Lapilli は find_package(SQLite3) でシステムの SQLite を探すので、上のものがあると答える
file(WRITE "${CMAKE_BINARY_DIR}/find/FindSQLite3.cmake" "set(SQLite3_FOUND TRUE)\n")
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_BINARY_DIR}/find")
set(LAPILLI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LAPILLI_LORICA_DIR "${tendentia_lib}/lorica" CACHE PATH "" FORCE)
add_subdirectory("${tendentia_lib}/lapilli/cpp/sqlite" "${CMAKE_BINARY_DIR}/_deps/lapilli_sqlite" EXCLUDE_FROM_ALL)

# --- Lapilli native (one_shot) -------------------------------------------------------------------
# 契約でログイン済みの Claude CLI を起こす口。通信と暗号の部品は使わない (Portus のものがある)
set(LAPILLI_NATIVE_NET OFF CACHE BOOL "" FORCE)
set(LAPILLI_NATIVE_CRYPTO OFF CACHE BOOL "" FORCE)
set(LAPILLI_NATIVE_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${tendentia_lib}/lapilli/native" "${CMAKE_BINARY_DIR}/_deps/lapilli_native" EXCLUDE_FROM_ALL)

# --- Portus ------------------------------------------------------------------------------------
if(WIN32)
  # OpenSSL の DLL は OS に無いので、実行ファイルに含める
  set(OPENSSL_USE_STATIC_LIBS ON)
endif()
find_package(OpenSSL 3.0 REQUIRED)
set(PORTUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PORTUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(PORTUS_WITH_POSTGRES OFF CACHE STRING "" FORCE)
set(PORTUS_BUILD_WEB ON CACHE BOOL "" FORCE)
add_subdirectory("${tendentia_lib}/portus/cpp" "${CMAKE_BINARY_DIR}/_deps/portus" EXCLUDE_FROM_ALL)
