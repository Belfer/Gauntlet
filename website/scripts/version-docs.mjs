// Freezes the docs as a released version of the website, like `docusaurus docs:version`,
// but from any copy of the site (such as the one at a release tag) and with its pictures.
//
//   node scripts/version-docs.mjs 1.2.0                 # the docs in this folder
//   node scripts/version-docs.mjs 1.2.0 --from <site>   # the docs of another copy of website/
//
// Writes versioned_docs/version-<v>/ (the pages, and every picture they show in img/),
// versioned_sidebars/version-<v>-sidebars.json and versions.json (newest first). A picture
// a page takes from static/ (![...](/media/editor.jpg)) is copied in beside the pages, so
// each version keeps the screenshots it was released with when static/ changes later.
// The release workflow (.github/workflows/release.yml) runs this for every full release.
// A version already frozen is replaced.
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const site = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const args = process.argv.slice(2);
const version = args[0];
if (!/^\d+\.\d+\.\d+$/.test(version || '')) {
  console.error('Usage: node scripts/version-docs.mjs <version such as 1.2.0> [--from <site folder>]');
  process.exit(1);
}
const fromIndex = args.indexOf('--from');
const from = fromIndex > 0 ? resolve(args[fromIndex + 1]) : site;

const srcDocs = join(from, 'docs');
const dstDocs = join(site, 'versioned_docs', `version-${version}`);
if (!existsSync(srcDocs)) {
  console.error(`No docs in ${from}`);
  process.exit(1);
}

rmSync(dstDocs, { recursive: true, force: true });
cpSync(srcDocs, dstDocs, { recursive: true });

// Pictures taken from static/: copy them in and link them relatively.
const IMAGE = /(!\[[^\]]*\]\()(\/(?:media|img)\/[^)\s]+)(\))/g;
function walk(dir) {
  return readdirSync(dir).flatMap((f) => {
    const p = join(dir, f);
    return statSync(p).isDirectory() ? walk(p) : [p];
  });
}
let copied = 0;
for (const page of walk(dstDocs).filter((p) => /\.mdx?$/.test(p))) {
  const text = readFileSync(page, 'utf8');
  const out = text.replace(IMAGE, (all, open, href, close) => {
    const file = join(from, 'static', href);
    if (!existsSync(file)) throw new Error(`${relative(dstDocs, page)}: missing picture ${href}`);
    const dst = join(dstDocs, 'img', href.split('/').pop());
    if (!existsSync(dst)) {
      mkdirSync(dirname(dst), { recursive: true });
      cpSync(file, dst);
      copied++;
    }
    let rel = relative(dirname(page), dst).split(sep).join('/');
    if (!rel.startsWith('.')) rel = `./${rel}`;
    return open + rel + close;
  });
  if (out !== text) writeFileSync(page, out);
}

// The sidebar, as JSON.
const require = createRequire(import.meta.url);
const sidebars = require(join(from, 'sidebars.js'));
mkdirSync(join(site, 'versioned_sidebars'), { recursive: true });
writeFileSync(join(site, 'versioned_sidebars', `version-${version}-sidebars.json`), JSON.stringify(sidebars, null, 2) + '\n');

// versions.json, newest first.
const vfile = join(site, 'versions.json');
const versions = existsSync(vfile) ? JSON.parse(readFileSync(vfile, 'utf8')) : [];
const list = [version, ...versions.filter((v) => v !== version)];
const key = (v) => v.split('.').map(Number);
list.sort((a, b) => {
  const [x, y] = [key(a), key(b)];
  for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return y[i] - x[i];
  return 0;
});
writeFileSync(vfile, JSON.stringify(list, null, 2) + '\n');

console.log(`Docs version ${version}: ${walk(dstDocs).length} files (${copied} picture(s) from static/). Versions: ${list.join(', ')}`);
