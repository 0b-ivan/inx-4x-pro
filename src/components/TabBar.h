#pragma once

#include <Icon.h>

class GfxRenderer;
class MappedInputManager;

// Die Leiste am unteren Rand mit den vier Bereichen des Geräts.
namespace tabbar {

enum class Tab { Read, Games, Apps, Settings };

constexpr int kHeight = 88;

// Zeichnet die Leiste in die unteren kHeight Pixel.
void draw(const GfxRenderer& renderer, Tab selected);

// Wechselt den Bereich, wenn die Leiste angetippt wurde. true: der Aufrufer
// wurde ersetzt und darf nichts mehr tun.
bool handle(GfxRenderer& renderer, MappedInputManager& mappedInput, Tab current);

// Zeichnet ein aufrechtes freeink-Icon in Schwarz oder Weiß.
void drawIcon(const GfxRenderer& renderer, const freeink::Icon& icon, int x, int y, bool black = true);

}  // namespace tabbar
