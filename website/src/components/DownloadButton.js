import React, { useEffect, useState } from 'react';
import Link from '@docusaurus/Link';
import { PLATFORMS, latestRelease, assetFor, detectPlatform } from '@site/src/lib/releases';

// "Download for <your system>": the latest full release's file for the visitor's
// platform, or a link to the download page when there's no release or no match.
export default function DownloadButton({ className }) {
  const [platform, setPlatform] = useState(null);
  useEffect(() => setPlatform(detectPlatform()), []);

  if (!latestRelease) {
    return (
      <Link className={className} to="/download">
        Download
      </Link>
    );
  }
  const asset = platform && assetFor(latestRelease, platform);
  if (!asset) {
    return (
      <Link className={className} to="/download">
        Download {latestRelease.version}
      </Link>
    );
  }
  const label = PLATFORMS.find((p) => p.id === platform).label;
  return (
    <a className={className} href={asset.url}>
      Download for {label}
    </a>
  );
}
