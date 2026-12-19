#include "ma_search.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace esphome::ma_search {

using tessera::Font;
namespace ui = tessera::ui;

static constexpr uint32_t ICON_MUSIC = 0xF075A;  // music, of Tessera's set

// The kinds Music Assistant searches, in the order the kind key steps through them; each a key of part "screen".
static const char *const KINDS[] = {"track", "album", "artist", "playlist", "radio"};
static constexpr int KIND_COUNT = 5;

static int kind_index(const char *kind) {
  for (int i = 0; i < KIND_COUNT; ++i)
    if (strcmp(kind, KINDS[i]) == 0) return i;
  return 0;
}

static void copy(char *to, size_t size, const char *from) {
  snprintf(to, size, "%s", from ? from : "");
}

// ---- The tile: the player, and what it plays; a tap opens the search ----
class SearchTile : public tessera::Tile {
 public:
  explicit SearchTile(MaSearch *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    tile_ = c.tile;
    copy(entity_, sizeof(entity_), c.entity);
    copy(name_, sizeof(name_), c.name);
    copy(kind_, sizeof(kind_), c.options["kind"] | "track");
    copy(enqueue_, sizeof(enqueue_), c.options["enqueue"] | "play");
    library_ = c.options["library"] | false;

    icon_ = ui::label(c.parent, Font::ICON, theme::ACCENT);
    ui::set_text(icon_, ui::icon(ICON_MUSIC));
    lv_obj_set_pos(icon_, 0, 0);
    const int title_h = ui::line_height(Font::TITLE), sub_h = ui::line_height(Font::BODY);
    title_ = ui::label(c.parent, Font::TITLE, theme::INK);
    lv_obj_set_width(title_, width_);
    sub_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_width(sub_, width_);
    // The name and the line under it at the bottom; on a tile too low for the three, the icon gives way.
    const bool room = ui::line_height(Font::ICON) + title_h + sub_h <= height_;
    if (!room) lv_obj_add_flag(icon_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(sub_, 0, height_ - sub_h);
    lv_obj_set_pos(title_, 0, height_ - sub_h - title_h);
    ui::set_text(title_, name_[0] ? std::string(name_) : std::string(plugin_->text("search")));
    ui::marquee(sub_);
  }

  void on_state(JsonObjectConst data) override {
    std::string line;
    if (!entity_[0] || !data["state"].is<const char *>()) {
      line = plugin_->text("no_player");
    } else {
      const std::string title = data["attributes"]["media_title"] | "";
      const std::string artist = data["attributes"]["media_artist"] | "";
      const std::string state = data["state"] | "";
      if (!title.empty() && (state == "playing" || state == "paused"))
        line = artist.empty() ? title : tessera::fill(tessera::fill(plugin_->text("now"), "title", title).c_str(),
                                                      "artist", artist);
      else
        line = data["name"] | "";
    }
    ui::set_text(sub_, line);
  }

  void on_theme() override {
    ui::set_color(icon_, theme::ACCENT);
    ui::set_color(title_, theme::INK);
    ui::set_color(sub_, theme::MUTED);
  }

  void on_tap() override {
    copy(plugin_->kind_, sizeof(plugin_->kind_), kind_);
    copy(plugin_->enqueue_, sizeof(plugin_->enqueue_), enqueue_);
    plugin_->library_ = library_;
    tessera::open_card(plugin_->plugin_id(), "search", entity_, tile_);
  }

 private:
  MaSearch *plugin_;
  int width_ = 0, height_ = 0, tile_ = -1;
  char entity_[96] = "", name_[64] = "", kind_[12] = "", enqueue_[12] = "";
  bool library_ = false;
  lv_obj_t *icon_{}, *title_{}, *sub_{};
};

// ---- The card: a field, a kind key, a keyboard of its own, and the results ----
//
// Two views share the room under the field: the keyboard while someone types, the results after Search. A tap on the
// field, or Back, goes from the results to the keyboard again. Everything is made in open(); later calls only show,
// hide, move and label it.
class SearchCard : public tessera::Card {
 public:
  explicit SearchCard(MaSearch *plugin) : plugin_(plugin) {}
  ~SearchCard() override {
    if (plugin_->card_ == this) plugin_->card_ = nullptr;
  }

