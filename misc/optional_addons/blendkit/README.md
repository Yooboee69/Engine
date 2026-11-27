# BlendKit (optional, NOT bundled)

**BlendKit** is a community asset browser (models, materials, HDRIs) for Godot, made by Blender Kit s.r.o.
This folder contains **no BlendKit code**. It only explains how to use the add-on you supplied
(`blendkit-godot_v0.7.2.zip`) with this engine, and records what was and was not checked.

## Why it is not bundled

* It is a **separate project** under **GPL-2.0**; VOXEL ENGINE is MIT. They are kept apart on purpose:
  copying the add-on into the engine source would mix the two licences and make the source tree harder to
  reuse. Installing it into a *project* (below) keeps them separate.
* The `logo/` folder carries its own licence: the BlendKit logo is a **trademark of Blender Kit s.r.o.** and is
  not covered by the GPL. It must not be reused to suggest that VOXEL ENGINE is endorsed by BlendKit.
* It runs **seven opaque executables** (the "client", v1.13.6, listed in `SHA256SUMS.txt`) that talk to
  `https://blendkit.com` and to a local port on `127.0.0.1`. Shipping and auto-starting somebody else's
  binaries inside an engine download is not something to do silently, so it is opt-in.
* Source of the add-on, according to its own `plugin.gd`: <https://github.com/BlenderKit/bk_godot>.
  I did not check that the shipped binaries are built from that source.

## How to use it (per project)

1. Unzip your original `blendkit-godot_v0.7.2.zip` and copy the folder `addons/blendkit` into your project's
   `addons/` folder.
2. Open **Project > Project Settings > Plugins** and tick **Blendkit**.
3. Sign in and use the gallery as described in the add-on's own guide: <https://www.blendkit.com/blendkit-in-godot/>.

Nothing in VOXEL ENGINE enables it, loads it or depends on it. Downloaded assets are ordinary files (glTF,
images, ...) that the engine imports as usual; STL, PLY and `.vox` files go through the `extra_formats` module.

## Platform limits

The client is shipped for Windows (x86-64, arm64, and a Windows 7 build), macOS (x86-64, arm64) and Linux
(x86-64, arm64). **No Android build exists in the package**, so on Android/Termux the add-on's downloader is
not expected to work (not tested). Using the website in a browser and importing the downloaded files through
**Import Assets** is the practical route there.

## What was checked, and what was not

Checked (with the unmodified zip):

* SHA-256 of the archive as received, and of all seven client executables against the sizes and hashes in the
  add-on's own `manifest.json`: all seven match. `SHA256SUMS.txt` records them.
  This only proves the files are the ones the manifest describes. It does **not** show that they are safe: the
  manifest ships in the same archive.
* The add-on's licence texts (GPL-2.0 for the code, separate trademark terms for the logo) were read.
* The URLs above and the way the client is launched (a shell command started with `OS.create_process`,
  talking to `http://127.0.0.1:<port>`) were read in the GDScript. The scripts were **not audited**.

Not checked:

* The add-on was **never run**, in this engine or in any other. Whether it works with this engine's Godot 4.8
  base is unknown; its `plugin.cfg` only says version 0.7.2.
* The executables were not run, unpacked or analysed.
* Nothing was modified: the add-on is exactly as received.

Only download assets whose licence allows your use; each asset on BlendKit carries its own licence.
