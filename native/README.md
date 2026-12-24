# Tendentia の C++ 版

Node 版 (`src/`) を置き換えるための実装。順番と決まりは [spec/plan/cpp-port.md](../spec/plan/cpp-port.md)。
本番は Node 版のまま。切り替えと Node 版の削除は、持ち主の返事をもらってから行う。

```sh
git submodule update --init lib/portus lib/lapilli lib/lorica
cd native
cmake --preset verify && cmake --build --preset verify && ctest --preset verify
```

- 要るもの: CMake 3.24 以上、Ninja、OpenSSL 3、C++23 のコンパイラ (clang 19、GCC 13、MSVC)。SQLite はハッシュを決めて取得する。
- preset: `ninja-dev`、`verify` (警告はエラー)、`asan-ubsan`、`tsan`。
- 書き方は AIFormat の `cpp/RULE_CODE_CPP.md`。`.clang-format`、`.clang-tidy`、`cmake/LudiarsCxxBaseline.cmake` はその写しなので、ここでは直さない。

| 場所 | 中身 |
|---|---|
| `src/support/` | 失敗の型、環境変数、パス |
| `src/store/` | `tendentia.db` を開き、表をそろえる |
| `src/runtime/` | 起動の設定 |
| `src/app/` | HTTP の経路の表と `main()` |
| `tests/`、`testing/` | 単体テストと、その枠 |
| `parity/` | Node 版と並べて動かし、DB と応答を比べる (`node parity/run.mjs --native <tendentia-server>`、先にリポの直下で `npm ci`) |
