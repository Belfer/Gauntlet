// Writes src/data/releases.json: the releases of Gauntlet (GAUNTLET_RELEASE_REPO, by default
// Belfer/Gauntlet), for the
// home and download pages. Runs before every build and dev server start. Uses
// GITHUB_TOKEN when set (CI); without network access it keeps the last file, or
// writes an empty list.
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const out = join(dirname(fileURLToPath(import.meta.url)), '..', 'src', 'data', 'releases.json');
const repo = process.env.GAUNTLET_RELEASE_REPO || 'Belfer/Gauntlet';
const url = `https://api.github.com/repos/${repo}/releases?per_page=100`;

function write(list) {
  mkdirSync(dirname(out), { recursive: true });
  writeFileSync(out, JSON.stringify(list, null, 2) + '\n');
}

try {
  const headers = { Accept: 'application/vnd.github+json', 'User-Agent': 'gauntlet-site' };
  if (process.env.GITHUB_TOKEN) headers.Authorization = `Bearer ${process.env.GITHUB_TOKEN}`;
  const res = await fetch(url, { headers });
  if (!res.ok) throw new Error(`GitHub API: ${res.status} ${res.statusText}`);
  const list = await res.json();
  // The list lags a new release by a few minutes, and the release workflow deploys the
  // site right after publishing; /releases/latest has it straight away.
  const latest = await fetch(`${url.split('?')[0]}/latest`, { headers });
  if (latest.ok) {
    const r = await latest.json();
    if (!list.some((x) => x.id === r.id)) list.unshift(r);
  } else if (latest.status !== 404) {
    throw new Error(`GitHub API (latest): ${latest.status} ${latest.statusText}`);
  }
  const releases = list
    .filter((r) => !r.draft)
    .map((r) => ({
      tag: r.tag_name,
      version: r.tag_name.replace(/^v/, ''),
      name: r.name || r.tag_name,
      prerelease: r.prerelease,
      date: r.published_at,
      url: r.html_url,
      assets: r.assets.map((a) => ({ name: a.name, url: a.browser_download_url, size: a.size })),
    }));
  write(releases);
  console.log(`releases.json: ${releases.length} release(s)`);
} catch (e) {
  if (process.env.CI) throw e; // A deploy must not publish a site without its downloads.
  if (!existsSync(out)) write([]);
  console.warn(`releases.json: couldn't fetch releases (${e.message}); using the existing list`);
}
