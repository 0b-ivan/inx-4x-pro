#pragma once

// Protokoll eines Shakes-&-Fidget-Servers (req.php): Anmelden, Spielstand
// abrufen, Tavernenauftrag annehmen und abholen, Bier kaufen. Ohne Hardware und ohne Heap, deshalb am Rechner testbar.
//
// Anfrage:  <Basis>/req.php?req=<KeyID><Base64url(AES-128-CBC("sid|aktion:a/b/"))>
// Antwort:  name:wert&name:wert, Fehler als Error:<Text> bei HTTP 200.
//
// Schlüssel, IV und Salt sind die öffentlich bekannten Konstanten des
// Originalspiels. Sie schützen nichts; Vertraulichkeit kommt allein von TLS.

#include <cstddef>
#include <cstdint>

namespace shakes {

constexpr size_t kSessionLen = 32;
constexpr size_t kNameCap = 40;
constexpr size_t kPasswordCap = 64;
constexpr size_t kServerCap = 128;
constexpr size_t kErrorCap = 96;
// Klartext: Sitzung, Aktion, Name, Beweis, Zufallswert. Reichlich bemessen.
constexpr size_t kPlainCap = 192;
constexpr size_t kUrlCap = kServerCap + 16 + 16 + (kPlainCap * 4) / 3 + 8;

void sha1Hex(const char* data, size_t length, char out[41]);
void aes128EncryptBlock(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);

// Ergänzt https://, entfernt Schrägstriche und ein angehängtes /req.php.
// false: leer, zu lang oder mit Leer- oder Sonderzeichen.
bool normalizeServer(const char* input, char* out, size_t cap);

// Zeichen, die das Protokoll als Trenner liest, dürfen in keinem Argument stehen.
bool validArgument(const char* text);

// Baut die vollständige Abruf-URL für den Klartext "session|action:args".
bool buildUrl(const char* server, const char* plain, char* out, size_t cap);

// nonce: beliebige Zeichenkette ohne Trenner. session leer = ohne Sitzung.
bool buildLoginUrl(const char* server, const char* name, const char* password, const char* nonce, char* out,
                   size_t cap);
bool buildPollUrl(const char* server, const char* session, char* out, size_t cap);
// quest 1 bis 3. force nimmt auch mit vollem Rucksack an.
bool buildStartUrl(const char* server, const char* session, int quest, bool force, char* out, size_t cap);
// Ein Bier: 1 Pilz (bei manchen Events gratis), 20 Minuten Abenteuerlust.
bool buildBeerUrl(const char* server, const char* session, char* out, size_t cap);
// Schließt den Auftrag ab. Läuft er noch, kostet das beim Server Pilze; der
// Aufrufer prüft deshalb vorher questDone().
bool buildFinishUrl(const char* server, const char* session, char* out, size_t cap);

// Werte je Spielstand; die Nummern sind die aus getPlayerSave() des Servers.
constexpr int kSaveValues = 758;

struct Save {
  int64_t v[kSaveValues] = {};
  int count = 0;

