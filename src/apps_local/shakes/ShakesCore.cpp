#include "ShakesCore.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace shakes {
namespace {

constexpr char kKeyId[] = "0-00000000000000";
constexpr uint8_t kKey[16] = {'[', '_', '/', '$', 'V', 'V', '&', '*', 'Q', 'g', '&', ')', 'r', '?', '~', 'g'};
constexpr uint8_t kIv[16] = {'j', 'X', 'T', '#', '/', 'v', 'z', ']', '3', ']', '5', 'X', '7', 'J', 'l', '\\'};
constexpr char kSalt[] = "ahHoj2woo1eeChiech6ohphoB7Aithoh";
constexpr char kNoSession[] = "00000000000000000000000000000000";

constexpr uint8_t kSbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76, 0xca, 0x82, 0xc9,
    0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0, 0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f,
    0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15, 0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07,
    0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75, 0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3,
    0x29, 0xe3, 0x2f, 0x84, 0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58,
    0xcf, 0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8, 0x51, 0xa3,
    0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2, 0xcd, 0x0c, 0x13, 0xec, 0x5f,
    0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73, 0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88,
    0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb, 0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac,
    0x62, 0x91, 0x95, 0xe4, 0x79, 0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a,
    0xae, 0x08, 0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a, 0x70,
    0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e, 0xe1, 0xf8, 0x98, 0x11,
    0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf, 0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42,
    0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16};

uint8_t xtime(const uint8_t v) { return static_cast<uint8_t>((v << 1) ^ ((v & 0x80) ? 0x1b : 0)); }

uint32_t rotl(const uint32_t v, const int bits) { return (v << bits) | (v >> (32 - bits)); }

void sha1Block(const uint8_t block[64], uint32_t h[5]) {
  uint32_t w[16];
  for (int i = 0; i < 16; ++i) {
    w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) | (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
           (static_cast<uint32_t>(block[i * 4 + 2]) << 8) | block[i * 4 + 3];
  }
  uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
  for (int i = 0; i < 80; ++i) {
    if (i >= 16) w[i & 15] = rotl(w[(i + 13) & 15] ^ w[(i + 8) & 15] ^ w[(i + 2) & 15] ^ w[i & 15], 1);
    uint32_t f, k;
    if (i < 20) {
      f = (b & c) | (~b & d);
      k = 0x5a827999;
    } else if (i < 40) {
      f = b ^ c ^ d;
      k = 0x6ed9eba1;
    } else if (i < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8f1bbcdc;
    } else {
      f = b ^ c ^ d;
      k = 0xca62c1d6;
    }
    const uint32_t t = rotl(a, 5) + f + e + k + w[i & 15];
    e = d;
    d = c;
    c = rotl(b, 30);
    b = a;
    a = t;
  }
  h[0] += a;
  h[1] += b;
  h[2] += c;
  h[3] += d;
  h[4] += e;
}

bool equalsIgnoreCase(const char* a, const char* b) {
  for (; *a != '\0' && *b != '\0'; ++a, ++b) {
    const char x = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + 32) : *a;
    const char y = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + 32) : *b;
    if (x != y) return false;
  }
  return *a == *b;
}

bool isSpace(const char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; }

}  // namespace

void sha1Hex(const char* data, const size_t length, char out[41]) {
  uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
  const auto* bytes = reinterpret_cast<const uint8_t*>(data);
  size_t done = 0;
  for (; done + 64 <= length; done += 64) sha1Block(bytes + done, h);
  uint8_t block[64] = {};
  const size_t rest = length - done;
  memcpy(block, bytes + done, rest);
  block[rest] = 0x80;
  if (rest >= 56) {
    sha1Block(block, h);
    memset(block, 0, sizeof(block));
  }
  const uint64_t bits = static_cast<uint64_t>(length) * 8;
  for (int i = 0; i < 8; ++i) block[63 - i] = static_cast<uint8_t>(bits >> (8 * i));
  sha1Block(block, h);
  for (int i = 0; i < 5; ++i) snprintf(out + i * 8, 9, "%08x", static_cast<unsigned>(h[i]));
}

