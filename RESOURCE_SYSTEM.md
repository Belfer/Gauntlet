# Resource system redesign

Working design for the `claude/resource-system-acb9b0` branch. It replaces the path-hash handles in
`engine/core/resource.hpp` with persistent asset identity, an asset registry, central lifetime
tracking, inline subresources and an editor view of all of it.

## Where we are

- `Resource<T>`'s handle is `Type<T>::Id() ^ hash(path)`. The path *is* the identity, so moving
  or renaming a file in the editor (`File::Move` in `assets_view.cpp`) silently breaks every scene,
  .gameobject and material that points at it.
- References are written as `{"storage": 1, "filename": "[assets]/..."}`. Memory resources can't be
  saved at all (`TODO: Currently not supported!`), so nothing can be made inline.
- Each type has a function-local `ResourceDatabase<T>`; there is no single place that knows what is
  loaded, why, or since when. Refcount zero unloads immediately, so a scene change unloads and then
  reloads every shared mesh.
- The importer writes `<fbx>_<name>_<i>.mesh/.material/.skeleton/.animation` next to the source with
  no import settings and no record of where an output came from. Reimporting is by hand.
- Scripts load by path strings, several built at runtime (`"[assets]/GameObjects/Props/%(file).gameobject"`).
- Neither devl/Lighthouse nor bx-old2 has persistent ids, a scanned registry or
  subresources. Lighthouse's runtime core has the right *handle* ideas (typed id separate from
  strong handle, registry that outlives shutdown, debug leak report, a planned index+generation
  slot table and residency states); bx-old2 had an inline `{metadata, data}` header. We take those
  and add the persistence, import and editor parts neither has.

Demo data to migrate: 760 .animation, 359 .mesh, 271 .material, 65 .gameobject, 15 .scene,
11 .shader, 9 .skeleton, 7 .texture, 1 .inputmap; sources 261 .fbx, 39 .ogg, 24 .wren, 6 .png,
2 .glsl, 1 .ttf.

## 1. Identity: `AssetId`

- A 128-bit RFC 9562 version-4 UUID from the OS random source (`BCryptGenRandom` /
  `getrandom` / `/dev/urandom`), never time- or LCG-seeded. 64 bits (the existing `UUID` typedef,
  still used for entities) is too close to collisions once assets are copied between projects.
- Text form is the canonical lower-case `8-4-4-4-12`. In memory it is two `u64`s, hashable and
  trivially copyable. The nil id means "no asset".
- **Ids for imported outputs.** A new output's id is a version-8 UUID made from a hash of
  (source path, output key), where the key is the importer's stable name for it, such as
  `mesh/Rogue_Head` or `anim/Idle`. Reimporting keeps the id an output already has, so references to
  imported data survive reimport, which neither of the other engines can do.
- References are stored by id only. Paths are for display, lookup (scripts, project settings) and
  recovery.

## 2. The metadata header

Every asset carries the same header, a plain JSON object of strings and numbers only. yyjson can
read it without cereal, so it outlives cereal in the devl port:

```json
"meta": {
    "format": 2,
    "uuid": "6f1c2a9e-3b4d-4e8f-9a01-7c2d5e6f8a9b",
    "type": "Mesh",
    "version": 1,
    "source": { "path": "[assets]/Models/Characters/Rogue.fbx", "key": "mesh/Rogue_Head" }
}
```

- `format` is the header format and `version` is the type's own payload version, for upgrades.
- `source` names the file this asset was made from. Only imported outputs have it. Sources are
  someone else's format, so they are named by path; moving a source in the editor updates the
  `source` of its outputs. Import settings, when importers get them, go here too.

**Only our own formats have a header, and always inside the file.** There are never two files for
one asset. Where the header goes depends on the format:

| Kind | Files | Header |
|---|---|---|
| Our JSON formats | .material .gameobject .scene .inputmap | top-level `"meta"` member, written first |
| Our binary formats | .mesh .texture .animation .skeleton | `GRES` magic, u32 little-endian length, the same JSON header, then the cereal payload |
| Our text formats | .shader .glsl .wren | none: found by its file name, which is unique in the project |
| Someone else's format | .fbx .png .ogg .ttf | none: found by its path |

