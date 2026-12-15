Rubi-Ka Horizon 0.8.18

- Fixed a renderer crash when a cached leaf shadow referred to an HD texture that had been released.
- Spread HD foliage uploads across frames. Existing foliage stays visible until the new textures are ready.
- Reuse unchanged local shadow faces for static, opaque scenery and skip empty pixels when compositing the interface.
- Added Detailed Performance Costs under Display & performance in Horizon and in the game. It shows GPU time for terrain, scenery, grass, shadows, and other rendering passes.