// Nur Verschlüsseln: der Server antwortet im Klartext. Eigene Fassung, weil
// Gerät, Simulator und Host-Test keine gemeinsame Kryptobibliothek haben.
void aes128EncryptBlock(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]) {
  uint8_t round[16];
  uint8_t state[16];
  memcpy(round, key, 16);
  for (int i = 0; i < 16; ++i) state[i] = static_cast<uint8_t>(in[i] ^ round[i]);
  uint8_t rcon = 1;
  for (int r = 1; r <= 10; ++r) {
    // Nächster Rundenschlüssel.
    for (int i = 0; i < 4; ++i) round[i] = static_cast<uint8_t>(round[i] ^ kSbox[round[12 + (i + 1) % 4]]);
    round[0] = static_cast<uint8_t>(round[0] ^ rcon);
    for (int i = 4; i < 16; ++i) round[i] = static_cast<uint8_t>(round[i] ^ round[i - 4]);
    rcon = xtime(rcon);
    // SubBytes und ShiftRows in einem Schritt.
    uint8_t t[16];
    for (int i = 0; i < 16; ++i) t[i] = kSbox[state[(i + 4 * (i % 4)) % 16]];
    if (r < 10) {
      for (int c = 0; c < 4; ++c) {
        const uint8_t* s = t + c * 4;
        const uint8_t all = static_cast<uint8_t>(s[0] ^ s[1] ^ s[2] ^ s[3]);
        for (int i = 0; i < 4; ++i) {
          state[c * 4 + i] = static_cast<uint8_t>(s[i] ^ all ^ xtime(static_cast<uint8_t>(s[i] ^ s[(i + 1) % 4])));
        }
      }
    } else {
      memcpy(state, t, 16);
    }
    for (int i = 0; i < 16; ++i) state[i] = static_cast<uint8_t>(state[i] ^ round[i]);
  }
  memcpy(out, state, 16);
}

bool normalizeServer(const char* input, char* out, const size_t cap) {
  if (input == nullptr) return false;
  while (isSpace(*input)) ++input;
  size_t length = strlen(input);
  while (length > 0 && isSpace(input[length - 1])) --length;
  if (length == 0) return false;
  for (size_t i = 0; i < length; ++i) {
    const auto c = static_cast<unsigned char>(input[i]);
    if (c <= ' ' || c >= 127 || c == '?' || c == '#') return false;
  }
  const char* scheme = strstr(input, "://") == nullptr ? "https://" : "";
  const int written = snprintf(out, cap, "%s%.*s", scheme, static_cast<int>(length), input);
  if (written <= 0 || static_cast<size_t>(written) >= cap) return false;
  if (strncmp(out, "https://", 8) != 0 && strncmp(out, "http://", 7) != 0) return false;
  size_t end = static_cast<size_t>(written);
  const auto trimSlashes = [&] {
    while (end > 0 && out[end - 1] == '/') out[--end] = '\0';
  };
  trimSlashes();
  if (end > 8 && strcmp(out + end - 8, "/req.php") == 0) {
    end -= 8;
    out[end] = '\0';
    trimSlashes();
  }
  return strstr(out, "://") != nullptr && strlen(strstr(out, "://") + 3) > 0;
}

bool validArgument(const char* text) {
  if (text == nullptr || *text == '\0') return false;
  return strpbrk(text, "/|:") == nullptr;
}

bool buildUrl(const char* server, const char* plain, char* out, const size_t cap) {
  const size_t length = strlen(plain);
  if (length == 0 || length > kPlainCap) return false;
  uint8_t cipher[kPlainCap + 16] = {};
  memcpy(cipher, plain, length);  // Aufgefüllt wird mit Nullbytes, nicht nach PKCS.
  const size_t padded = (length + 15) / 16 * 16;
  uint8_t chain[16];
  memcpy(chain, kIv, 16);
  for (size_t at = 0; at < padded; at += 16) {
    for (int i = 0; i < 16; ++i) chain[i] = static_cast<uint8_t>(chain[i] ^ cipher[at + i]);
    aes128EncryptBlock(kKey, chain, chain);
    memcpy(cipher + at, chain, 16);
  }

  const int head = snprintf(out, cap, "%s/req.php?req=%s", server, kKeyId);
  if (head <= 0 || static_cast<size_t>(head) >= cap) return false;
  size_t n = static_cast<size_t>(head);
  if (n + (padded * 4 + 2) / 3 + 1 > cap) return false;
  constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  uint32_t buffer = 0;
  int bits = 0;
  for (size_t i = 0; i < padded; ++i) {
    buffer = (buffer << 8) | cipher[i];
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      out[n++] = kAlphabet[(buffer >> bits) & 63];
    }
  }
  if (bits > 0) out[n++] = kAlphabet[(buffer << (6 - bits)) & 63];
  out[n] = '\0';
  return true;
}