Someone else's files are inputs. Models and images are imported into our formats (.mesh,
.texture, ...), which is what the game packages. Audio and fonts are still used raw for now; our own
audio format will replace .ogg the way .texture replaced images. A file found by its path gets an
id made from that path, so references to it keep only the path (`{"uuid": "", "path": "..."}`).

Our plain text files (shaders, GLSL includes, Wren scripts) carry no header either: a line of JSON
at the top of code is noise. Each is found by its file name instead, and its id is made from that
name (`AssetId::FromName`, case ignored), so it stays the same wherever the file moves. That is
why `#include "Gauntlet.slang"` and `Material.new("Sky.shader")` need no folder, the way Wren finds
a script by its class. Two such files with one name are a *duplicate name* problem: only one is
found by it until the other is renamed. Renaming one in the editor gives it the new name's id and
rewrites the files that refer to it. Shaders written before this had a `// meta:` first line; the
registry still answers to the id in it (the record's `formerId`) until File > Convert removes the
line and rewrites references to the name's id.

## 3. The registry: id → where

`AssetRegistry` maps each id to a record: path, type, parent (for subresources), source path, the ids
the asset references, mtime and size. It also keeps the reverse indexes path → id and
"referenced by".

- **Editor, and the game run from a project:** the registry is built by scanning `[assets]`. Each
  file's header is read (binary assets only to the end of the header), plus the whole document for
  JSON assets, to collect outgoing references and subresources. The result is cached in
  `<project>/user/asset_cache.json` (git-ignored), keyed by path, mtime and size, so only changed
  files are read again. The cache can always be thrown away. The existing background refresh in
  `AssetManager` feeds changes into the registry incrementally.
- **Packaged game:** the packager writes `assets/registry.json` (id, type, path, parent). The game
  reads that and never scans.
- **Resolving a reference:** id → record → file, or file + section for a subresource. An unknown id
  resolves to a *missing* entry that keeps the reference's path hint. It never asserts or crashes.
- **Path lookups** (`GameObject.load("[assets]/…")`, `Material.new(shader path)`, project settings)
  go through path → id, so they hit the same cache entry as id references. `"uuid:…"` strings work
  anywhere a path does.

## 4. Moves, renames, missing files, duplicates

- **Move or rename in the editor:** the file moves and the registry updates its path. Nothing that references the asset is rewritten, because references are
  ids. Path hints in referencing files go stale and are refreshed whenever that file is next saved.
  An *Update path hints* command uses the referenced-by index to refresh them all at once, for clean
  diffs. Moving a folder moves everything in it the same way.
- **Moves outside the editor (Explorer, git):** our files carry their id inside them, so moving
  them anywhere keeps it, and files found by name keep their name. Someone else's files are found by path: moving one outside the editor
  breaks path references to it, and the resource view lists them. (Imported outputs keep their own
  ids, so references to a mesh or texture survive even if its .fbx moves.)
- **Missing files:** references to an id the registry doesn't know become *missing* entries. The
  resource view lists every one with the files that hold it and its last path hint. If a file now
  exists at that hint (for example, deleted and recreated), the view offers *Relink*.
  At runtime a missing resource is an invalid handle and one warning, never a crash. Placeholders
  (magenta material, unit cube) come later.
- **Duplicate ids** (a file copied outside the editor): the scan detects them.
  - The copy keeps the id if the cache last saw that id at its path; otherwise the
    alphabetically first path keeps it.
  - In the editor, the other file is given new ids for itself and its subresources (its header is
    rewritten), and the change is logged.
  - A game run never rewrites files: it warns and uses the deterministic winner.
  - Duplicating an asset inside the editor always gives the copy new ids.

## 5. Inline subresources

A resource can live inside another asset instead of its own file, like a material made in the
inspector or, later, a curve. JSON containers (.gameobject, .scene) get a `"resources"` section,
written before the objects so it loads first:

```json
{
    "meta": { "format": 2, "uuid": "b21f…", "type": "GameObject", "version": 1 },
    "resources": [
        { "uuid": "5ac0…", "type": "Material", "name": "Glow", "data": { "shader": { "uuid": "…", "path": "[assets]/Shaders/Lava.shader" }, "properties": [] } }
    ],
    "gameobject": {
        "components": [ … "materials": [ { "uuid": "5ac0…", "path": "[assets]/Props/Barrel.gameobject#Glow" } ] … ]
    }
}
```

- **Subresources have real ids**, registered with the container as their parent. References look
  the same whether a resource is inline or in its own file (`{uuid, path}`; the path hint uses
  `file#name`). That makes the editor's actions keep every reference:
  - *Save as file* promotes an inline resource to its own file under the same id.
  - *Make inline* (a unique copy) gives a new id.
- **Loading:** loading a container registers its subresources in the cache. A reference to a
  subresource whose container isn't loaded (a scene pointing at a material inside
  Barrel.gameobject) reads just that entry of the container's `resources` section.
