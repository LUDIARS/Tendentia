// Node 版の src/trend を、npm install なしで読み込む (要るのは zod だけ)。見本を作る道具が使う
import { createRequire, registerHooks } from 'node:module';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

export const nativeDir = join(dirname(fileURLToPath(import.meta.url)), '..');

/** @param {string | undefined} packageDir zod の入ったフォルダ。無ければこのリポジトリ */
export function openNodeEdition(packageDir) {
  const root = join(nativeDir, '..');
  const packages = createRequire(join(resolve(packageDir ?? root), 'package.json'));
  const zod = pathToFileURL(packages.resolve('zod')).href;
  registerHooks({ resolve: (name, context, next) => next(name === 'zod' ? zod : name, context) });
  return (file) => import(pathToFileURL(join(root, 'src', 'trend', `${file}.ts`)).href);
}
