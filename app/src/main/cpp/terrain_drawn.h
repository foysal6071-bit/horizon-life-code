#pragma once
#include <vector>
// heights of the SIMPLIFIED river-patch mesh that is really drawn (filled by BridgeGL::init), on the full patch grid.
// Own header: bridge_render.h writes it and is included before terrain.h.
namespace Terrain { static std::vector<float> gDrawnH; }