bool buildLoginUrl(const char* server, const char* name, const char* password, const char* nonce, char* out,
                   const size_t cap) {
  if (!validArgument(name) || !validArgument(nonce) || password == nullptr || *password == '\0') return false;
  if (strlen(password) >= kPasswordCap) return false;
  // Beweis = sha1(sha1(Passwort + Salt) + Zufallswert). Ein App-Passwort des
  // Servers wird genauso behandelt wie ein Kennwort.
  char scratch[kPasswordCap + sizeof(kSalt) + 40] = {};
  char stored[41];
  int length = snprintf(scratch, sizeof(scratch), "%s%s", password, kSalt);
  sha1Hex(scratch, static_cast<size_t>(length), stored);
  length = snprintf(scratch, sizeof(scratch), "%s%s", stored, nonce);
  if (length <= 0 || static_cast<size_t>(length) >= sizeof(scratch)) return false;
  char proof[41];
  sha1Hex(scratch, static_cast<size_t>(length), proof);

  char plain[kPlainCap + 1];
  // Der Schrägstrich am Ende hält die Nullbytes vom letzten Argument fern.
  length = snprintf(plain, sizeof(plain), "%s|accountlogin:%s/%s/%s/", kNoSession, name, proof, nonce);
  if (length <= 0 || static_cast<size_t>(length) >= sizeof(plain)) return false;
  return buildUrl(server, plain, out, cap);
}

bool buildPollUrl(const char* server, const char* session, char* out, const size_t cap) {
  if (session == nullptr || strlen(session) != kSessionLen || !validArgument(session)) return false;
  char plain[kSessionLen + 16];
  snprintf(plain, sizeof(plain), "%s|poll:/", session);
  return buildUrl(server, plain, out, cap);
}

namespace {

bool buildSessionUrl(const char* server, const char* session, const char* command, char* out, const size_t cap) {
  if (session == nullptr || strlen(session) != kSessionLen || !validArgument(session)) return false;
  char plain[kSessionLen + 48];
  snprintf(plain, sizeof(plain), "%s|%s", session, command);
  return buildUrl(server, plain, out, cap);
}

}  // namespace

bool buildStartUrl(const char* server, const char* session, const int quest, const bool force, char* out,
                   const size_t cap) {
  if (quest < 1 || quest > 3) return false;
  char command[40];
  snprintf(command, sizeof(command), "playeradventurestart:%d/%d/", quest, force ? 1 : 0);
  return buildSessionUrl(server, session, command, out, cap);
}

bool buildFinishUrl(const char* server, const char* session, char* out, const size_t cap) {
  // 0: nicht überspringen.
  return buildSessionUrl(server, session, "playeradventurefinished:0/", out, cap);
}

bool buildBeerUrl(const char* server, const char* session, char* out, const size_t cap) {
  return buildSessionUrl(server, session, "playerbeerbuy:/", out, cap);
}

namespace {
// Arten in der Reihenfolge der getragenen Fächer.
constexpr int kWornTypes[kWorn] = {6, 3, 5, 4, 8, 7, 9, 10, 1, 2};
}  // namespace

int itemOffset(const int tap) {
  if (tap >= 1 && tap <= kWorn) return 48 + 12 * (tap - 1);
  if (tap > kWorn && tap <= kWorn + kCarried) return 168 + 12 * (tap - kWorn - 1);
  return -1;
}

int wornTap(const int type) {
  for (int i = 0; i < kWorn; ++i) {
    if (kWornTypes[i] == type) return i + 1;
  }
  return 0;
}

bool classFits(const Save& save, const int offset) {
  const int type = save.low(offset);
  if (type > 7) return true;
  const int own = save.low(29);
  const bool weapon = type == 1;
  if (type == 2) return own == 1;
  int wanted = own;
  switch (own) {
    case 4:
      wanted = weapon ? 1 : 3;
      break;
    case 5:
      wanted = weapon ? 1 : 2;
      break;
    case 6:
      wanted = 1;
      break;
    case 7:
      wanted = weapon ? 3 : 1;
      break;
    case 8:
    case 9:
      wanted = weapon ? 2 : 3;
      break;
    default:
      break;
  }
  return save.low(offset + 1) / 1000 + 1 == wanted;
}

