import React, { useEffect, useState } from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import Heading from '@theme/Heading';
import useDocusaurusContext from '@docusaurus/useDocusaurusContext';
import clsx from 'clsx';
import {
  PLATFORMS,
  allReleases,
  latestRelease,
  latestPrerelease,
  assetFor,
  portableFor,
  checksums,
  detectPlatform,
  formatSize,
  formatDate,
} from '@site/src/lib/releases';
import versions from '@site/versions.json';
import styles from './download.module.css';

// The docs of a version, when it has a frozen copy (versions.json): the newest at /docs.
function docsFor(version) {
  if (!versions.includes(version)) return null;
  return version === versions[0] ? '/docs' : `/docs/${version}`;
}

function PlatformCards({ release, highlight }) {
  return (
    <div className={styles.cards}>
      {PLATFORMS.map((p) => {
        const asset = assetFor(release, p.id);
        const portable = portableFor(release, p.id);
        return (
          <div key={p.id} className={clsx(styles.card, highlight === p.id && styles.mine)}>
            <h3>{p.label}</h3>
            <p className={styles.detail}>{p.detail}</p>
            {asset ? (
              <>
                <a className={styles.button} href={asset.url}>
                  Download
                </a>
                <p className={styles.file}>
                  {asset.name} &middot; {formatSize(asset.size)}
                </p>
                {portable && (
                  <p className={styles.file}>
                    Or the <a href={portable.url}>portable zip</a> ({formatSize(portable.size)}): no installer, run it
                    from any folder.
                  </p>
                )}
              </>
            ) : (
              <p className={styles.file}>Not available in this release.</p>
            )}
          </div>
        );
      })}
    </div>
  );
}

// The archive: one row per release, with its downloads, its docs and its notes.
function OlderReleases({ releases }) {
  return (
    <table className={styles.archive}>
      <thead>
        <tr>
          <th>Version</th>
          <th>Released</th>
          <th>Downloads</th>
          <th>Docs</th>
          <th />
        </tr>
      </thead>
      <tbody>
        {releases.map((r) => {
          const docs = docsFor(r.version);
          const files = r.assets.filter((a) => a.name !== 'SHA256SUMS.txt');
          return (
            <tr key={r.tag}>
              <td>
                <strong>{r.version}</strong>
                {r.prerelease && <span className={styles.badge}>pre-release</span>}
              </td>
              <td>{formatDate(r.date)}</td>
              <td>
                {files.map((a, i) => (
                  <React.Fragment key={a.name}>
                    {i > 0 && <br />}
                    <a href={a.url}>{a.name}</a> <span className={styles.size}>{formatSize(a.size)}</span>
                  </React.Fragment>
                ))}
              </td>
              <td>{docs ? <Link to={docs}>Docs {r.version}</Link> : <span className={styles.size}>None</span>}</td>
              <td>
                <a href={r.url}>Notes</a>
              </td>
            </tr>
          );
        })}
      </tbody>
    </table>
  );
}

export default function Download() {
  const [platform, setPlatform] = useState(null);
  useEffect(() => setPlatform(detectPlatform()), []);
  const older = allReleases.filter((r) => r !== latestRelease && r !== latestPrerelease);
  const sums = checksums(latestRelease);
  const { siteConfig } = useDocusaurusContext();
  const repo = siteConfig.customFields.repo;

  return (
    <Layout title="Download" description="Download the Gauntlet editor for Windows and Linux.">
      <main className={styles.page}>
        <h1>Download Gauntlet</h1>

        {!latestRelease && !latestPrerelease && (
          <p className={styles.lead}>
            There's no release yet. When the first version is out, its downloads appear here. Until then you
            can <Link to="/docs/getting-started/build-from-source">build it from source</Link>.
          </p>
        )}

        {latestRelease && (
          <section>
            <p className={styles.lead}>
              Version <strong>{latestRelease.version}</strong>, released {formatDate(latestRelease.date)}.{' '}
              <a href={latestRelease.url}>Release notes</a>
              {docsFor(latestRelease.version) && (
                <>
                  {' '}&middot; <Link to={docsFor(latestRelease.version)}>Its docs</Link>
                </>
              )}
            </p>
            <PlatformCards release={latestRelease} highlight={platform} />
            <p className={styles.note}>
              Each download has the editor, the player it packages your games with and the Gilded Sin sample project.
              Gauntlet needs a graphics driver with OpenGL ES 3.0 or newer. See <Link to="/docs/getting-started/install">Installing</Link>.
              {sums && (
                <>
                  {' '}
                  Checksums: <a href={sums.url}>SHA256SUMS.txt</a>.
                </>
              )}
            </p>
            <p className={styles.note}>
              Gauntlet is free to make and sell games with, under the <a href={`${repo}/blob/main/LICENSE`}>Gauntlet
              Engine Licence</a>: the source is open to read, the engine itself isn't for redistribution. Provided as
              is, without warranty.
            </p>
          </section>
        )}

        {latestPrerelease && (
          <section className={styles.section}>
            <h2>Pre-release {latestPrerelease.version}</h2>
            <p>
              A test version of what's coming next, released {formatDate(latestPrerelease.date)}. It may have bugs, and
              projects saved with it may not open in older versions. <a href={latestPrerelease.url}>Release notes</a>
            </p>
            <PlatformCards release={latestPrerelease} highlight={platform} />
          </section>
        )}

        <section className={styles.section}>
          <Heading as="h2" id="older">
            Older versions
          </Heading>
          {older.length > 0 ? (
            <>
              <p>Every earlier release stays available, with the docs written for it.</p>
              <OlderReleases releases={older} />
            </>
          ) : (
            <p>None yet: earlier releases are listed here, with their docs, as new ones come out.</p>
          )}
        </section>

        <section className={styles.section}>
          <h2>Source code</h2>
          <p>
            The engine, the editor and the Gilded Sin sample are on <a href={repo}>GitHub</a>. To build them yourself, see{' '}
            <Link to="/docs/getting-started/build-from-source">Building from source</Link>.
          </p>
        </section>
      </main>
    </Layout>
  );
}
