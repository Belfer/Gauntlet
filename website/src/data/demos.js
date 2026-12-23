// The demos: games made with Gauntlet that ship with it, each with a page of its own
// (src/pages/<slug>.js) that says everything about it. The navbar, the footer and the home
// page list them from here. To add one: a page, its pictures in static/media/<slug>/, and
// an entry below.
const DEMOS = [
  {
    slug: 'gilded-sin',
    title: 'Gilded Sin',
    to: '/gilded-sin',
    tagline: 'A top-down dungeon crawler: four heroes, two campaigns, co-op for up to four.',
    image: '/media/gilded-sin/hall.jpg',
  },
];

module.exports = { DEMOS };
