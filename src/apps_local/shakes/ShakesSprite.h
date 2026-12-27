#pragma once

// Zeichnet die Kampfbilder von der SD-Karte. Sie gehören nicht zur Firmware:
// Der Inhalt von kampfbilder-reader.zip liegt unter /shakes/kampfbilder/.

#include <GfxRenderer.h>

namespace shakes {

constexpr const char* kSpriteDir = "/shakes/kampfbilder";

// Ein Bild in `width` x `height` Pixeln ab (x, y), auf Wunsch gespiegelt. false,
// wenn die Datei fehlt oder kein 1-Bit-Bild ist.
bool drawSprite(const GfxRenderer& renderer, const char* figure, const char* face, int x, int y, int width, int height,
                bool mirrored);

}  // namespace shakes