- **Sharing and duplication:** scene instances of a .gameobject refer to the asset's own inline
  resources, so they share them. Duplicating an object, or pasting it into another scene, deep-copies
  the subresources the *scene* owns and gives them fresh ids, as Godot does for local-to-scene
  resources. Shared subresources are never accidentally aliased across files.
- **Which types can be inline:** any type whose payload serializes to JSON: Material now, Curve when
  it's added. Binary payloads (mesh, texture, animation, skeleton) must be files.
- **Scene payloads** (the navmesh on `claude/demo-fullscreen-mouse`) stay a separate `"payloads"`
  section. They're system data, not referenceable resources.

## 6. Lifetime and tracking

One `ResourceCache` holds every loaded resource of every type, in place of the per-type static
databases.

- **Handles:** a slot table of index + generation. `Resource<T>` holds a slot handle, so getting the
  data is an array index plus a generation check, with no hash lookup and no lock (loading stays on
  the main thread because of the GL context). A stale handle reads as invalid, never as another
  resource's data. The cache is intentionally leaked at exit, so a `Resource` released after
  shutdown is harmless.
- **Typed ids apart from loaded handles** (Lighthouse's split):
  - `AssetRef<T>` is just a typed id, used for references that shouldn't load anything, such as
    a script property pointing at a .gameobject or the editor's pickers.
  - `Resource<T>` is the strong, refcounted, loaded handle.
- **States:** Unloaded → Loading → Loaded, or Failed or Missing. This leaves room for async loading
  later.
- **Deferred unload:** at refcount zero an entry goes on a pending list, and `Collect()` (after a
  scene loads and at the end of the frame) unloads what is still unreferenced. Changing scenes no
  longer reloads the shared meshes. Hot reload swaps data in place, so handles stay valid.
- **Holders.** Each acquire records an *owner*: a small id into an owner table such as
  `scene main.scene / Barbarian`, `gameobject Barrel.gameobject`, `script render.wren` or
  `editor: inspector`. Loading code opens a `ResourceOwnerScope`; a copy made outside any scope
  keeps its source's owner. Each entry keeps a count per owner. Tracking builds (editor and debug)
  pay 4 bytes per `Resource`; release builds compile it out.
- **History:** a ring buffer of the last 4096 events (load, unload, fail, reload, duplicate
  resolved, path lookup failed), each with time, frame, id and owner. At shutdown, entries still
  referenced are logged as leaks, with their holders.

Each entry records: id, type, path or `file#name`, origin (file / subresource of X / generated in
memory / imported from source Y), state, refcount, holders, loaded at, unloaded at, load time in
ms, and an approximate CPU/GPU size reported by the type.

## 7. Types

Each type registers one `ResourceTypeInfo`: its name, extensions, header placement (JSON, binary
or comment), and load, save and unload functions. It also says whether it can be inline (a JSON
payload) and gives a size estimate. The registry, cache and view work from this table, so a new
type is one registration.

## 8. Editor resource view

A new **Resources** window with four tabs:

- **Loaded:** a live table showing name or path, type, state, refs, holders, loaded-at and age,
  load ms, size and origin, with type filters and search. Selecting a row shows its header,
  holders, references and referenced-by, and links to the asset browser and inspector.
- **Registry:** every known asset, loaded or not, with the same detail panel. It answers "who
  uses this?" before a delete.
- **Problems:** missing references (with the files holding them), failed loads, duplicate ids
  that were resolved, outputs whose source is gone, and path lookups by scripts
  that failed. The *Relink* and *Update path hints* actions live here.
- **History:** the event log, filterable by asset or owner.

The asset inspector also shows each asset's header: id, type and source.

## 9. Migration and packaging

- **Converter.** The converter lives in the editor, so other people's projects on the
  source-available engine can upgrade too. Opening a project whose assets have no headers offers
  to convert it, and `GauntletEditor --migrate-assets <project>` converts without a window. It
  works in four passes, and never touches someone else's files:
  1. Every imported output is matched to its source by the importer's naming convention (same
     folder, `<source stem>_…`). It is given the derived id for its key and the `source` header.
  2. Every other native asset gets a fresh id. Binary payloads are not re-encoded; the header is
     prepended in front of them.
  3. Every reference is rewritten from `{storage, filename}` to `{uuid, path}`. This covers
     components, materials, a GameObject's `asset` field, asset-type `#!property` values and the
     project's "Main Scene" and "Input Map".
  4. A report lists anything it couldn't resolve.

  Wren path literals are left alone: path lookup keeps them working. The scan also records
  `"[assets]/…"` literals found in scripts as *path references*, so moving one of those assets
  shows a warning in the editor.
