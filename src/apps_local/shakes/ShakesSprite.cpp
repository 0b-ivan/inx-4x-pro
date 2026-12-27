#include "ShakesSprite.h"

#include <HalStorage.h>
#include <Logging.h>
#include <PNGdec.h>

#include <cstdio>
#include <memory>
#include <new>

namespace shakes {
namespace {

struct Target {
  const GfxRenderer* renderer;
  int x, y, width, height;
  int sourceWidth, sourceHeight;
  bool mirrored;
  int next;  // nächste Zielzeile
};

void* openFile(const char* path, int32_t* size) {
  auto* file = new (std::nothrow) HalFile();
  if (file == nullptr) return nullptr;
  if (!Storage.openFileForRead("SHAKES", path, *file)) {
    delete file;
    return nullptr;
  }
  *size = static_cast<int32_t>(file->size());
  return file;  // closeFile() gibt ihn frei
}

void closeFile(void* handle) { delete static_cast<HalFile*>(handle); }

int32_t readFile(PNGFILE* png, uint8_t* out, const int32_t length) {
  return static_cast<HalFile*>(png->fHandle)->read(out, length);
}

int32_t seekFile(PNGFILE* png, const int32_t position) { return static_cast<HalFile*>(png->fHandle)->seek(position); }

// Eine Zeile der Quelle; nur schwarze Punkte, das Papier bleibt stehen.
int drawLine(PNGDRAW* line) {
  auto& to = *static_cast<Target*>(line->pUser);
  while (to.next < to.height && to.next * to.sourceHeight / to.height == line->y) {
    for (int i = 0; i < to.width; ++i) {
      const int from = i * to.sourceWidth / to.width;
      // Das Gerät liefert die Bits gepackt, der Simulator immer RGBA.
      const bool white = line->iPixelType == PNG_PIXEL_TRUECOLOR_ALPHA
                             ? line->pPixels[from * 4] > 127
                             : (line->pPixels[from >> 3] & (0x80 >> (from & 7))) != 0;
      if (white) continue;
      to.renderer->drawPixel(to.x + (to.mirrored ? to.width - 1 - i : i), to.y + to.next, true);
    }
    ++to.next;
  }
  return 1;
}

}  // namespace

bool drawSprite(const GfxRenderer& renderer, const char* figure, const char* face, const int x, const int y,
                const int width, const int height, const bool mirrored) {
  char path[96];
  snprintf(path, sizeof(path), "%s/figuren/%s-%s.png", kSpriteDir, figure, face);
  if (!Storage.exists(path)) return false;
  // Rund 40 KB, nur während des Zeichnens.
  std::unique_ptr<PNG> png(new (std::nothrow) PNG());
  if (!png) {
    LOG_ERR("SHAKES", "OOM: PNG decoder");
    return false;
  }
  if (png->open(path, openFile, closeFile, readFile, seekFile, drawLine) != PNG_SUCCESS) return false;
  bool ok = false;
  const int type = png->getPixelType();
  if ((type == PNG_PIXEL_GRAYSCALE && png->getBpp() == 1) || type == PNG_PIXEL_TRUECOLOR_ALPHA) {
    Target target{&renderer, x, y, width, height, png->getWidth(), png->getHeight(), mirrored, 0};
    ok = png->decode(&target, 0) == PNG_SUCCESS;
  } else {
    LOG_ERR("SHAKES", "not a 1-bit picture: %s", path);
  }
  png->close();
  return ok;
}

}  // namespace shakes
