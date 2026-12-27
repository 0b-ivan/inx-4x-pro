#pragma once

#include <cstdint>
#include <string>

// Stand des offenen Buchs für den Reiter "Buch" im Schnellmenü.
struct BookNavInfo {
  std::string chapter;
  int page = 0;
  int pageCount = 0;
  int percent = 0;
  bool hasBookmarks = false;
  bool hasFootnotes = false;
};

enum class BookNav : uint8_t { None, Contents, Bookmarks, ToggleBookmark, Footnotes, Percent, PrevChapter, NextChapter };