- **Packaging.** The packager resolves the whole reference graph first and refuses to package
  with missing references (or warns, as a setting). It writes `registry.json`, leaves out the
  excluded sources (.fbx, .png), and lists assets nothing references. A
  cooker (compression, packed archives) can later plug in at the same point, as devl's packaging
  script plans.

## 10. Shape for devl

The core of the system has no Gauntlet framework dependencies, so it can become a devl module:
`AssetId`, header read/write, `AssetRegistry`, `ResourceCache`, tracking and `ResourceTypeInfo`.

- Headers, the registry cache and `registry.json` are read and written with yyjson
  through a small `json.hpp` reader/writer. It's the same library as devl's serialization module,
  vendored at the same revision as a new submodule under `engine/extern/yyjson`.
- Payloads stay cereal on this branch. The header and reference shapes are plain JSON, so the devl
  port can replace cereal without touching the on-disk identity format.
- Framework types (Mesh, Material, …) and the editor view sit on top as consumers.

## Status

**Step 1, the core, is done:** `asset_id`, `json` (yyjson), `asset_header`, `asset_registry` and the new
`resource` (cache) in `engine/core`, and the types registered in `framework/resources/resource_types.cpp`.

- **Files without a header keep working.** Until a project is converted, such a file gets an id derived
  from its path, references to it are written as `{"uuid": "", "path": "..."}` and found by path, and
  moving it warns that references to it may break. Saving such a file gives it its first header,
  so a project upgrades gradually even without the converter.
- **No reference** is written as `{"uuid": "", "path": ""}`, so cereal reads every reference the same way.
- A missing id keeps its reference: the handle is in the cache as *missing*, and saving writes it back.
- `GauntletEditor <project> --asset-selftest` checks ids, headers, moves, duplicates, files
  found by their path, references by id and by old path, missing assets and deferred unloading in a scratch
  folder.
- A cold scan of Dungeon takes about 360 ms; with the cache, about 40 ms.

