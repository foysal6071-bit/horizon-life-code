// Sunny Drift - graphics quality preset (0 = Low, 1 = Normal, 2 = High). Scales how far trees / fences / houses are drawn.
#pragma once
namespace Quality {
  static int level = 1;
  static int texQ = -1;                            // Settings > "Texture quality": -1 = follow the graphics preset, 0 low, 1 medium, 2 high
  static bool flat = false;                        // Settings > Graphics quality > "Super smooth": every tree is only a 2D picture, no grass / flowers / bushes, little tyre smoke
  static float bbDist = 200.f;                     // trees nearer than this are real 3D models, farther ones are 2D pictures that always face the camera
  static int grassMode = 0;                         // Settings toggles: 0 = mixed (3D near, 2D far), 1 = all grass 3D, 2 = all grass 2D
  static float soilTex = 1.f;                      // Settings > "Soil texture": 0 = smooth earth, 1 = normal, 2 = strong grain / pebbles / bumps
  static bool grassOff = false;                   // Settings > Graphics > "Grass" switch: off = no grass blades, tall grass or flowers at all (bushes stay)
  static float grassScale = 1.f;                  // Settings > "Grass distance": 0.2 .. 1 of the full grass / flower / tall-grass range
  static float viewScale = 1.f;                    // Settings > "World draw distance": 0.4 .. 2 x (houses, fences, lamps, boulders, tree detail ranges)
  static float texLite = 0.5f;                    // Horizon Valley ground texture economy: 1 = full detail ranges, 0.5 = lite (default, ~2x cheaper ground shader), 0.35 = very lite
  static float cellK = 1.f;                       // v487: 0.12 .. 1 - scales the per-frame grass / meadow cell budgets down when a frame is slow (no death spiral: slow frame -> more new cells at speed -> even slower)
  static float treeDist = 4000.f;                  // Settings > "Tree distance": how far away trees are still drawn (far ones as 2D pictures of the real tree)
  static bool billboards(){ return true; }         // far trees are always baked camera-facing pictures (never a dark flat shape)
  static float distScale(){ return (level == 0 ? 0.55f : (level == 2 ? 1.4f : 1.0f)) * viewScale; }   // Normal = the original look
}
