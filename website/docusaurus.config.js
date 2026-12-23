// The Gauntlet website (https://belfer.github.io/Gauntlet/): home page, downloads, docs,
// tutorials and a page per demo. Built and deployed to GitHub Pages by
// .github/workflows/site.yml. The download page lists the GitHub releases
// (scripts/fetch-releases.mjs runs before every build).
//
// The docs are versioned: every full release freezes docs/ as versioned_docs/version-<v>/
// (scripts/version-docs.mjs, run by the release workflow), and the site shows the released
// versions only, newest first, with a dropdown for the older ones. docs/ is the next version:
// preview it with GAUNTLET_DOCS_NEXT=1 (npm run start:next), where it's under /docs/next.

const fs = require('fs');
const path = require('path');
const { themes } = require('prism-react-renderer');
const { DEMOS } = require('./src/data/demos');

const versionsFile = path.join(__dirname, 'versions.json');
const versions = fs.existsSync(versionsFile) ? JSON.parse(fs.readFileSync(versionsFile, 'utf8')) : [];
const released = versions.length > 0;
const showNext = !released || process.env.GAUNTLET_DOCS_NEXT === '1' || process.env.npm_lifecycle_event === 'start:next';

const repo = 'https://github.com/Belfer/Gauntlet';

/** @type {import('@docusaurus/types').Config} */
module.exports = {
  title: 'Gauntlet',
  tagline: 'A small 3D game engine with an editor, Wren scripting and a script debugger.',
  favicon: 'img/logo.svg',
  url: 'https://belfer.github.io',
  baseUrl: '/Gauntlet/',
  organizationName: 'Belfer',
  projectName: 'Gauntlet',
  trailingSlash: false,

  onBrokenLinks: 'throw',
  onBrokenAnchors: 'throw',
  markdown: {
    // .md files are plain CommonMark (no MDX).
    format: 'detect',
    hooks: { onBrokenMarkdownLinks: 'throw' },
  },

  customFields: { repo },

  // Fades between the light and dark themes when the toggle is used.
  clientModules: ['./src/clientModules/themeFade.js'],

  presets: [
    [
      'classic',
      /** @type {import('@docusaurus/preset-classic').Options} */
      ({
        docs: {
          routeBasePath: 'docs',
          sidebarPath: './sidebars.js',
          includeCurrentVersion: showNext,
          versions: showNext
            ? { current: released ? { label: 'Next', path: 'next', banner: 'unreleased' } : { label: 'Unreleased' } }
            : {},
        },
        blog: false,
        theme: { customCss: ['./src/css/palette.css', './src/css/custom.css'] },
      }),
    ],
  ],

  themes: [
    [
      require.resolve('@easyops-cn/docusaurus-search-local'),
      { hashed: true, docsRouteBasePath: 'docs', indexBlog: false, highlightSearchTermsOnTargetPage: true },
    ],
  ],

  headTags: [
    { tagName: 'link', attributes: { rel: 'preconnect', href: 'https://fonts.googleapis.com' } },
    { tagName: 'link', attributes: { rel: 'preconnect', href: 'https://fonts.gstatic.com', crossorigin: 'anonymous' } },
    {
      tagName: 'link',
      attributes: {
        rel: 'stylesheet',
        href: 'https://fonts.googleapis.com/css2?family=Source+Sans+3:wght@300;400;600;700&family=Roboto+Mono:wght@400;500&display=swap',
      },
    },
  ],

  themeConfig:
    /** @type {import('@docusaurus/preset-classic').ThemeConfig} */
    ({
      colorMode: { defaultMode: 'dark', respectPrefersColorScheme: true },
      docs: { sidebar: { hideable: true } },
      navbar: {
        title: 'Gauntlet',
        logo: { alt: 'Gauntlet', src: 'img/logo.svg' },
        items: [
          { type: 'docSidebar', sidebarId: 'docs', position: 'left', label: 'Docs' },
          { to: '/docs/tutorials/first-project', label: 'Tutorials', position: 'left' },
          { to: '/docs/scripting/overview', label: 'Scripting', position: 'left' },
          { to: '/download', label: 'Download', position: 'left' },
          DEMOS.length === 1
            ? { to: DEMOS[0].to, label: DEMOS[0].title, position: 'left' }
            : { type: 'dropdown', label: 'Demos', position: 'left', items: DEMOS.map((d) => ({ to: d.to, label: d.title })) },
          { type: 'docsVersionDropdown', position: 'right', dropdownActiveClassDisabled: true },
          { href: repo, label: 'GitHub', position: 'right' },
        ],
      },
      footer: {
        links: [
          {
            title: 'Get started',
            items: [
              { label: 'Download', to: '/download' },
              ...DEMOS.map((d) => ({ label: `Play ${d.title}`, to: d.to })),
              { label: 'Installing', to: '/docs/getting-started/install' },
              { label: 'Your first project', to: '/docs/tutorials/first-project' },
            ],
          },
          {
            title: 'Learn',
            items: [
              { label: 'A tour of the editor', to: '/docs/getting-started/tour' },
              { label: 'Scripting in Wren', to: '/docs/scripting/overview' },
              { label: 'Debugging scripts', to: '/docs/guides/debugging' },
            ],
          },
          {
            title: 'Project',
            items: [
              { label: 'Source code', href: repo },
              { label: 'All releases', href: `${repo}/releases` },
              { label: 'Report a bug', href: `${repo}/issues` },
              { label: 'Licence', href: `${repo}/blob/main/LICENSE` },
            ],
          },
        ],
        copyright: [
          'Copyright © 2024–2026 Conor Damery',
          'Gauntlet is source-available and free to make games with, provided as is, without warranty.',
          'The Gilded Sin sample uses KayKit art by Kay Lousberg and Kenney sounds (CC0).',
        ].map((line) => `<span class="footer__copyright-line">${line}</span>`).join(''),
      },
      prism: { theme: themes.github, darkTheme: themes.oneDark },
    }),
};