**Step 2, converting Dungeon, is done.** `GauntletEditor <project> --migrate-assets` (or File >
Convert to asset ids... in the editor, offered when a project has files without a header) gave
Dungeon's 1498 own assets ids: 1401 imported outputs linked to their source with derived ids and
97 other assets with new ids, and 12539 references in 349 files rewritten to `{uuid, path}`. Its 333
.fbx, .png, .ogg, .ttf, .wren and .glsl files are untouched and have no second file.

- Imported outputs are matched to the source in the same folder with the longest matching stem.
- A .gameobject's `asset` and asset-type properties also carry an id (`assetUuid`, `uuid`), so a
  scene finds a moved .gameobject.
- Moving an asset in the editor updates the open scene's path, cached .gameobjects and settings that
  name the old path, and warns about scripts that load the moved path by a literal.
- Moving a source in the editor points its outputs' `source` at the new path.
- Packages ship `assets/registry.json`.

**Step 3, the editor view, is done** (branch `claude/resource-view`). View > Resources has four tabs
over one detail panel:

- **Loaded:** every cache entry with type, state, origin, refs, holders, age, load time and size,
  filtered by type and text and sortable by any column. Runtime-made materials name their holder
  ("Scripts", "Renderer").
- **Registry:** every asset the registry knows, with its header kind ("By path" for someone else's
  files, "By name" for shaders and scripts, "No header yet" before converting), how many assets it uses and how many use
  it.
- **Problems:** missing references, missing paths, duplicate ids, outputs whose source is gone,
  failed loads and failed path lookups.
- **History:** the last 4096 loads, unloads, failures, reloads and saves, newest first, filterable
  and optionally limited to the selected asset.
- **Detail:** id (copy), header, the source it was imported from, state, holders, what it uses and
  what uses it (each one selectable), Show in Assets and Reload.

The asset inspector shows each file's id, type and source, how many assets use it, and a Show in
Resources button. `GauntletEditor <project> --capture <file.png> [--select <asset>] [--inspect
<asset>]` saves a picture of the editor after a couple of seconds and exits, for checking editor UI
without someone at the screen. `--scene <scene>` opens another scene for that run only and
`--object <name>` selects an object in it.
- Comment headers keep the file's line endings.

**Step 4, built-in resources, is done** (branch `claude/resource-view`). Godot calls a resource
saved inside a scene "built-in", and so does the editor; the code and file format say "inline".
Every resource field in the inspector works like Godot's resource picker:

- The box shows the resource: a file's name, or a built-in one as `Floor (built-in Material)`.
  Clicking it opens the resource's own values in a panel under it, when its type has an editor
  (Material and DataAsset do). An empty box opens the picker; assets can be dropped on it.
- The ▾ menu next to it: **New Material** (built in to the file being edited, keeping the slot's
  shader), **Quick Load...**, **Edit**, **Make Unique** (a built-in copy for this slot only, with
  its own id), **Save as File** (moves a built-in one to `<file>_<name>.<ext>` under the same id,
  so references hold), **Clear**, **Copy** / **Paste**, **Show in Assets** and **Show in Resources**.
- It is one widget for every type (`ResourceSlot<T>` in `inspector_view.cpp`): materials, meshes,
  animations, the skeleton, the collider mesh and a material's shader all use it. The New and
  Make Unique items appear for types whose data is JSON (`ResourceTypeInfo::inlineable` with
  `saveInline`/`loadInline`); an editor for a type's values is one entry in `DataEditors()`.
  A new data type gets all of it by registering those, without touching the widget.

Built-in resources are made in the file being edited: the open scene for scene objects, the
.gameobject while one is inspected. Editing one is a change to that file (undo and the
unsaved-changes mark for a scene). .scene and .gameobject files write them in a `"resources"`
section after `"meta"`, and load it before their objects. A reference to a built-in resource
whose file isn't open reads just that entry. Saving an object as a .gameobject moves the scene's
built-in resources it uses into the new file, and moving a file moves its built-in resources.

**.gameobject assets are edited in the inspector.** Selecting one in Assets shows its name, script
values and every saved component with the same editors as a scene object, and saves the file once
an edit settles. Every object placed from it changes with it, except where the object overrides
a value in its scene (see "Placed objects are instances" below).

