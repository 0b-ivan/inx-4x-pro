#include "PlayerProfileScreen.h"

#include <algorithm>
#include <cstdio>

#include "../ui/LocalI18n.h"
#include "PlayerAvatar.h"

namespace playerprofileui {
namespace {

const char* className(const player::PlayerClass value) {
  switch (value) {
    case player::PlayerClass::Commander:
      return toybox::localize("COMMANDER");
    case player::PlayerClass::Strategist:
      return toybox::localize("STRATEGIST");
    case player::PlayerClass::Tactician:
      return toybox::localize("TACTICIAN");
    case player::PlayerClass::FortuneSeeker:
      return toybox::localize("FORTUNE SEEKER");
    case player::PlayerClass::AllRounder:
      return toybox::localize("ALL-ROUNDER");
  }
  return toybox::localize("ALL-ROUNDER");
}

int iabs(const int value) { return value < 0 ? -value : value; }

void drawLine(const GfxRenderer& renderer, int x0, int y0, const int x1, const int y1, const bool ink = true) {
  const int dx = iabs(x1 - x0);
  const int sx = x0 < x1 ? 1 : -1;
  const int dy = -iabs(y1 - y0);
  const int sy = y0 < y1 ? 1 : -1;
  int error = dx + dy;

  while (true) {
    renderer.drawPixel(x0, y0, ink);
    if (x0 == x1 && y0 == y1) break;
    const int doubled = 2 * error;
    if (doubled >= dy) {
      error += dy;
      x0 += sx;
    }
    if (doubled <= dx) {
      error += dx;
      y0 += sy;
    }
  }
}

void radarPoint(const int cx, const int cy, const int radius, const int axis, const int percent, int& x, int& y) {
  static constexpr int kDx[6] = {0, 87, 87, 0, -87, -87};
  static constexpr int kDy[6] = {-100, -50, 50, 100, 50, -50};
  x = cx + (kDx[axis] * radius * percent) / 10000;
  y = cy + (kDy[axis] * radius * percent) / 10000;
}

void drawRadar(const GfxRenderer& renderer, toybox::Screen& screen, const fui::Rect& box,
               const player::StyleProfile& style) {
  const int cx = box.x + box.width / 2;
  const int cy = box.y + box.height / 2;
  // Keep labels and polygon inside the actual slot. The old fixed radius of 88
  // pushed labels into neighbouring sections on the 480x800 panel.
  const int radius = std::max(36, std::min(62, std::min(box.width / 4, box.height / 3)));

  static constexpr int kGridLevels[4] = {25, 50, 75, 100};
  for (const int level : kGridLevels) {
    int firstX = 0;
    int firstY = 0;
    int previousX = 0;
    int previousY = 0;
    for (int axis = 0; axis < 6; ++axis) {
      int x = 0;
      int y = 0;
      radarPoint(cx, cy, radius, axis, level, x, y);
      if (axis == 0) {
        firstX = x;
        firstY = y;
      } else {
        drawLine(renderer, previousX, previousY, x, y);
      }
      previousX = x;
      previousY = y;
    }
    drawLine(renderer, previousX, previousY, firstX, firstY);
  }

  for (int axis = 0; axis < 6; ++axis) {
    int x = 0;
    int y = 0;
    radarPoint(cx, cy, radius, axis, 100, x, y);
    drawLine(renderer, cx, cy, x, y);
  }

  const uint8_t values[6] = {style.strategy, style.tactics,   style.precision,
                             style.risk,     style.endurance, style.versatility};
  int pointsX[6]{};
  int pointsY[6]{};
  for (int axis = 0; axis < 6; ++axis) {
    radarPoint(cx, cy, radius, axis, values[axis], pointsX[axis], pointsY[axis]);
  }
  for (int axis = 0; axis < 6; ++axis) {
    const int next = (axis + 1) % 6;
    drawLine(renderer, pointsX[axis], pointsY[axis], pointsX[next], pointsY[next]);
    renderer.fillRect(pointsX[axis] - 1, pointsY[axis] - 1, 3, 3, true);
  }

  fui::TextStyle label;
  label.font = toybox::kSmallFont;
  label.align = fui::TextAlign::Center;
  label.color = fui::Color::Black;

  constexpr int16_t kLabelH = 18;
  constexpr int16_t kSideW = 92;
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(cx - 55), static_cast<int16_t>(cy - radius - 24), 110, kLabelH),
      toybox::localize("STRATEGY"), label);
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(cx + radius + 8), static_cast<int16_t>(cy - 48), kSideW, kLabelH),
      toybox::localize("TACTICS"), label);
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(cx + radius + 8), static_cast<int16_t>(cy + 30), kSideW, kLabelH),
      toybox::localize("PRECISION"), label);
  screen.target().text(fui::makeRect(static_cast<int16_t>(cx - 45), static_cast<int16_t>(cy + radius + 5), 90, kLabelH),
                       toybox::localize("RISK"), label);
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(cx - radius - kSideW - 8), static_cast<int16_t>(cy + 30), kSideW, kLabelH),
      toybox::localize("ENDURANCE"), label);
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(cx - radius - kSideW - 8), static_cast<int16_t>(cy - 48), kSideW, kLabelH),
      toybox::localize("VERSATILITY"), label);
}

}  // namespace

