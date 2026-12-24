#include "ShelfScreen.h"

namespace shelfui {

int pageFor(const int selected, const int rowsPerPage) {
  if (rowsPerPage <= 0 || selected <= 0) return 0;
  return selected / rowsPerPage;
}

int pageCountFor(const int itemCount, const int rowsPerPage) {
  if (rowsPerPage <= 0 || itemCount <= 0) return 1;
  return (itemCount + rowsPerPage - 1) / rowsPerPage;
}

int rowForPage(const int page, const int rowsPerPage) {
  if (rowsPerPage <= 0 || page <= 0) return 0;
  return page * rowsPerPage;
}

int resumeRowFor(const int rememberedRow, const int itemCount) {
  if (itemCount <= 0 || rememberedRow <= 0) return 0;
  return rememberedRow >= itemCount ? itemCount - 1 : rememberedRow;
}

int pageStep(const int page, const int pageCount, const int delta) {
  if (pageCount <= 1) return 0;
  // Modulo of a negative left operand is negative in C++, so the step is
  // normalised into 0..pageCount-1 before it is added.
  const int step = ((delta % pageCount) + pageCount) % pageCount;
  const int from = page < 0 ? 0 : page % pageCount;
  return (from + step) % pageCount;
}

int pageStepClamped(const int page, const int pageCount, const int delta) {
  if (pageCount <= 1) return 0;
  const int from = page < 0 ? 0 : (page >= pageCount ? pageCount - 1 : page);
  const int to = from + delta;
  if (to < 0) return 0;
  return to >= pageCount ? pageCount - 1 : to;
}

}  // namespace shelfui