**Data assets.** A Wren class that `is DataAsset` declares fields with `#!property`, as a
GameObject does, and a `.data` file holds values for them (the rest are the declared defaults).
No entity, components, update or constructor:

```wren
class SwordData is DataAsset {
    #!property(type = "float", default = 10)
    damage { property("damage") }
}
var sword = DataAsset.load("[assets]/Data/sword.data")   // a SwordData, or null
```

Assets > right-click > New Data Asset makes one of a class, and the inspector edits it (class and
values). DataAsset is a resource type (`framework/resources/data_asset.hpp`) whose data is JSON,
so it can also be built in to a file. `GauntletEditor --asset-selftest` checks making, saving and
loading a data asset, `DataAsset.load` from Wren, and building one in; 66 checks in all.

Not done yet:

- Duplicating an object, or pasting it into another scene, shares the scene's built-in resources
  instead of copying them with new ids.
- No component holds a data asset yet, and a GameObject's asset property (`type = "asset", ext =
  "data"`) stores a path, so it can name a .data file but not a built-in data asset.
- Save as File picks the file name itself; there is no save dialog to choose one.

## Placed objects are instances

An object placed from a `.gameobject` is an instance of it. Its scene keeps the asset reference
and what that instance changes, not a copy of the asset's components, so changing the asset
changes every instance in every scene except where an instance overrides it. Each placed object
is its own instance: overriding one doesn't touch the others.

```json
{
    "name": "Torch",
    "className": "Torch",
    "entity": { "id": 7400000000000000271 },
    "overrides": {
        "components": {
            "Transform": { "position": { "x": 3.0, "y": 3.35, "z": 32.0 } },
            "Light": { "linear": 0.2 }
        }
    },
    "asset": "[assets]/GameObjects/Props/Torch.gameobject",
    "assetUuid": "019821f8-...",
    ...
}
```

- Components are named by type (an entity has one of each).
- An override names only the fields that differ from the asset. Vectors, colours and lists count
  as one field. An instance with no overrides has `"overrides": {}`.
- An instance has its asset's components, and a default one for each component its class declares
  (`#!components`, below) that the asset file lacks. It changes their values only: one it has
  beyond them isn't saved (with a warning), and one it lacks comes back on load. Scenes written
  before this kept `added` and `removed` lists: an added component the base has is read as its
  overrides, the rest are dropped with a warning (Dungeon had one, a LightSource's Transform and
  Light, which its class declares).
- Script values (`properties`) were already linked to the asset this way.
- Objects not placed from an asset keep their `"components"` as before. So does an instance whose
  asset can't be read when the scene is saved. If the asset is missing when a scene loads, the
  instance gets its class's declared components with its overrides and a warning, and its
  overrides are kept for the next save.

`framework/placed_objects.hpp` does it on the JSON text cereal reads and writes, so it covers every
component type, Wren ones too: `PlacedObjects::Compact` after `Scene::Save` and `SaveToString`
(undo snapshots are compact too), `PlacedObjects::Expand` before `Scene::Load` and
`LoadFromString`, in the game as in the editor. It renumbers cereal's polymorphic type and pointer
ids to what cereal would have written. An asset's components are read once and re-read when the
file changes. `--migrate-assets` converts scenes written before this; Dungeon's 15 scenes hold 306
instances (most of their objects are placed by hand, not from assets). The self-test checks the overrides kept,
an asset change reaching instances, that instances keep their asset's components, older scenes'
added components, the renumbering, that every scene in the project expands and compacts back to
itself, and reverting a real instance's field and component in a loaded scene.

**In the Inspector**, an instance shows what it overrides:

- A blue bar in the margin marks each overridden field, and a component's header says
  "overridden".
- Right-click a marked field for **Revert to asset**, or a header for **Revert component to
  asset**. Under Script, "Overrides" lists the components it changes and **Revert to asset**
  reverts all of them except the Transform (where it stands in the scene).
