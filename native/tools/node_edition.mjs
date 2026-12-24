// Node 版の src/trend を読み込む。見本を作る道具が使う
import { createRequire, registerHooks } from 'node:module';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

export const nativeDir = join(dirname(fileURLToPath(import.meta.url)), '..');
const PACKAGES = ['zod', 'fast-xml-parser'];

/** @param {string | undefined} packageDir 上の部品の入ったフォルダ。無ければこのリポジトリ (先に npm ci) */
export function openNodeEdition(packageDir) {
  const root = join(nativeDir, '..');
  const packages = createRequire(join(resolve(packageDir ?? root), 'package.json'));
  const addresses = new Map();
  for (const name of PACKAGES) {
    try { addresses.set(name, pathToFileURL(packages.resolve(name)).href); } catch { /* 使わない見本もある。使うときに、読み込みが失敗する */ }
  }
  registerHooks({ resolve: (name, context, next) => next(addresses.get(name) ?? name, context) });
  return (file) => import(pathToFileURL(join(root, 'src', 'trend', `${file}.ts`)).href);
}
