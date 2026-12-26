// The docs sidebar.
module.exports = {
  docs: [
    { type: 'doc', id: 'README', label: 'Introduction' },
    {
      type: 'category',
      label: 'Getting started',
      collapsed: false,
      items: ['getting-started/install', 'getting-started/tour', 'getting-started/build-from-source'],
    },
    {
      type: 'category',
      label: 'Tutorials',
      collapsed: false,
      items: [
        'tutorials/first-project',
        'tutorials/first-script',
        'tutorials/level',
        'tutorials/render-pipeline',
        'tutorials/packaging',
        'tutorials/online',
      ],
    },
    {
      type: 'category',
      label: 'Guides',
      collapsed: false,
      items: [
        'guides/projects-and-settings',
        'guides/scenes-and-gameobjects',
        'guides/components',
        'guides/assets-and-materials',
        'guides/physics',
        'guides/navigation',
        'guides/audio',
        'guides/input',
        'guides/networking',
        'guides/debugging',
        'guides/profiler',
      ],
    },
    {
      type: 'category',
      label: 'Scripting',
      collapsed: false,
      items: [
        'scripting/overview',
        'scripting/gameobjects',
        {
          type: 'category',
          label: 'API reference',
          collapsed: true,
          items: [
            'scripting/api/core',
            'scripting/api/math',
            'scripting/api/device',
            'scripting/api/ecs',
            'scripting/api/framework',
            'scripting/api/graphics',
            'scripting/api/physics',
            'scripting/api/audio',
            'scripting/api/network',
          ],
        },
      ],
    },
    {
      type: 'category',
      label: 'Reference',
      collapsed: false,
      items: ['reference/shortcuts', 'reference/command-line', 'reference/files'],
    },
  ],
};