- Reverting is one undo step. `PlacedObjects::ObjectOverrides(obj)` and
  `PlacedObjects::Revert(obj, "Light", "intensity")` do the work, on the object's components as
  cereal writes them.
- Values are compared as the floats components keep, so `0.2` written by hand in an asset and
  `0.20000000298023224` written by a component are the same value, not an override.
  `--migrate-assets` drops such overrides from scenes converted before; it rewrites a scene only
  when that changes it.

Not done yet: script values (`properties`) keep their own reset button. A `.gameobject` made from
another one still keeps its full components (assets aren't instances of each other).

## Components a class declares

A GameObject class lists its components before the class, so the engine and the editor know them
without running its constructor:

```wren
#!components(Transform, MeshFilter, MeshRenderer, Collider)
#!optional(Light)
class Barrel is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _light = component(Light)   // null when the asset adds none
    }
}
```

- Read when the class is registered, with its base classes' (`GameObjectMetaData::components`,
  `optional`); a name that isn't a component is reported. Shown in View > Types.
- `GameObjectBase` adds the declared components and the ones in the object's data, in component
  order (Transform, MeshFilter, MeshRenderer, Animator, CharacterController, Collider, RigidBody,
  Attributes, Light, Camera, AudioSource, AudioListener, Spline), with the saved values copied in,
  before the constructor runs. `Initialize` copies the values again afterwards, so saved values
  still win over what a constructor sets (as before). Measured on Dungeon: no difference in load
  time.
- `component(Type)` returns the object's component or null. `addComponent` still works at run
  time and returns the existing component when there is one, so scripts written the old way run.
- Declared components are required. A `.gameobject` asset can add any other component the engine
  runs by itself and remove those it added (Inspector: **Add Component**, right-click a header for
  **Remove component**; declared ones say "required"); `#!optional` ones come first in the menu.
  Opening an asset shows a default for any declared component its file lacks
  (`GameObject::AddDeclaredComponents`), written with the next edit. A scene object not placed from
  an asset can add and remove components the same way, as one undo step each.
- Instances can't add or remove components (above). To discuss: letting them add data components.
- Dungeon's 20 GameObject classes declare their components; `--migrate-assets` gives each
  `.gameobject` the components its class declares (Sun.gameobject was the one without).

## Asset Editor

View > Asset Editor, or double-click a `.gameobject`, `.skeleton` or `.animation` in Assets (or "Open in Asset Editor" in the Inspector). Tabs like the Script Editor's, for watching an asset while you change it. The Inspector keeps the controls.

- **Working copy.** While an asset is open in a tab, the Inspector edits the tab's copy. Nothing is written until Ctrl+S. The tab shows `*` until then, and has its own undo (Ctrl+Z / Ctrl+Y over the tab or the Inspector). Closing a changed tab asks first, and so does quitting.
- **GameObject.** Shows the object's meshes in 3D with a studio light rig (key, fill and back), optionally its own Light, and its Animator's clips playing. Right-drag or Alt+drag orbits, middle-drag pans, the wheel zooms, F frames.
- **Saving a .gameobject changes every object placed from it**: scenes keep only their overrides (below), so other scenes get the change when they load. The open scene's instances are brought up to date at once (`PlacedObjects::SaveAsset`: overrides taken against the asset as it was, applied to it as it is now).
- **Skeleton.** Bones drawn over a `.gameobject` that uses the skeleton, in bind pose. Click a joint (or pick one in the Inspector's bone tree) to add a socket, then move or rotate it with the gizmo or the Inspector. Sockets are saved in the `.skeleton`, and reimporting keeps them. In Wren: `animator.getSocketMatrix("name")` (a bone's name works too).
- **Animation.** Plays on a `.gameobject` that uses the clip, or one using a skeleton imported from the same file. Falls back to bones only.
  - The timeline has transport, speed and loop controls, plus a draggable playhead.
  - Events are diamonds: double-click to add, drag to move, right-click to delete.
  - Events are saved in the `.animation`. An Animator lists the ones its playheads passed in `animator.events` (Wren) each frame. `animator.time` reads and sets the playhead.
