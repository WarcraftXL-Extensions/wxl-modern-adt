# wxl-modern-adt

A [WarcraftXL](https://github.com/WarcraftXL/wxl-core) extension that reads the terrain files of newer clients natively. The 3.3.5a client opens one file per map tile; a newer tile is split in several files (root, textures, objects) and its names, layers, liquids and placements differ. This extension replaces the client's terrain loading, queries and draw with native code that fills the client's own structures directly, with no conversion step.

Build: `./build.sh` (add `--test` to run the tests under wine).

Documentation: `wxl_docs/extensions/wxl-modern-adt/`.
