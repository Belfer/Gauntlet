---
title: Packaging your game
sidebar_label: Packaging
---

Packaging puts the player, your project file and your assets into one folder that runs on its own. The assets are compressed into a pack file. You don't need a compiler: the editor ships with the player it packages.

## From the editor

1. Save your scenes. The package takes the scenes and scripts as they are on disk.
2. Choose **File > Package game...**. The Package Game panel opens.
3. Check the fields:

   | Field | What it is |
   |---|---|
   | Output folder | Where the package goes. It starts as the project's `package/` folder. |
   | Leave out | Asset files to leave out, separated by `;`. It starts as `*.fbx;*.png`. |
   | Pack assets | Compresses the assets into `paks/base.gpak` (on by default). Off copies them as loose files into `assets/`, which is handy for checking what a package holds. |
   | Encrypt | Encrypts the pack (on by default). See [encryption](#encryption) below. Saved in the project settings. |
   | Also make a .zip | Zips the package as well. |

   The panel shows the folder it will make, and the zip.
4. Click **Package**. A progress bar shows each file as it's cooked and compressed.

When it's done the panel says how many assets it packed, how much smaller they got, how many came from the cook cache, and how many files it left out. **Show in folder** opens the output folder. **Run it** starts the packaged game (Windows only).

Packaging is off while the game is playing. Stop it first.

The output folder, Pack assets and the zip choice are your own editor settings. **Leave out** is the project setting **Package Exclude**, saved in the `.project` file, so everyone packaging the project, and the CMake packaging below, uses the same list.

:::caution
A Debug build of the editor packages a Debug player, and the panel warns you. Use a release download, or a Release build, for packages you share.
:::

## What's in a package

The package is named after the project's **Title** setting, without its spaces:

```
package/
  MyGame/
    MyGame.exe         the player, renamed after the title
    paks/base.gpak     everything in assets/ except the Leave out patterns, compressed,
                       and the project settings
    *.dll              SDL and the Microsoft C++ runtime (Windows)
  MyGame.zip
```

On Linux the player has no extension, there are no DLLs, and the archive is `MyGame.tar.gz`.

Characters that can't be in a file name (`< > : " / \ | ? *`) are replaced with `_` in the executable's name.

With **Pack assets** off there is an `assets/` folder in place of `paks/`, and the project settings are in `MyGame.project` beside the player.

The project settings ship inside the pack, encrypted along with everything else, so players can't change how the game behaves by editing a file. They ship without the settings only the editor uses: the **Cook** and **Package** settings and the project id. A patch carries the settings too when they changed, so a patch can change them.

### The pack

`base.gpak` holds each asset as its own compressed blob (zstd), so the game reads only the files it loads and never unpacks the whole thing. Files that are already compressed, such as `.ogg` sounds, are stored as they are. Gilded Sin's 204 MB of assets pack into 23 MB.

Compressing takes the most time, so the compressed blobs are kept in the project's `user/cook_cache/` folder, keyed by each file's contents. Packaging again only compresses the files that changed: Gilded Sin packages in about 15 seconds the first time and a few seconds after. The folder can be deleted at any time.

To see what a pack holds, and check that every file in it is intact, or to unpack it for debugging:

```sh
GauntletEditor --pak-list path/to/MyGame/paks/base.gpak --verify "path/to/My Game.project"
GauntletEditor --pak-extract path/to/MyGame/paks/base.gpak path/to/folder "path/to/My Game.project"
```

An encrypted pack needs its key: give the project (its stored key), `--key <64 hex digits>`, or set `GAUNTLET_SECRET_PACK_KEY`. Extracting leaves the secrets out.

### Textures

In the editor, textures are plain RGBA (4 bytes a pixel). In the pack they are **cooked** into a format the GPU reads compressed, so they take less video memory and load faster. Gilded Sin's character textures go from 4 MB to 1 MB of GPU memory each.

| Format | What it keeps | GPU memory |
|---|---|---|
| `auto`, `bc7` | RGBA, close to the source (flat colour palettes stay exact) | 1 byte a pixel |
| `bc1` | RGB, colours rounded to 5:6:5 bits, no alpha | half a byte a pixel |
| `bc4` | red only (masks, roughness); reads as (r, 0, 0, 1) | half a byte a pixel |
| `bc5` | red and green (normal maps whose shader rebuilds z) | 1 byte a pixel |
| `rgba8` | exactly as imported (UI, pixel art) | 4 bytes a pixel |

The project's defaults are in Settings: **Cook Texture Format** (`auto`), **Cook Texture Mips** (off) and **Cook Texture Max Size** (0, keep the size). Any texture can override them under **Cook (packaging)** in its Inspector, which also shows what it will ship as. The settings are saved in the texture's header, so reimporting keeps them.

- **Mips** adds a full chain of smaller copies: distant surfaces look smoother and draw faster, for a third more memory. Off draws textures as the editor does.
- **Max size** scales a texture down by halves until it fits, for a smaller package.
- Textures whose sides aren't multiples of 4 stay `rgba8`.

Every desktop GPU has the BC formats. A device without one (ARM Chromebooks, for instance) decodes it to RGBA when it loads, so the game still runs; the log says which formats it has. Cooked textures are kept in the cook cache like the rest, so only changed textures are cooked again.

### Meshes

Packaged meshes are cooked too ([meshoptimizer](https://github.com/zeux/meshoptimizer)): vertices that are identical are merged, and triangles and vertices are put in the order the GPU processes fastest (fewer vertex shader runs, less overdraw, fewer memory fetches). They are stored compactly, at about a fifth of the size: Gilded Sin's 359 meshes go from 25 MB to 5 MB.

The cook doesn't change the geometry: the same triangles, with the same winding, over the same positions. Anything that relies on a mesh's vertex order or count would see a difference: turn **Cook Meshes** off in Settings, or for one mesh add `"cook": { "optimize": "off" }` to its header.

Every mesh, packaged or not, now uses a 44-byte vertex on the GPU instead of 92: positions and UVs stay full floats, normals, tangents, colours and skin weights are stored as 8-bit values (normals to within half a degree), and bone indices as 16-bit integers. Shaders read the same inputs as before.

### Animations

Packaged animation clips are cooked as well. Keys that the clip would land on anyway are dropped: a key goes when leaving it out moves no bone by more than 0.05° (rotation) or by more than a ten-thousandth of the clip's size (position), checked along the whole stretch it covered. A track that never changes keeps one key. Rotations are then stored in 7 bytes instead of 16. Gilded Sin's clips go from 129 MB of JSON to 11 MB cooked, 5 MB in the pack.

To keep every key, turn **Cook Animations** off in Settings, or for one clip add `"cook": { "optimize": "off" }` to its header. Clips are then still stored in their compact binary form.

### Shaders

[Slang shaders](../guides/assets-and-materials.md#slang-shaders) are cooked for the package's GPU: GLSL ES. The package gets the cooked shader in place of its source, and the `.slang` files they include are left out, since the game never reads them. Cooking uses the tools the editor comes with (`slangc` and `spirv-cross`, in its `tools` folder), and a shader that doesn't cook stops packaging with Slang's messages. Cooked shaders go in the cook cache's `shaders` folder. GLSL shaders are packed as they are.

### Encryption

With **Encrypt** on, every file in the pack and the list of their names are encrypted (XChaCha20-Poly1305) with the project's **pack key**, and the key is written into the packaged player. The pack can't be opened with archive tools, a file that was changed fails to load, and a pack only opens in the player it was packaged with.

The first time you package with Encrypt on, the editor makes a random pack key and keeps it for you in Settings > Secrets (below). Keep it if you'll patch a released game: a patch has to use the same key.

:::note What encryption doesn't do
Any key a game needs to run is inside the game. Encryption stops casual copying of your assets and makes tampering show, but someone determined can still get at them. Never put anything in a game that must stay secret from its players, such as server credentials.
:::

### The hardened player

The standard player is the same program for every Gauntlet game, and the engine's source is open, so anyone can see where it keeps the key. A tool written for one Gauntlet game would then open them all. The **hardened player** has no key slot: it gets the key back with code generated for your game alone, so each game takes its own reverse engineering. It still doesn't stop someone who runs your game under a debugger.

1. Write the project's key code (it makes the pack key if the project has none yet):

   ```
   GauntletEditor path/to/Name.project --harden path/to/Name/user/hardened/hardened_key.cpp
   ```

   The file holds the key, obfuscated. Keep it out of version control: the project's `user/` folder is a good place. Every run writes a different program for the same key.

2. Build with it. CMake builds `GauntletHardened` next to the player:

   ```
   cmake --preset windows -DGAUNTLET_HARDENED_KEY=path/to/hardened_key.cpp
   cmake --build --preset release
   ```

3. In File > Package Game, tick **Hardened player** under Encrypt (it's saved in the project as "Package Player"), or add `--hardened` to `--package`.

The packager checks that the hardened player was built for the project's current key, and refuses it otherwise. If you change the pack key, write the key code again and rebuild.

### Secrets

Some values a game needs must not be in its repository: online service credentials, such as an Epic Online Services client id and secret, and the pack key.

1. List the names your game needs in the **Secrets** project setting, separated by `;`: `EOS.ClientId; EOS.ClientSecret`. Only the names are saved in the `.project` file.
2. Open **Settings > Secrets**, type each value and press Enter. Values are kept for you alone, outside the project, in `%APPDATA%\Gauntlet Editor\secrets\` (encrypted with your Windows account) or `~/.local/share/Gauntlet Editor/secrets/` on Linux. They're never shown again; a value can be replaced or forgotten.
3. On a build server, set environment variables instead: `GAUNTLET_SECRET_` and the name in capitals, with `_` for anything that isn't a letter or digit (`GAUNTLET_SECRET_EOS_CLIENTID`, `GAUNTLET_SECRET_PACK_KEY`). They win over stored values.

Packaging puts the secrets in the encrypted pack, as an entry that no script and no file read can open; packaging stops if a declared secret has no value, or if the pack isn't encrypted. The engine reads them with `Secrets::Get` in C++. They aren't available to Wren scripts, on purpose.

The project's **Project Id** setting, made the first time a secret is saved, names the store. It isn't secret.

### Leaving files out

Each pattern in **Leave out** is matched against file names (not folders), ignoring case. `*` matches any run of characters and `?` matches one. Separate patterns with `;` (`,` works too).

The default, `*.fbx;*.png`, leaves out the source files the game never loads: models are loaded from the `.mesh`, `.material`, `.skeleton` and `.animation` files the importer makes, and images from `.texture` files. Add your own, such as `*.blend;*.psd;*.txt`. If you import `.glb` or `.obj` models, add those too.

### Packaging again

Packaging replaces the previous package in the same place. For safety, it only deletes a folder that looks like one of its own packages (it holds the player and `paks/base.gpak`, or the `.project` file, or is empty). If the folder exists and isn't a package, packaging stops and asks you to pick another folder.

On Windows, the zip is made with `tar.exe`, which comes with Windows 10 and later. If zipping fails, the package folder is still there.

### The package report

Each package writes `<Title>.report.json` next to the package folder (the **Report** button shows it): how long it took, the file count, the sizes before and after cooking and in the pack, how many files came from the cook cache, the sizes by file type, the 20 biggest files, and the names (never the values) of the secrets it included. Compare two reports to see what made a package grow.

### Patches

A patch pack holds only what changed since an earlier package, so players download a few kilobytes instead of the whole game. Set **Patch** to the folder of the package already released, and package. The new package gets that package's packs, plus `paks/patch_001.gpak` with every file whose cooked contents differ from the ones in those packs (new files included). Patch it again from the new package and you get `patch_002.gpak`, and so on. When nothing changed, no patch is made.

Ship the new `.gpak` to players who have the old package: the player reads `base.gpak` first and every other pack after it, in name order, and a file in a later pack replaces the one in an earlier pack. A patch must use the same pack key as the packs it patches. A file deleted from the project stays in the older packs: a patch can replace files but can't remove them.

## Running a packaged game

Double-click the executable. The player looks next to itself: when it finds `paks/base.gpak`, or an `assets/` folder and exactly one `.project` file, it plays that, starting in the project's **Main Scene**. A packed game takes its settings from its packs. It reads every `.gpak` in `paks/`; with both folders, files in a pack come first. If its packs can't be opened (damaged, or made for another build of the game), it says so and stops.

The packaged game keeps its own files per user, never in its folder:

| | Windows | Linux |
|---|---|---|
| Window size, save game, log | `%APPDATA%\MyGame\` | `~/.local/share/MyGame/` |

The folder is named after the Title. The game never writes its project settings. See [files](../reference/files.md).

To share the game, send the zip. The player needs a graphics driver with OpenGL ES 3.0 or newer, like the editor.

## From the command line

The editor can package from the command line, for scripts and build machines:

```sh
GauntletEditor "path/to/My Game.project" --package path/to/output
GauntletEditor "path/to/My Game.project" --package path/to/output --no-zip
GauntletEditor "path/to/My Game.project" --package path/to/output --loose
GauntletEditor "path/to/My Game.project" --package path/to/output --patch path/to/released
```

It does what the **Package** button does using the project's **Package Exclude**, and exits. `--loose` copies the assets as files instead of packing them, and `--patch` makes a [patch](#patches) against a released package. The exit code is 0 when it worked and 1 when it didn't, with the reason printed. It opens no window and needs no graphics driver, so it runs on build servers. See the [command line reference](../reference/command-line.md).

## With CMake

If you build Gauntlet from source, CMake can build and package in one go:

```sh
cmake --workflow --preset package          # Windows
cmake --workflow --preset package-linux    # Linux
```

This configures and builds Release, then zips the game, with its assets as loose files, into `out/package/<Title>-<version>-<platform>.zip` (`win64` or `linux`). It packages the project named in the top-level `CMakeLists.txt`, which is the Gilded Sin sample. It reads the Title and Package Exclude from that project's `.project` file, so the result matches the editor's.

To install the game into a folder instead of zipping it:

```sh
cmake --install out/build/windows --config Release --component game --prefix path/to/folder
```

See [building from source](../getting-started/build-from-source.md).