  void open(const tessera::CardContext &c) override {
    plugin_->card_ = this;
    parent_ = c.parent;
    width_ = c.width;
    height_ = c.height;
    copy(player_, sizeof(player_), c.entity);
    kind_ = kind_index(plugin_->kind_);
    gap_ = ui::px(6);

    // The top row: the field, and the kind key on its right.
    const int line = ui::line_height(Font::BODY_LARGE);
    top_h_ = std::max(ui::mm(9), line + ui::px(12));
    int kind_w = 0;
    for (const char *kind : KINDS) kind_w = std::max(kind_w, ui::text_width(plugin_->text(kind), Font::BODY_LARGE));
    kind_w += ui::px(24);
    field_w_ = std::max(1, width_ - kind_w - gap_);
    field_ = ui::block(parent_, theme::CARD);
    lv_obj_set_pos(field_, 0, 0);
    lv_obj_set_size(field_, field_w_, top_h_);
    ui::takes_taps(field_);
    field_text_ = ui::label(parent_, Font::BODY_LARGE, theme::INK);
    lv_obj_set_pos(field_text_, ui::px(12), (top_h_ - line) / 2);
    lv_obj_set_width(field_text_, std::max(1, field_w_ - ui::px(24)));
    kind_x_ = field_w_ + gap_;
    kind_w_ = width_ - kind_x_;
    kind_key_ = ui::block(parent_, theme::BUTTON);
    lv_obj_set_pos(kind_key_, kind_x_, 0);
    lv_obj_set_size(kind_key_, kind_w_, top_h_);
    ui::takes_taps(kind_key_);
    kind_text_ = centred(kind_x_, 0, kind_w_, top_h_, Font::BODY_LARGE, theme::INK);

    room_y_ = top_h_ + gap_ * 2;
    room_h_ = std::max(1, height_ - room_y_);
    make_keys();
    make_results();
    show_keys();
  }

  bool on_back() override {
    if (!results_shown_) return false;
    show_keys();
    return true;
  }

  // Letters may come fast and twice ("ll"): every tap on a key that types counts.
  bool tap_repeats() override {
    if (results_shown_) return false;
    const int k = key_at(tessera::tap_point());
    return k >= 0 && (keys_[k].kind == CHAR || keys_[k].kind == SPACE || keys_[k].kind == DEL);
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    if (p.y >= 0 && p.y < top_h_) {
      if (p.x >= kind_x_) {
        kind_ = (kind_ + 1) % KIND_COUNT;
        paint_field();
        if (results_shown_ && query_len_) search();
      } else if (results_shown_) {
        show_keys();
      }
      return;
    }
    if (results_shown_) {
      tap_result(p);
      return;
    }
    const int k = key_at(p);
    if (k < 0) return;
    const Key &key = keys_[k];
    switch (key.kind) {
      case CHAR: {
        char ch = page_ ? DIGIT_ROWS[key.row][key.col] : LETTER_ROWS[key.row][key.col];
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        type(ch);
        break;
      }
      case SPACE:
        if (query_len_ && query_[query_len_ - 1] != ' ') type(' ');
        break;
      case DEL:
        if (query_len_) query_[--query_len_] = '\0';
        break;
      case PAGE:
        page_ = !page_;
        label_keys();
        break;
      case GO:
        search();
        return;
    }
    paint_field();
  }

  void on_theme() override {
    lv_obj_set_style_bg_color(field_, ui::color(theme::CARD), 0);
    lv_obj_set_style_bg_color(kind_key_, ui::color(theme::BUTTON), 0);
    ui::set_color(kind_text_, theme::INK);
    for (int i = 0; i < key_count_; ++i) {
      const bool go = keys_[i].kind == GO;
      lv_obj_set_style_bg_color(keys_[i].block, ui::color(go ? theme::ACCENT : theme::BUTTON), 0);
      ui::set_color(keys_[i].label, go ? theme::ON_ACCENT : theme::INK);
    }
    for (int i = 0; i < rows_fit_; ++i) {
      Row &row = rows_[i];
      lv_obj_set_style_bg_color(row.block, ui::color(theme::CARD), 0);
      ui::set_color(row.name, theme::INK);
      ui::set_color(row.artist, theme::MUTED);
    }
    ui::set_color(note_, theme::MUTED);
    paint_field();
  }

