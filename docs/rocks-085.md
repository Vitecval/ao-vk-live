# Rocks and world detail in 0.8.5

Natural rock surfaces use a cached, connected relief mesh. Original boundary joins,
walkable tops and ground contact remain fixed. The same geometry stays visible at
distance, with mipmapped photographic materials and fading fine normal detail.
Geometry generation is throttled and bounded to 6,000 triangles and a 64 MiB cache.

Raised bark additions are disabled. The approved tree models remain, with optional
hanging moss. The unfinished sound overhaul is excluded.

Validation covered connected surfaces, real boulder shapes, distant materials,
tree and moss toggles, lighting, grass, defaults and graphics menu organization.
