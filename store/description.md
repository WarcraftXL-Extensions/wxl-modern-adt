# Modern ADT

The terrain of newer versions of the game loads and draws in your 3.3.5a client as it was made.
The extension reads the newer files directly: nothing is converted, and your files stay as they are.

- **Newer maps load.** Maps and tiles made for later clients load whole, with their textures, holes, ground clutter,
  liquids, placed buildings and props, and the far terrain on the horizon. A tile that cannot be read is left empty
  instead of crashing the game.
- **Richer ground.** Up to eight textures blend on a patch of ground, each at its own scale, and textures meet by their
  height where the map asks for it, so rock and grass no longer fade into each other.
- **Retail water.** Water is drawn with the waves, colours, foam and refraction of the newer client, and newer liquids
  such as swamp and fel have their own look. Footstep splashes and ripples use the newer effects.
- **Retail fog.** Newer maps get their height fog, their fog banks and their fog clouds, and a dense fog wall hides the
  edge of a map that is only partly playable.
- **Lit by the map's lamps.** The ground is lit by all the lamps placed on the map around it, not only the three
  nearest.
- **Sounds of the place.** The ambient sounds placed on newer maps play where they belong.
- **Lighter far away.** Small props far from you are created only when they could be seen, and released again behind
  you, so large maps hold less in memory.

The shaders are compiled the first time you start the game, which can take a moment, and kept for the next starts.

## Works with

- wxl-db2 supplies the file names and the game tables that newer maps use. Without it, only files stored under their
  numbered names are found, and the newer sounds and water effects are not added.
- wxl-modern-scene supplies the depth, the fog and the lamps the extension draws with. Without it, the water and the
  fog stay as the client draws them.
- wxl-modern-wmo draws the far buildings on the horizon, when that option is turned on.

## Requirements

WarcraftXL on a 3.3.5a client, build 12340. A Direct3D 9 renderer. The shader compiler `d3dcompiler_47.dll` for the
first start; if it is missing, the client's own shaders draw the terrain and the water, and the fog is not drawn.

Every setting is in the `ModernAdt` section and is described in the documentation.
