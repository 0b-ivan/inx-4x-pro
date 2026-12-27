#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

// Dekodiert ein WebP in Graustufen, verkleinert auf höchstens maxW x maxH bei
// gleichem Seitenverhältnis. Nur die Helligkeit wird behalten: das Panel zeigt
// ohnehin keine Farbe.
bool webpToGray(const uint8_t* data, size_t len, int maxW, int maxH, std::vector<uint8_t>& gray, int& width,
                int& height);
