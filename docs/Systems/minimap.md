# The minimap

With pictures: [Interface](../Tech/interface.md).

Top right of the HUD. `src/renderer/Minimap.cpp`, `src/renderer/MinimapCache.h`.

- **A plan per map.** 96 x 96 cells of a quarter metre: floor, furniture, water or nothing, plus how far the floor there is above
  or below you. It is read from collision (`World::planFloor`, `World::fits`), so a new map needs no authoring and a wall on the
  map is a wall in the world. What stops your head is a wall; what only stops your knees is drawn as furniture.
- **One storey at a time.** Indoors, a floor more than 1.3 m over or 1.6 m under your feet belongs to another storey and is left
  out. On open land the limits are 3 m and 12 m. A plan is made again when you climb, or when the map itself changes.
- **It runs on into the maps next door** (up to nine, only those that are resident).
- **Cost.** A plan is 1 to 2.5 ms, so in play it is made a third of a millisecond a frame (`MinimapCache::sliced`) and the old one
  stays up meanwhile. Pictures and tests make it at once. Painting is about a quarter of a millisecond.
- **What is marked:** doors amber, locked ones red, open ones faint; the way on as a cross, held at the rim when it is off the map;
  monsters within 6 m on your storey; the Cleanup detail and their sight once the CCTV patch is made; north.
- **Scale:** 4 pixels a metre indoors, 2 on an outdoor map.
- **Settings:** GAMEPLAY > MINIMAP (off, normal, large) and MINIMAP TURNS WITH YOU (off keeps north up). Saved as `minimap SIZE TURNS`.
- The headset draws no minimap.
- A map with a CHASE on it draws none either.

Check it with `--minimap-cache-test`, and look at it with `--map-shots=LIST --play-size`, which draws the HUD at the size the game is
played at.
