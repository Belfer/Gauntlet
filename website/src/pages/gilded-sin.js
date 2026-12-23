import React, { useEffect, useState } from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import useBaseUrl from '@docusaurus/useBaseUrl';
import clsx from 'clsx';
import { GAME_PLATFORMS, latestRelease, gameFor, detectPlatform, formatSize } from '@site/src/lib/releases';
import styles from './gilded-sin.module.css';

// The game Gauntlet ships with, as a game: what it is, how it plays, and where to get it.

const ITCH = 'https://conorbuas.itch.io/gauntlet-like';

const HEROES = [
  { name: 'Barbarian', weapon: 'Axe and shield', color: '#f27340', text: 'Chains a four-hit combo and blocks, turning spells back on their casters.' },
  { name: 'Archer', weapon: 'Crossbow', color: '#73d973', text: 'Heavy bolts from afar, and a dodge roll out of trouble.' },
  { name: 'Wizard', weapon: 'Staff', color: '#73a6ff', text: 'Fast arcane bolts, every fourth one bursts, and a force field that stops every hit.' },
  { name: 'Highlander', weapon: 'Claymore', color: '#59bf99', text: 'Slow, wide swings that cut through crowds; the third spins all the way round. Unlocked by beating the Unchained.' },
];

const SHOTS = [
  { file: 'hall', caption: 'The Great Hall, where every run begins.' },
  { file: 'training', caption: 'A training room for each hero, if you want one.' },
  { file: 'breach', caption: 'The Deep, lit only by the lantern you carry.' },
  { file: 'warden', caption: 'The Warden, keeper of the Deep.' },
  { file: 'unchained', caption: 'The Unchained, demigod of the sanctum.' },
  { file: 'secret', caption: 'Some walls are only loose stones.' },
];

// Keyboard and mouse, pad, what it does (docs: reference/shortcuts, "The Gilded Sin sample").
const CONTROLS = [
  ['W A S D', 'Left stick', 'Move'],
  ['Mouse', 'Right stick', 'Aim'],
  ['Left mouse', 'RT', 'Attack'],
  ['Right mouse', 'LT', "The hero's ability: block, dodge, force field or whirlwind"],
  ['E', 'A', 'Use: levers, chests, the merchant, the stairs'],
  ['Q', 'X', 'Drink a potion'],
  ['F / R', 'Y / B', 'Fury Draught / Smoke Bomb, from the merchant'],
  ['Esc', 'Start', 'Pause'],
];

const STORY = [
  ['The Bone Sanctum', 'The Great Hall, the Crypt and the Sanctum. Win a run and the dead come back for the next one, in greater numbers and new kinds.'],
  ['The Unchained', 'On the third run the captive in the sanctum rises as a demigod, and the fight moves to the Bone Aerie. It feeds on fury: hit it too hard, too fast, and the dead answer.'],
  ['The Deep', 'Below the aerie: three dark levels, spike traps that rise in waves, rogues that strike and fall back, a merchant who takes your gold, and the Warden at the bottom.'],
  ['The Forgotten Vaults', 'A hidden campaign. Nothing down there was meant to be found.'],
];

function GameDownloads() {
  const [platform, setPlatform] = useState(null);
  useEffect(() => setPlatform(detectPlatform()), []);
  if (!latestRelease || !GAME_PLATFORMS.some((p) => gameFor(latestRelease, p.id))) {
    return (
      <p className={styles.note}>
        Downloads appear here with the next release. Until then, the editor download on the{' '}
        <Link to="/download">download page</Link> includes the whole game as its sample project.
      </p>
    );
  }
  return (
    <div className={styles.downloads}>
      {GAME_PLATFORMS.map((p) => {
        const asset = gameFor(latestRelease, p.id);
        return (
          <div key={p.id} className={clsx(styles.card, platform === p.id && styles.mine)}>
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
              </>
            ) : (
              <p className={styles.file}>Not in this release.</p>
            )}
          </div>
        );
      })}
    </div>
  );
}