int freeCarried(const Save& save) {
  for (int i = 0; i < kCarried; ++i) {
    if (save.low(168 + 12 * i) == 0) return i;
  }
  return -1;
}

bool sameItem(const Save& a, const int fromA, const Save& b, const int fromB) {
  for (int i = 0; i < 12; ++i) {
    if (a.at(fromA + i) != b.at(fromB + i)) return false;
  }
  return true;
}

bool buildMoveUrl(const char* server, const char* session, const int tap, const int to, char* out, const size_t cap) {
  char command[48];
  if (itemOffset(tap) < 0) return false;
  if (tap > kWorn) {
    // Vom Rucksack an den Körper: der Server wählt das Fach nach der Art (-1).
    snprintf(command, sizeof(command), "playeritemmove:2/%d/1/-1/", tap - kWorn);
  } else {
    if (to < 0 || to >= kCarried) return false;
    snprintf(command, sizeof(command), "playeritemmove:1/%d/2/%d/", tap, to + 1);
  }
  return buildSessionUrl(server, session, command, out, cap);
}

bool beerPossible(const Save& save) { return save.at(456) <= kBeerThirstLimit && save.at(457) < kBeersPerDay; }

bool questDone(const Save& save) { return save.at(45) == 2 && save.at(46) > 0 && save.at(47) <= save.at(2); }

bool sameQuest(const Save& a, const Save& b, const int quest) {
  if (quest < 1 || quest > 3) return false;
  const int i = quest - 1;
  // Dauer, Erfahrung, Gold, Gegenstand.
  for (const int index : {241 + i, 280 + i, 283 + i, 244 + 12 * i, 245 + 12 * i}) {
    if (a.at(index) != b.at(index)) return false;
  }
  return true;
}

bool usableSnapshot(const Snapshot& snapshot, const size_t bytesRead) {
  return bytesRead == sizeof(Snapshot) && snapshot.magic == kSnapshotMagic && snapshot.size == sizeof(Snapshot) &&
         snapshot.save.count > 460 && snapshot.save.count <= kSaveValues && snapshot.name[kNameCap - 1] == '\0' &&
         snapshot.guild[kNameCap - 1] == '\0';
}

void ResponseParser::feed(const char* data, const size_t length) {
  for (size_t i = 0; i < length; ++i) {
    const char c = data[i];
    if (c == '&') {
      if (inValue_) endValue();
      inValue_ = false;
      keyLen_ = 0;
      continue;
    }
    if (!inValue_) {
      if (c == ':') {
        startValue();
      } else if (!(keyLen_ == 0 && isSpace(c)) && keyLen_ < sizeof(key_) - 1) {
        key_[keyLen_++] = c;
      }
      continue;
    }
    switch (field_) {
      case Field::Skip:
        break;
      case Field::Save:
        saveChar(c);
        break;
      case Field::Session:
        if (textLen_ < kSessionLen && !isSpace(c)) session_[textLen_++] = c;
        break;
      case Field::Name:
        textChar(name_, sizeof(name_), c);
        break;
      case Field::Winner:
        if (c >= '0' && c <= '9' && winner_ < 100000000000000000LL) winner_ = winner_ * 10 + (c - '0');
        break;
      case Field::Guild:
        textChar(guild_, sizeof(guild_), c);
        break;
      case Field::Error:
        textChar(error_, sizeof(error_), c);
        break;
    }
  }
}

void ResponseParser::textChar(char* out, const size_t cap, const char c) {
  if (textLen_ < cap - 1 && c != '\r' && c != '\n') out[textLen_++] = c;
}

void ResponseParser::startValue() {
  key_[keyLen_] = '\0';
  inValue_ = true;
  textLen_ = 0;
  field_ = Field::Skip;
  // Teilupdates beginnen mit '#' und passen zu keinem dieser Namen.
  if (equalsIgnoreCase(key_, "ownplayersave.playersave")) {
    field_ = Field::Save;
    index_ = 0;
    number_ = 0;
    negative_ = false;
    digits_ = false;
    save_ = shakes::Save{};
  } else if (equalsIgnoreCase(key_, "sessionid")) {
    field_ = Field::Session;
    memset(session_, 0, sizeof(session_));
  } else if (equalsIgnoreCase(key_, "ownplayername.r")) {
    field_ = Field::Name;
    memset(name_, 0, sizeof(name_));
  } else if (equalsIgnoreCase(key_, "owngroupname.r")) {
    field_ = Field::Guild;
    memset(guild_, 0, sizeof(guild_));
  } else if (equalsIgnoreCase(key_, "winnerid")) {
    field_ = Field::Winner;
    winner_ = 0;
  } else if (equalsIgnoreCase(key_, "error")) {
    field_ = Field::Error;
    memset(error_, 0, sizeof(error_));
  }
}

