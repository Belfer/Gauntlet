import React from 'react';
import Layout from '@theme/Layout';
import Link from '@docusaurus/Link';
import useBaseUrl from '@docusaurus/useBaseUrl';
import DownloadButton from '@site/src/components/DownloadButton';
import { latestRelease } from '@site/src/lib/releases';
import styles from './index.module.css';

const FEATURES = [
  {
    title: 'An editor for the whole game',
    text: 'Scene view with gizmos and picking, hierarchy, inspector, asset browser, console and profiler. Undo and redo cover every scene edit. Press F5 to play.',
  },
  {
    title: 'Scripted in Wren',
    text: 'Gameplay, menus, the camera and even the render pipeline are Wren classes. Save a script and it reloads.',
  },
  {
    title: 'A real script debugger',
    text: 'Breakpoints, stepping, the call stack and every variable, while the game waits. Hover a name to see its value.',
  },
  {
    title: 'GameObjects from scripts',
    text: 'Mark a getter with #!property and it becomes a field in the inspector. A .gameobject asset sets its own defaults, the way a material does for a shader.',
  },
  {
    title: 'Materials from shaders',
    text: 'A shader declares its properties in comments; the inspector shows a slider, colour or texture slot for each, and scripts can change them per object.',
  },
  {
    title: 'Ship it',
    text: 'File > Package Game copies the player, your assets and settings into a folder and zips it. No compiler needed.',
  },
];

const FLOW = ['Project', 'Scene', 'GameObject', 'Wren script', 'Play', 'Package'];

function Gameplay() {
  const mp4 = useBaseUrl('/media/gameplay.mp4');
  const poster = useBaseUrl('/media/gameplay.jpg');
  return (
    <section className={styles.video}>
      <div className={styles.videoFrame}>
        <video
          poster={poster}
          width="1280"
          height="720"
          autoPlay
          muted
          loop
          playsInline
          preload="metadata"
          aria-label="Gilded Sin, the sample game made with Gauntlet: a hero fighting skeletons in a torch-lit crypt"
        >
          <source src={mp4} type="video/mp4" />
        </video>
      </div>
    </section>
  );
}

export default function Home() {
  return (
    <Layout
      title="A small 3D game engine with an editor"
      description="Gauntlet is a C++ game engine with an integrated editor, Wren scripting and a script debugger, for Windows and Linux."
    >
      <header className={styles.cover}>
        <img className={styles.logo} src={useBaseUrl('/img/logo.svg')} alt="" width="96" height="96" />
        <h1 className={styles.title}>Gauntlet</h1>
        <p className={styles.tagline}>A small 3D game engine with an editor, Wren scripting and a script debugger.</p>
        <ul className={styles.facts}>
          <li>Windows and Linux</li>
          <li>Source available, free to make games with</li>
          <li>Comes with a whole sample game</li>
        </ul>
        <div className={styles.buttons}>
          <DownloadButton className={styles.primary} />
          <Link className={styles.secondary} to="/docs/tutorials/first-project">
            Get started
          </Link>
        </div>
        {latestRelease && (
          <p className={styles.version}>
            Latest version {latestRelease.version} &middot; <Link to="/download">all downloads</Link>
          </p>
        )}
      </header>

      <main>
        <Gameplay />

        <section className={styles.shot}>
          <img
            src={useBaseUrl('/media/editor.jpg')}
            alt="The Gauntlet editor: the scene view of a dungeon level, the hierarchy, the inspector and the asset browser"
            loading="lazy"
          />
        </section>

        <section className={styles.patch} aria-label="How a game comes together">
          {FLOW.map((n, i) => (
            <React.Fragment key={n}>
              {i > 0 && <span className={styles.arrow} aria-hidden="true">&rarr;</span>}
              <span className={styles.node}>{n}</span>
            </React.Fragment>
          ))}
        </section>

        <section className={styles.features}>
          {FEATURES.map((f) => (
            <div key={f.title} className={styles.feature}>
              <h3>{f.title}</h3>
              <p>{f.text}</p>
            </div>
          ))}
        </section>

        <section className={styles.shot}>
          <img
            src={useBaseUrl('/media/debugger.jpg')}
            alt="The script debugger paused at a breakpoint, with the call stack and the local variables"
            loading="lazy"
          />
        </section>

        <section className={styles.closing}>
          <h2>Gilded Sin, the sample game</h2>
          <p>
            Every download comes with Gilded Sin: a top-down dungeon crawler with three heroes and three levels, inspired by
            the arcade classic the engine is named after. Open it in the editor, play it, and take it apart: the heroes,
            skeletons, items, camera and HUD are all Wren scripts.
          </p>
          <div className={styles.buttons}>
            <DownloadButton className={styles.primary} />
            <Link className={styles.secondary} to="/docs">
              Read the docs
            </Link>
          </div>
        </section>
      </main>
    </Layout>
  );
}