export default function GildedSin() {
  const trailer = useBaseUrl('/media/gilded-sin/trailer.mp4');
  const poster = useBaseUrl('/media/gilded-sin/poster.jpg');
  const mediaBase = useBaseUrl('/media/gilded-sin/');
  const media = (f) => `${mediaBase}${f}.jpg`;
  return (
    <Layout
      title="Gilded Sin"
      description="Gilded Sin: a top-down dungeon crawler with four heroes, two campaigns and two bosses, made with the Gauntlet engine. Free for Windows and Linux."
    >
      <div className={styles.page}>
      <header className={styles.cover}>
        <p className={styles.kicker}>A game made with Gauntlet</p>
        <h1 className={styles.title}>Gilded Sin</h1>
        <p className={styles.tagline}>
          Four heroes, a crypt full of the restless dead, and something in the sanctum that won't stay down.
        </p>
        <div className={styles.buttons}>
          <a className={styles.primary} href="#download">
            Play it free
          </a>
          <a className={styles.secondary} href={ITCH}>
            The original on itch.io
          </a>
        </div>
      </header>

      <section className={styles.video}>
        <video
          poster={poster}
          width="1280"
          height="720"
          controls
          muted
          autoPlay
          loop
          playsInline
          preload="metadata"
          aria-label="Gilded Sin gameplay: picking a hero, training, the Breach, the Warden and the Unchained"
        >
          <source src={trailer} type="video/mp4" />
        </video>
      </section>

      <main className={styles.main}>
        <section>
          <h2>The heroes</h2>
          <div className={styles.heroes}>
            {HEROES.map((h) => (
              <div key={h.name} className={styles.hero} style={{ '--hero': h.color }}>
                <h3>{h.name}</h3>
                <p className={styles.weapon}>{h.weapon}</p>
                <p>{h.text}</p>
              </div>
            ))}
          </div>
        </section>

        <section>
          <h2>The story so far</h2>
          <div className={styles.story}>
            {STORY.map(([title, text]) => (
              <div key={title}>
                <h3>{title}</h3>
                <p>{text}</p>
              </div>
            ))}
          </div>
        </section>

        <section>
          <h2>Screenshots</h2>
          <div className={styles.shots}>
            {SHOTS.map((s) => (
              <figure key={s.file}>
                <img src={media(s.file)} alt={s.caption} width="1280" height="720" loading="lazy" />
                <figcaption>{s.caption}</figcaption>
              </figure>
            ))}
          </div>
        </section>

        <section>
          <h2>How it plays</h2>
          <table className={styles.controls}>
            <thead>
              <tr><th>Keyboard and mouse</th><th>Gamepad</th><th></th></tr>
            </thead>
            <tbody>
              {CONTROLS.map(([keys, pad, what]) => (
                <tr key={what}><td>{keys}</td><td>{pad}</td><td>{what}</td></tr>
              ))}
            </tbody>
          </table>
          <h3>Co-op</h3>
          <p>
            Up to four players on one screen, each with their own pad (or the keyboard). Press <strong>A</strong> on a
            free pad on the hero picker, or <strong>Start</strong> mid-run, to join. Gold, potions and upgrades are each
            player's own; stand next to a fallen friend to bring them back up. The run ends when everyone is down.
          </p>
        </section>

        <section id="download">
          <h2>Download</h2>
          <GameDownloads />
          <p className={styles.note}>
            Unzip and run <code>GildedSin</code>. It needs a graphics driver with OpenGL ES 3.0, which current Windows
            and Linux drivers have; on Linux, also SDL2 (<code>libsdl2-2.0-0</code>). macOS is coming in a later release.
            Builds of earlier versions are on the <Link to="/download#older">download page</Link>.
          </p>
        </section>

        <section>
          <h2>Where it comes from</h2>
          <p>
            Gilded Sin grew out of <a href={ITCH}>a Gauntlet-style arcade game</a> I built solo in four
            weeks as a student. That game gave its name to the engine; this one is the engine's sample project, rebuilt
            in it from the ground up: gameplay in Wren, levels generated by a script, art from KayKit and sounds from
            Kenney (both CC0).
          </p>
          <p>
            Want to make your own? The whole project opens in the <Link to="/download">Gauntlet editor</Link>, and the{' '}
            <Link to="/docs/tutorials/first-project">tutorials</Link> start from scratch.
          </p>
        </section>
      </main>
      </div>
    </Layout>
  );
}
