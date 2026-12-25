// Unicode の記号の範囲を、Node の正規表現 (\p{P} と \p{S}) から C++ のソースにする。
//   node native/tools/generate_symbol_table.mjs
// 出力はコミットする。Node 版と同じ Node (package.json の engines) で動かす
import { writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const LAST_CODE_POINT = 0x10ffff;
const PER_LINE = 3;
const isSymbol = (code) => !(code >= 0xd800 && code <= 0xdfff) && /[\p{P}\p{S}]/u.test(String.fromCodePoint(code));
const hex = (code) => `0x${code.toString(16).toUpperCase().padStart(4, '0')}`;

const ranges = [];
for (let code = 0; code <= LAST_CODE_POINT; code += 1) {
  if (!isSymbol(code)) continue;
  const last = ranges.at(-1);
  if (last && last[1] === code - 1) last[1] = code;
  else ranges.push([code, code]);
}
const cells = ranges.map(([first, last]) => `{${hex(first)}, ${hex(last)}}`);
const lines = [];
for (let at = 0; at < cells.length; at += PER_LINE) lines.push(`    ${cells.slice(at, at + PER_LINE).join(', ')},`);

const file = join(dirname(fileURLToPath(import.meta.url)), '..', 'src', 'trend', 'symbol_table.cpp');
writeFileSync(file, `// Domain: trend-crawler
// 自動生成: native/tools/generate_symbol_table.mjs (Unicode ${process.versions.unicode})。手で直さない
#include "trend/symbol_table.h"

namespace tendentia::trend {
namespace {

// clang-format off
constexpr CodePointRange kSymbolRanges[] = {
${lines.join('\n')}
};
// clang-format on

} // namespace

std::span<const CodePointRange> symbol_ranges() { return kSymbolRanges; }

} // namespace tendentia::trend
`);