  // An answer of the app: the config entry, or the results.
  void answer(JsonObjectConst m) {
    const uint32_t re = m["re"] | 0u;
    if (re == 0) return;
    if (re == entry_asked_) {
      entry_asked_ = 0;
      if (m["ok"] | false) {
        for (JsonObjectConst entry : m["result"].as<JsonArrayConst>()) {
          const char *domain = entry["domain"] | "";
          const char *state = entry["state"] | "";
          if (strcmp(domain, "music_assistant") == 0 && strcmp(state, "loaded") == 0) {
            copy(plugin_->entry_, sizeof(plugin_->entry_), entry["entry_id"] | "");
            break;
          }
        }
      }
      if (plugin_->entry_[0]) search();
      else note(plugin_->text("no_ma"));
      return;
    }
    if (re != search_asked_) return;
    search_asked_ = 0;
    if (!(m["ok"] | false)) {
      note(plugin_->text("failed"));
      return;
    }
    JsonObjectConst result = m["result"];
    found_ = 0;
    for (int i = 0; i < MAX_ROWS; ++i) {
      char n[4], a[4];
      snprintf(n, sizeof(n), "n%d", i);
      snprintf(a, sizeof(a), "a%d", i);
      const char *name = result[n] | "";
      if (!name[0]) continue;
      copy(results_[found_].name, sizeof(results_[found_].name), name);
      copy(results_[found_].artist, sizeof(results_[found_].artist), result[a] | "");
      ++found_;
    }
    paint_results();
  }