- **Rendering.** `Renderer::BeginPreview / AddPreviewRenderer / AddPreviewLight / EndPreview` replace the frame's draws and lights with asset data. `RenderView::preview` (`view.isPreview` in Wren pipelines) leaves out the scene's particles and gizmo lines. `PreviewViewport` holds the targets and orbit camera.

Not done yet:
- A `.gameobject` with no stored components (the script adds them in its constructor) shows nothing; the constructor isn't run for the preview.
- Particle effects have no tab yet.
- Edits to a file made elsewhere while its tab is open aren't picked up.
- `GetBounds` scales the radius by the X axis only.

## Asset formats

Every asset of ours has a JSON format, so people and AI tools can read, diff and write them;
packaging may store them as compressed binary later. Done so far:

| Type | Format |
|---|---|
| .scene, .gameobject, .material, .data, .inputmap | JSON (cereal), header in `"meta"` |
| .skeleton | JSON, written by hand: `"bones"` in index order (meshes' bone weights refer to them by index), each `{ name, parent, local, offset }` with column-major matrices as 16 numbers; `"sockets"`, each `{ name, bone, position, rotation, scale }` |
| .animation | JSON, written by hand: `name`, `duration` and `ticksPerSecond`; `"events"`, each `{ time (seconds), name }`; `"channels"` by bone name, each with `position` `[tick, x, y, z]`, `rotation` `[tick, x, y, z, w]` and `scale` `[tick, x, y, z]` keys, one per line |
| .shader | text, no header: found by its file name |
| .mesh, .texture | still binary (`GRES` header, then cereal's portable binary) |

Numbers are written in the shortest form that reads back to the same float, so a load and save
change nothing (the self-test checks this for every skeleton and animation in the project).
Sockets and events are ours, not the model's: reimporting keeps them.

**Text or binary, one extension.** `.skeleton` and `.animation` also have a binary form: the
`GRES` header, then cereal's portable binary, with sockets and events at the end. Loading tells the
two apart by the first byte, the way MiniSynth's `.mss` files work. Each file remembers its form,
and saving keeps it, so a clip written by hand or by AI stays text.
- **Import settings live in the header** of each imported output: `"meta": { ..., "import": { "format": "binary" } }`, in the JSON header and in the binary one alike (a model has no header of its own, so its outputs carry its settings). Reimports read them back; saves keep them.
- A model's Inspector has "Animations as: JSON text / Binary" for all its clips and rigs; a clip's or rig's Inspector shows its form with "Save as binary" / "Save as JSON". Both rewrite the files and record the form in their headers.
- "Binary Imported Animations" in the game settings (off by default) is the form for outputs with no setting yet (a model's first import). `--migrate-assets` puts imported outputs in their header's form, else that default. Files made by hand are left alone.
- The registry reads a binary file's header under the JSON extension, and the migration rewrites
  only the header of a binary file.
- Binary isn't byte-stable: bone and channel maps are hash maps and keep no order. The self-test
  compares binary files through their JSON form.

Dungeon's 769 imported clips and rigs are text in the repo. In the working copy they take 127 MB
as text and 34 MB as binary. Switching to binary and back gave back every file byte for byte.

## Build order

1. **Core:** AssetId, yyjson and json.hpp, headers, registry and scan cache, ResourceCache with slot
   handles, tracking, deferred collect, and type registration. The new Resource reference
   serialization, with the converter able to read the old format.
2. **Convert Dungeon:** run the converter, then check that the game and editor run on the
   converted data, that editor moves keep references, and that packaging works.
3. **Editor resource view:** the four tabs above, plus the header in the asset inspector.
4. **Inline resources in the inspector:** New / Make inline / Save as file on resource slots,
   Material first, and the `resources` section in .gameobject and .scene.

Each step builds, runs and is committed on this branch. Nothing is merged into main or pushed
without the user's OK.