void buildPlayerProfile(toybox::Screen& screen, const Model& model, const GfxRenderer& renderer) {
  fui::HeaderProps header;
  header.title = toybox::localize("PLAYER PROFILE");
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);
  toybox::headerRule(screen);
  screen.insetContent(fui::Insets{toybox::kGutter * 3, toybox::kMargin, toybox::kMargin, toybox::kMargin});

  fui::TextStyle title;
  title.font = toybox::kUiFont;
  title.align = fui::TextAlign::Left;
  title.color = fui::Color::Black;

  fui::TextStyle small;
  small.font = toybox::kSmallFont;
  small.align = fui::TextAlign::Left;
  small.color = fui::Color::Black;

  const fui::Rect identity = screen.takeTop(96, toybox::kGutter);
  screen.target().stroke(identity, fui::Paint::solid(fui::Color::Black), toybox::kHairline, 10);

  constexpr int16_t kFace = 52;
  const fui::Rect face = fui::makeRect(static_cast<int16_t>(identity.x + toybox::kGutter),
                                       static_cast<int16_t>(identity.y + (identity.height - kFace) / 2), kFace, kFace);
  if (model.callsign != nullptr && model.callsign[0] != '\0') {
    player::drawAvatar(screen.target(), face, model.callsign, player::AvatarSize::Row);
  }

  const int16_t textX = static_cast<int16_t>(face.right() + toybox::kGutter);
  const int16_t textW = static_cast<int16_t>(identity.right() - toybox::kGutter - textX);
  screen.target().text(fui::makeRect(textX, static_cast<int16_t>(identity.y + 5), textW, 30), model.name, title);
  screen.target().text(fui::makeRect(textX, static_cast<int16_t>(identity.y + 38), textW, 20), model.callsign, small);
  screen.target().text(fui::makeRect(textX, static_cast<int16_t>(identity.y + 64), textW, 18),
                       model.guest ? toybox::localize("GUEST PROFILE") : toybox::localize("SAVED PROFILE"), small);

  // Progression uses three separate bands. Previously LEVEL/XP and class text
  // shared font bounds and visibly collided on real hardware.
  const fui::Rect progression = screen.takeTop(104, toybox::kGutter);
  screen.target().stroke(progression, fui::Paint::solid(fui::Color::Black), toybox::kHairline, 8);

  char levelLine[64]{};
  std::snprintf(levelLine, sizeof(levelLine), toybox::localize("LEVEL %u"),
                static_cast<unsigned>(model.progression.level));
  screen.target().text(fui::makeRect(progression.x + 10, progression.y + 7, 150, 28), levelLine, title);

  char xpLine[48]{};
  std::snprintf(xpLine, sizeof(xpLine), "%lu XP", static_cast<unsigned long>(model.progression.xp));
  fui::TextStyle rightSmall = small;
  rightSmall.align = fui::TextAlign::Right;
  screen.target().text(
      fui::makeRect(static_cast<int16_t>(progression.x + progression.width - 150), progression.y + 10, 140, 22), xpLine,
      rightSmall);
  screen.target().text(fui::makeRect(progression.x + 10, progression.y + 42, progression.width - 20, 20),
                       className(model.progression.playerClass), small);

  const uint32_t levelFloor = player::ProgressionSystem::xpForLevel(model.progression.level);
  const uint32_t levelCeiling = model.progression.level < player::ProgressionSystem::kMaxLevel
                                    ? player::ProgressionSystem::xpForLevel(model.progression.level + 1U)
                                    : levelFloor;
  const fui::Rect xpBar = fui::makeRect(static_cast<int16_t>(progression.x + 10),
                                        static_cast<int16_t>(progression.y + progression.height - 18),
                                        static_cast<int16_t>(progression.width - 20), 8);
  screen.target().stroke(xpBar, fui::Paint::solid(fui::Color::Black), 1, 0);
  if (levelCeiling > levelFloor && model.progression.xp >= levelFloor) {
    const uint32_t numerator = model.progression.xp - levelFloor;
    const uint32_t denominator = levelCeiling - levelFloor;
    const int fill = static_cast<int>((static_cast<uint64_t>(xpBar.width - 2) * numerator) / denominator);
    if (fill > 0) renderer.fillRect(xpBar.x + 1, xpBar.y + 1, fill, xpBar.height - 2, true);
  } else if (model.progression.level >= player::ProgressionSystem::kMaxLevel) {
    renderer.fillRect(xpBar.x + 1, xpBar.y + 1, xpBar.width - 2, xpBar.height - 2, true);
  }

  const fui::Rect battleship = screen.takeTop(124, toybox::kGutter);
  screen.target().stroke(battleship, fui::Paint::solid(fui::Color::Black), toybox::kHairline, 8);
  screen.target().text(fui::makeRect(battleship.x + 10, battleship.y + 6, battleship.width - 20, 28), "BATTLESHIP",
                       title);

  const char* rank = model.battleshipRank;
  if (rank == nullptr || rank[0] == '\0') rank = toybox::localize("NO RANK YET");
  screen.target().text(fui::makeRect(battleship.x + 10, battleship.y + 38, battleship.width - 20, 20), rank, small);

  char record[96]{};
  std::snprintf(record, sizeof(record), toybox::localize("%lu W   %lu L   %lu D   BEST %lu"),
                static_cast<unsigned long>(model.battleship.wins), static_cast<unsigned long>(model.battleship.losses),
                static_cast<unsigned long>(model.battleship.draws),
                static_cast<unsigned long>(model.battleship.bestStreak));
  screen.target().text(fui::makeRect(battleship.x + 10, battleship.y + 68, battleship.width - 20, 20), record, small);

  char nextRank[64]{};
  if (model.nextBattleshipRankWins > 0) {
    std::snprintf(nextRank, sizeof(nextRank), toybox::localize("NEXT RANK AT %lu WINS"),
                  static_cast<unsigned long>(model.nextBattleshipRankWins));
  } else {
    std::snprintf(nextRank, sizeof(nextRank), "%s", toybox::localize("MAX BATTLESHIP RANK"));
  }
  screen.target().text(fui::makeRect(battleship.x + 10, battleship.y + 96, battleship.width - 20, 18), nextRank, small);

  fui::Rect radar = screen.body();
  if (radar.height < 190) return;
  fui::TextStyle radarTitle = title;
  radarTitle.align = fui::TextAlign::Center;
  screen.target().text(fui::makeRect(radar.x, radar.y, radar.width, 26), toybox::localize("PLAY STYLE"), radarTitle);
  const fui::Rect radarPlot =
      fui::makeRect(radar.x, static_cast<int16_t>(radar.y + 30), radar.width, static_cast<int16_t>(radar.height - 30));
  drawRadar(renderer, screen, radarPlot, model.progression.style);
}

}  // namespace playerprofileui