 private:
  enum KeyKind : uint8_t { CHAR, SPACE, DEL, PAGE, GO };
  struct Key {
    KeyKind kind;
    uint8_t row, col;
    int x, y, w, h;
    lv_obj_t *block, *label;
  };
  struct Row {
    lv_obj_t *block, *name, *artist;
  };
  struct Result {
    char name[52], artist[52];
  };
  static constexpr int MAX_ROWS = 6;
  static constexpr size_t MAX_QUERY = 40;
  // The keys that type, row by row: 10, 9 and 7, on the letters' page and the digits' page.
  static constexpr const char *LETTER_ROWS[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
  static constexpr const char *DIGIT_ROWS[3] = {"1234567890", "-/:;()&@'", ".,?!+#%"};

  void type(char ch) {
    if (query_len_ >= MAX_QUERY) return;
    query_[query_len_++] = ch;
    query_[query_len_] = '\0';
  }

  // A label centred over a box of the card.
  lv_obj_t *centred(int x, int y, int w, int h, Font font, theme::Role role) {
    lv_obj_t *label = ui::label(parent_, font, role);
    lv_obj_set_width(label, std::max(1, w - ui::px(4)));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(label, x + ui::px(2), y + (h - ui::line_height(font)) / 2);
    return label;
  }

  void add_key(KeyKind kind, uint8_t row, uint8_t col, int x, int y, int w, int h) {
    Key &k = keys_[key_count_++];
    k.kind = kind;
    k.row = row;
    k.col = col;
    k.x = x;
    k.y = y;
    k.w = w;
    k.h = h;
    k.block = ui::block(parent_, kind == GO ? theme::ACCENT : theme::BUTTON);
    lv_obj_set_pos(k.block, x, y);
    lv_obj_set_size(k.block, w, h);
    ui::takes_taps(k.block);
    k.label = centred(x, y, w, h, Font::BODY_LARGE, kind == GO ? theme::ON_ACCENT : theme::INK);
  }

  // A keyboard of four rows at the bottom of the room, as wide as fits up to keys of 16 mm.
  void make_keys() {
    const int g = gap_;
    const int kh = std::max(1, std::min((room_h_ - 3 * g) / 4, ui::mm(13)));
    const int kw = std::max(1, std::min((width_ - 9 * g) / 10, ui::mm(16)));
    const int step = kw + g;
    const int board_w = 10 * kw + 9 * g;
    const int x0 = (width_ - board_w) / 2;
    const int y0 = height_ - (4 * kh + 3 * g);
    for (uint8_t i = 0; i < 10; ++i) add_key(CHAR, 0, i, x0 + i * step, y0, kw, kh);
    for (uint8_t i = 0; i < 9; ++i) add_key(CHAR, 1, i, x0 + step / 2 + i * step, y0 + (kh + g), kw, kh);
    const int third = x0 + step + step / 2;
    for (uint8_t i = 0; i < 7; ++i) add_key(CHAR, 2, i, third + i * step, y0 + 2 * (kh + g), kw, kh);
    const int del_x = third + 7 * step;
    add_key(DEL, 2, 0, del_x, y0 + 2 * (kh + g), x0 + board_w - del_x, kh);
    const int wide = 2 * kw + g, y3 = y0 + 3 * (kh + g);
    add_key(PAGE, 3, 0, x0, y3, wide, kh);
    add_key(SPACE, 3, 1, x0 + wide + g, y3, board_w - 2 * wide - 2 * g, kh);
    add_key(GO, 3, 2, x0 + board_w - wide, y3, wide, kh);
    label_keys();
  }

  void label_keys() {
    for (int i = 0; i < key_count_; ++i) {
      Key &k = keys_[i];
      std::string word;
      switch (k.kind) {
        case CHAR: word = std::string(1, (page_ ? DIGIT_ROWS : LETTER_ROWS)[k.row][k.col]); break;
        case SPACE: word = plugin_->text("key_space"); break;
        case DEL: word = plugin_->text("key_delete"); break;
        case PAGE: word = plugin_->text(page_ ? "key_letters" : "key_digits"); break;
        case GO: word = plugin_->text("key_search"); break;
      }
      ui::set_text(k.label, word);
    }
  }

  // Rows for the results from the top of the room, and a note in their place while there are none.
  void make_results() {
    const int row_h = std::max(ui::mm(10), ui::line_height(Font::BODY_LARGE) + ui::px(12));
    rows_fit_ = std::max(1, std::min(MAX_ROWS, (room_h_ + gap_) / (row_h + gap_)));
    row_h_ = row_h;
    for (int i = 0; i < rows_fit_; ++i) {
      Row &r = rows_[i];
      const int y = room_y_ + i * (row_h + gap_);
      r.block = ui::block(parent_, theme::CARD);
      lv_obj_set_pos(r.block, 0, y);
      lv_obj_set_size(r.block, width_, row_h);
      ui::takes_taps(r.block);
      r.name = ui::label(parent_, Font::BODY_LARGE, theme::INK);
      lv_obj_set_pos(r.name, ui::px(12), y + (row_h - ui::line_height(Font::BODY_LARGE)) / 2);
      r.artist = ui::label(parent_, Font::BODY, theme::MUTED);
      lv_obj_set_style_text_align(r.artist, LV_TEXT_ALIGN_RIGHT, 0);
      lv_obj_set_pos(r.artist, width_ / 2, y + (row_h - ui::line_height(Font::BODY)) / 2);
    }
    note_ = ui::label(parent_, Font::BODY_LARGE, theme::MUTED);
    lv_obj_set_width(note_, width_);
    lv_obj_set_style_text_align(note_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(note_, 0, room_y_ + ui::px(12));
  }

  static void shown(lv_obj_t *obj, bool on) {
    if (on) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
  }

  void show_keys() {
    results_shown_ = false;
    for (int i = 0; i < key_count_; ++i) {
      shown(keys_[i].block, true);
      shown(keys_[i].label, true);
    }
    for (int i = 0; i < rows_fit_; ++i) show_row(i, false);
    shown(note_, false);
    paint_field();
  }

  void show_row(int i, bool on) {
    shown(rows_[i].block, on);
    shown(rows_[i].name, on);
    shown(rows_[i].artist, on);
  }

  void show_results() {
    results_shown_ = true;
    for (int i = 0; i < key_count_; ++i) {
      shown(keys_[i].block, false);
      shown(keys_[i].label, false);
    }
    paint_field();
  }

  void note(const std::string &words) {
    for (int i = 0; i < rows_fit_; ++i) show_row(i, false);
    ui::set_text(note_, words);
    shown(note_, true);
  }

  // The field: what is typed with a caret while typing (its end when it is too long), the hint while it is empty.
  void paint_field() {
    ui::set_text(kind_text_, plugin_->text(KINDS[kind_]));
    if (!query_len_ && !results_shown_) {
      ui::set_color(field_text_, theme::MUTED);
      ui::set_text(field_text_, plugin_->text("hint"));
      return;
    }
    ui::set_color(field_text_, theme::INK);
    std::string shown_text = std::string(query_) + (results_shown_ ? "" : "|");
    const int room = std::max(1, field_w_ - ui::px(24));
    while (shown_text.size() > 1 && ui::text_width(shown_text, Font::BODY_LARGE) > room) {
      size_t cut = 1;
      while (cut < shown_text.size() && (static_cast<unsigned char>(shown_text[cut]) & 0xC0) == 0x80) ++cut;
      shown_text.erase(0, cut);
    }
    ui::set_text(field_text_, shown_text);
  }

  void search() {
    while (query_len_ && query_[query_len_ - 1] == ' ') query_[--query_len_] = '\0';
    if (!query_len_) return;
    show_results();
    note(plugin_->text("searching"));
    JsonDocument request;
    if (!plugin_->entry_[0]) {
      // Music Assistant's config entry, once: the search action needs it.
      request["ask"] = "config_entries/get";
      request["data"]["domain"] = "music_assistant";
      entry_asked_ = tessera::send(plugin_, request.as<JsonObjectConst>());
      if (!entry_asked_) note(plugin_->text("failed"));
      return;
    }
    request["ask"] = "call_service:music_assistant.search";
    JsonObject data = request["data"].to<JsonObject>();
    data["config_entry_id"] = plugin_->entry_;
    data["name"] = query_;
    data["media_type"].to<JsonArray>().add(KINDS[kind_]);
    data["limit"] = MAX_ROWS;
    data["library_only"] = plugin_->library_;
    search_asked_ = tessera::send(plugin_, request.as<JsonObjectConst>());
    if (!search_asked_) note(plugin_->text("failed"));
  }

  void paint_results() {
    if (!found_) {
      note(plugin_->text("nothing"));
      return;
    }
    shown(note_, false);
    for (int i = 0; i < rows_fit_; ++i) {
      if (i >= found_) {
        show_row(i, false);
        continue;
      }
      const Result &r = results_[i];
      const int inner = width_ - ui::px(24);
      // The artist on the right, in at most two fifths of the row; the name has the rest.
      int artist_w = r.artist[0] ? std::min(ui::text_width(r.artist, Font::BODY) + ui::px(2), inner * 2 / 5) : 0;
      lv_obj_set_width(rows_[i].artist, std::max(1, artist_w));
      lv_obj_set_x(rows_[i].artist, ui::px(12) + inner - artist_w);
      lv_obj_set_width(rows_[i].name, std::max(1, inner - artist_w - (artist_w ? ui::px(12) : 0)));
      ui::set_text(rows_[i].name, r.name);
      ui::set_text(rows_[i].artist, r.artist);
      show_row(i, true);
    }
  }

  void tap_result(const tessera::Point &p) {
    if (p.y < room_y_ || !found_) return;
    const int i = (p.y - room_y_) / (row_h_ + gap_);
    if (i < 0 || i >= found_ || i >= rows_fit_) return;
    if (!player_[0]) {
      note(plugin_->text("no_player"));
      return;
    }
    // By name, with the artist where it helps Music Assistant find the one meant: the search's own address of an item
    // can be longer than a text the screen gets.
    const char *kind = KINDS[kind_];
    JsonDocument fields;
    fields["media_id"] = results_[i].name;
    fields["media_type"] = kind;
    if (results_[i].artist[0] && (strcmp(kind, "track") == 0 || strcmp(kind, "album") == 0))
      fields["artist"] = results_[i].artist;
    if (plugin_->enqueue_[0]) fields["enqueue"] = plugin_->enqueue_;
    if (tessera::action("music_assistant.play_media", player_, fields.as<JsonVariantConst>()))
      tessera::close_card();
    else
      note(plugin_->text("play_failed"));
  }

  int key_at(const tessera::Point &p) const {
    for (int i = 0; i < key_count_; ++i) {
      const Key &k = keys_[i];
      if (p.x >= k.x && p.x < k.x + k.w && p.y >= k.y && p.y < k.y + k.h) return i;
    }
    return -1;
  }

  MaSearch *plugin_;
  lv_obj_t *parent_{}, *field_{}, *field_text_{}, *kind_key_{}, *kind_text_{}, *note_{};
  int width_ = 0, height_ = 0, gap_ = 0, top_h_ = 0, field_w_ = 0, kind_x_ = 0, kind_w_ = 0;
  int room_y_ = 0, room_h_ = 0, row_h_ = 0, rows_fit_ = 0;
  char player_[96] = "";
  int kind_ = 0;
  bool page_ = false, results_shown_ = false;
  char query_[MAX_QUERY + 1] = "";
  size_t query_len_ = 0;
  Key keys_[30]{};
  int key_count_ = 0;
  Row rows_[MAX_ROWS]{};
  Result results_[MAX_ROWS]{};
  int found_ = 0;
  uint32_t entry_asked_ = 0, search_asked_ = 0;
};

constexpr const char *SearchCard::LETTER_ROWS[3];
constexpr const char *SearchCard::DIGIT_ROWS[3];

// ---- The plugin ----

void MaSearch::setup() {
  add_tile("search", [this]() { return new SearchTile(this); });
  add_card("search", [this]() { return new SearchCard(this); }, true);
}

void MaSearch::on_message(JsonObjectConst message) {
  if (card_) card_->answer(message);
}

}  // namespace esphome::ma_search