  int64_t at(const int index) const { return index >= 0 && index < kSaveValues ? v[index] : 0; }
  // Viele Felder packen zwei 16-Bit-Werte in eine Zahl.
  int low(const int index) const { return static_cast<int>(at(index) & 0xffff); }
  int high(const int index) const { return static_cast<int>((at(index) >> 16) & 0xffff); }
};

// Der letzte abgerufene Stand, so wie er auch auf der Karte liegt.
constexpr uint32_t kSnapshotMagic = 0x31464653;  // "SFF1"

struct Snapshot {
  uint32_t magic = kSnapshotMagic;
  uint32_t size = 0;
  int64_t fetchedAt = 0;  // Geräteuhr beim Abruf, 0 = unbekannt
  char name[kNameCap] = {};
  char guild[kNameCap] = {};
  Save save;
};

// Unterwegs und die Reisezeit ist laut Serveruhr dieses Stands vorbei.
bool questDone(const Save& save);
// Gleiches Angebot für Auftrag 1 bis 3 in beiden Ständen.
bool sameQuest(const Save& a, const Save& b, int quest);

constexpr int64_t kBeerSeconds = 1200;
constexpr int64_t kBeerThirstLimit = 4800;  // darüber lehnt der Server ab
constexpr int kBeersPerDay = 11;
// Nach Lust und Zähler möglich. Ob die Pilze reichen, entscheidet der Server.
bool beerPossible(const Save& save);

// Legt einen Gegenstand um. tap: welcher (siehe itemOffset), to: Rucksackfach
// 0 bis 4 beim Ablegen, beim Anlegen ohne Bedeutung.
bool buildMoveUrl(const char* server, const char* session, int tap, int to, char* out, size_t cap);

// Gegenstände sind von 1 an gezählt: 1 bis 10 getragen, 11 bis 15 Rucksack.
constexpr int kWorn = 10;
constexpr int kCarried = 5;
// Position der zwölf Werte im Spielstand, -1 bei unbekannter Nummer.
int itemOffset(int tap);
// Fach (1 bis 10), in das diese Gegenstandsart gehört, 0 wenn man sie nicht anlegt.
int wornTap(int type);
// Klassenprüfung wie in Account::moveItem() des Servers.
bool classFits(const Save& save, int offset);
// Erstes leeres Rucksackfach 0 bis 4, -1 wenn voll.
int freeCarried(const Save& save);
// Liegt an beiden Stellen derselbe Gegenstand?
bool sameItem(const Save& a, int fromA, const Save& b, int fromB);

// false: fremde oder alte Datei.
bool usableSnapshot(const Snapshot& snapshot, size_t bytesRead);

enum class Outcome : uint8_t {
  Ok,
  SessionExpired,
  WrongPassword,
  UnknownPlayer,
  BackpackFull,
  TooTired,
  NoMushrooms,
  NotThirsty,
  MaxBeers,
  NoQuest,
  ServerError,
  BadResponse
};

// Liest die Antwort stückweise, so wie sie vom Netz kommt. Die Anmeldung liefert
// deutlich mehr als gebraucht wird, deshalb wird nichts zwischengespeichert.
class ResponseParser {
 public:
  // out wird beim Lesen überschrieben und muss den Parser überleben.
  explicit ResponseParser(Save& out) : save_(out) {}

  void feed(const char* data, size_t length);
  // Nach dem letzten Stück aufrufen.
  Outcome finish();

  const char* session() const { return session_; }
  const char* name() const { return name_; }
  const char* guild() const { return guild_; }
  const char* error() const { return error_; }
  // ID des Siegers im letzten Kampf, 0 ohne Kampf.
  int64_t winner() const { return winner_; }

 private:
  enum class Field : uint8_t { Skip, Save, Session, Name, Guild, Error, Winner };

  void startValue();
  void endValue();
  void saveChar(char c);
  void commitNumber();
  void textChar(char* out, size_t cap, char c);

  shakes::Save& save_;
  char session_[kSessionLen + 1] = {};
  char name_[kNameCap] = {};
  char guild_[kNameCap] = {};
  char error_[kErrorCap] = {};
  int64_t winner_ = 0;

  char key_[40] = {};
  size_t keyLen_ = 0;
  bool inValue_ = false;
  Field field_ = Field::Skip;
  size_t textLen_ = 0;

  int index_ = 0;
  int64_t number_ = 0;
  bool negative_ = false;
  bool digits_ = false;
};

// Sekunden bis end, gemessen an der Serverzeit; nie negativ.
int64_t secondsLeft(int64_t end, int64_t now);
// "bereit" liefert der Aufrufer selbst; hier "2 h 05 min" oder "7 min", aufgerundet.
void formatDuration(int64_t seconds, char* out, size_t cap);
// Gold mit Tausenderpunkten aus Silber (100 Silber = 1 Gold).
void formatNumber(int64_t value, char* out, size_t cap);

const char* className(int characterClass);
const char* raceName(int race);

}  // namespace shakes