void ResponseParser::endValue() {
  if (field_ == Field::Save) commitNumber();
  field_ = Field::Skip;
}

void ResponseParser::saveChar(const char c) {
  if (c >= '0' && c <= '9') {
    if (number_ < 100000000000000000LL) number_ = number_ * 10 + (c - '0');
    digits_ = true;
  } else if (c == '-') {
    negative_ = true;
  } else if (c == '/') {
    commitNumber();
  }
}

void ResponseParser::commitNumber() {
  if (digits_ && index_ < kSaveValues) {
    save_.v[index_] = negative_ ? -number_ : number_;
    ++save_.count;
  }
  if (index_ < kSaveValues) ++index_;
  number_ = 0;
  negative_ = false;
  digits_ = false;
}

Outcome ResponseParser::finish() {
  if (inValue_) endValue();
  inValue_ = false;
  keyLen_ = 0;
  if (error_[0] != '\0') {
    if (equalsIgnoreCase(error_, "sessionid invalid")) return Outcome::SessionExpired;
    if (equalsIgnoreCase(error_, "wrong pass")) return Outcome::WrongPassword;
    if (equalsIgnoreCase(error_, "player not found")) return Outcome::UnknownPlayer;
    if (equalsIgnoreCase(error_, "your backpack is full")) return Outcome::BackpackFull;
    if (equalsIgnoreCase(error_, "need more adventurelust")) return Outcome::TooTired;
    if (equalsIgnoreCase(error_, "cannot afford beer")) return Outcome::NoMushrooms;
    if (equalsIgnoreCase(error_, "2muchthirst")) return Outcome::NotThirsty;
    if (equalsIgnoreCase(error_, "max beers")) return Outcome::MaxBeers;
    if (equalsIgnoreCase(error_, "no quest atm")) return Outcome::NoQuest;
    return Outcome::ServerError;
  }
  // Ein abgeschnittener oder fremder Text (Anmeldeseite, Fehlerseite) hat keinen
  // vollständigen Spielstand.
  if (save_.count <= 460 || save_.at(2) <= 0) return Outcome::BadResponse;
  return Outcome::Ok;
}

int64_t secondsLeft(const int64_t end, const int64_t now) { return end > now ? end - now : 0; }

void formatDuration(const int64_t seconds, char* out, const size_t cap) {
  const long long minutes = static_cast<long long>((seconds + 59) / 60);
  if (minutes >= 60) {
    snprintf(out, cap, "%lld h %02lld min", minutes / 60, minutes % 60);
  } else {
    snprintf(out, cap, "%lld min", minutes);
  }
}

void formatNumber(const int64_t value, char* out, const size_t cap) {
  char digits[24];
  const int length = snprintf(digits, sizeof(digits), "%lld", static_cast<long long>(value < 0 ? -value : value));
  size_t n = 0;
  if (value < 0 && n + 1 < cap) out[n++] = '-';
  for (int i = 0; i < length && n + 1 < cap; ++i) {
    if (i > 0 && (length - i) % 3 == 0 && n + 2 < cap) out[n++] = '.';
    out[n++] = digits[i];
  }
  if (cap > 0) out[n] = '\0';
}

const char* className(const int characterClass) {
  static constexpr const char* kNames[] = {"Warrior",   "Mage",         "Scout", "Assassin", "Battle Mage",
                                           "Berserker", "Demon Hunter", "Druid", "Bard"};
  if (characterClass < 1 || characterClass > 9) return "";
  return kNames[characterClass - 1];
}

const char* raceName(const int race) {
  static constexpr const char* kNames[] = {"Human", "Elf", "Dwarf", "Gnome", "Orc", "Dark Elf", "Goblin", "Demon"};
  if (race < 1 || race > 8) return "";
  return kNames[race - 1];
}

}  // namespace shakes
