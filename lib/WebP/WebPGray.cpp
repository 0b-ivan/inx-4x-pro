#include "WebPGray.h"

#include "src/webp/decode.h"

bool webpToGray(const uint8_t* data, size_t len, int maxW, int maxH, std::vector<uint8_t>& gray, int& width,
                int& height) {
  WebPDecoderConfig config;
  if (!WebPInitDecoderConfig(&config) || WebPGetFeatures(data, len, &config.input) != VP8_STATUS_OK) return false;
  const int srcW = config.input.width;
  const int srcH = config.input.height;
  // Die Grenze hält eine kaputte oder riesige Datei davon ab, den Speicher zu sprengen.
  if (srcW <= 0 || srcH <= 0 || srcW > 4096 || srcH > 4096 || maxW <= 0 || maxH <= 0) return false;

  width = maxW;
  height = srcH * maxW / srcW;
  if (height > maxH) {
    height = maxH;
    width = srcW * maxH / srcH;
  }
  if (width < 1 || height < 1) return false;

  config.options.use_scaling = 1;
  config.options.scaled_width = width;
  config.options.scaled_height = height;
  config.output.colorspace = MODE_YUV;
  if (WebPDecode(data, len, &config) != VP8_STATUS_OK) {
    WebPFreeDecBuffer(&config.output);
    return false;
  }
  gray.resize(static_cast<size_t>(width) * height);
  const WebPYUVABuffer& yuv = config.output.u.YUVA;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      // Y läuft bei WebP von 16 bis 235.
      const int v = (yuv.y[y * yuv.y_stride + x] - 16) * 255 / 219;
      gray[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(v < 0 ? 0 : v > 255 ? 255 : v);
    }
  }
  WebPFreeDecBuffer(&config.output);
  return true;
}
