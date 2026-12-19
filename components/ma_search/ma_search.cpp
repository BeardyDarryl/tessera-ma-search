#include "ma_search.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace esphome::ma_search {

using tessera::Font;
namespace ui = tessera::ui;

// Icons of Tessera's set.
static constexpr uint32_t ICON_MUSIC = 0xF075A;          // music
static constexpr uint32_t ICON_PLAY = 0xF040A;           // play
static constexpr uint32_t ICON_PAUSE = 0xF03E4;          // pause
static constexpr uint32_t ICON_PREVIOUS = 0xF04AE;       // skip-previous
static constexpr uint32_t ICON_NEXT = 0xF04AD;           // skip-next
static constexpr uint32_t ICON_MINUS = 0xF0374;          // minus
static constexpr uint32_t ICON_PLUS = 0xF0415;           // plus
static constexpr uint32_t ICON_NEXT_PLAYER = 0xF0142;    // chevron-right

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

// ---- The tile: what a player plays, its keys, a key that steps through the players, and Search ----
//
// From the top: the cover (a music icon where there is none) with the title and the artist beside it; a row with the
// player's name, a key that goes on to the next player, and Search; a row of keys: previous, play or pause, next, and
// the volume down and up. The players are the tile's own entity and up to three more of its options. Home Assistant's
// cover reaches a plugin only for the tile's own entity, so the others show the icon.
class PlayerTile : public tessera::Tile {
 public:
  explicit PlayerTile(MaSearch *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    tile_ = c.tile;
    copy(kind_, sizeof(kind_), c.options["kind"] | "track");
    copy(enqueue_, sizeof(enqueue_), c.options["enqueue"] | "play");
    library_ = c.options["library"] | false;
    // The players: the tile's own, then the options in their order, each only once.
    count_ = 0;
    add_player(c.entity, "");
    for (const char *option : EXTRA) {
      JsonVariantConst v = c.options[option];
      add_player(v.is<const char *>() ? v.as<const char *>() : "", option);
    }

    const int g = ui::px(6);
    int key_h = std::max(ui::mm(8), ui::line_height(Font::BODY_LARGE) + ui::px(8));
    key_h = std::max(1, std::min(key_h, (height_ - 2 * g) / 3));
    const int info_h = std::max(1, height_ - 2 * key_h - 2 * g);

    // The cover: a music icon on the card, and over it the place, which shows nothing until its picture is there.
    int text_x = 0;
    const int side = std::min(info_h, width_ / 3);
    if (side >= ui::mm(8)) {
      art_icon_ = ui::label(c.parent, Font::ICON, theme::MUTED);
      ui::set_text(art_icon_, ui::icon(ICON_MUSIC));
      lv_obj_set_width(art_icon_, side);
      lv_obj_set_style_text_align(art_icon_, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_pos(art_icon_, 0, (side - ui::line_height(Font::ICON)) / 2);
      if (ui::pictures()) {
        cover_ = ui::picture(c.parent, tessera::Placeholder::NONE);
        lv_obj_set_size(cover_, side, side);
        lv_obj_set_pos(cover_, 0, 0);
      }
      text_x = side + g;
    }
    const int text_w = std::max(1, width_ - text_x);
    const int title_h = ui::line_height(Font::TITLE), artist_h = ui::line_height(Font::BODY);
    const int text_y = std::max(0, (std::min(info_h, side > 0 ? side : info_h) - title_h - artist_h) / 2);
    title_ = ui::label(c.parent, Font::TITLE, theme::INK);
    lv_obj_set_pos(title_, text_x, text_y);
    lv_obj_set_width(title_, text_w);
    ui::marquee(title_);
    artist_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_pos(artist_, text_x, text_y + title_h);
    lv_obj_set_width(artist_, text_w);

    // The row of the player and Search.
    row1_y_ = info_h + g;
    key_h_ = key_h;
    search_w_ = std::min(width_ / 3, ui::text_width(plugin_->text("key_search"), Font::BODY_LARGE) + ui::px(24));
    search_x_ = width_ - search_w_;
    player_w_ = std::max(1, search_x_ - g);
    player_key_ = ui::block(c.parent, theme::BUTTON);
    lv_obj_set_pos(player_key_, 0, row1_y_);
    lv_obj_set_size(player_key_, player_w_, key_h);
    ui::takes_taps(player_key_);
    const int arrow_w = ui::line_height(Font::ICON_SMALL) + ui::px(8);
    player_name_ = ui::label(c.parent, Font::BODY_LARGE, theme::INK);
    lv_obj_set_pos(player_name_, ui::px(10), row1_y_ + (key_h - ui::line_height(Font::BODY_LARGE)) / 2);
    lv_obj_set_width(player_name_, std::max(1, player_w_ - ui::px(10) - arrow_w));
    player_next_ = ui::label(c.parent, Font::ICON_SMALL, theme::MUTED);
    ui::set_text(player_next_, ui::icon(ICON_NEXT_PLAYER));
    lv_obj_set_pos(player_next_, player_w_ - arrow_w, row1_y_ + (key_h - ui::line_height(Font::ICON_SMALL)) / 2);
    search_key_ = ui::block(c.parent, theme::ACCENT);
    lv_obj_set_pos(search_key_, search_x_, row1_y_);
    lv_obj_set_size(search_key_, search_w_, key_h);
    ui::takes_taps(search_key_);
    search_label_ = ui::label(c.parent, Font::BODY_LARGE, theme::ON_ACCENT);
    lv_obj_set_width(search_label_, search_w_);
    lv_obj_set_style_text_align(search_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(search_label_, search_x_, row1_y_ + (key_h - ui::line_height(Font::BODY_LARGE)) / 2);
    ui::set_text(search_label_, plugin_->text("key_search"));

    // The row of the player's keys: five where each is at least 7 mm across, else the volume keys give way.
    row2_y_ = row1_y_ + key_h + g;
    controls_ = (width_ - 4 * g) / 5 >= ui::mm(7) ? 5 : 3;
    control_w_ = std::max(1, (width_ - (controls_ - 1) * g) / controls_);
    static const uint32_t ICONS[5] = {ICON_PREVIOUS, ICON_PLAY, ICON_NEXT, ICON_MINUS, ICON_PLUS};
    for (int i = 0; i < controls_; ++i) {
      const int x = i * (control_w_ + g);
      control_[i] = ui::block(c.parent, theme::BUTTON);
      lv_obj_set_pos(control_[i], x, row2_y_);
      lv_obj_set_size(control_[i], control_w_, key_h);
      ui::takes_taps(control_[i]);
      control_icon_[i] = ui::label(c.parent, Font::ICON_SMALL, theme::INK);
      lv_obj_set_width(control_icon_[i], control_w_);
      lv_obj_set_style_text_align(control_icon_[i], LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_set_pos(control_icon_[i], x, row2_y_ + (key_h - ui::line_height(Font::ICON_SMALL)) / 2);
      ui::set_text(control_icon_[i], ui::icon(ICONS[i]));
    }
  }

  void on_state(JsonObjectConst data) override {
    for (int i = 0; i < count_; ++i) {
      Player &p = players_[i];
      JsonObjectConst e = p.option[0] ? data["entities"][p.option].as<JsonObjectConst>() : data;
      const char *state = e["state"] | "";
      p.known = state[0] != '\0';
      copy(p.state, sizeof(p.state), state);
      copy(p.name, sizeof(p.name), e["name"] | p.entity);
      copy(p.title, sizeof(p.title), e["attributes"]["media_title"] | "");
      copy(p.artist, sizeof(p.artist), e["attributes"]["media_artist"] | "");
      p.volume = e["attributes"]["volume_level"] | -1.0f;
    }
    paint();
  }

  void on_theme() override {
    if (art_icon_) ui::set_color(art_icon_, theme::MUTED);
    ui::set_color(title_, theme::INK);
    ui::set_color(artist_, theme::MUTED);
    lv_obj_set_style_bg_color(player_key_, ui::color(theme::BUTTON), 0);
    ui::set_color(player_name_, theme::INK);
    ui::set_color(player_next_, theme::MUTED);
    lv_obj_set_style_bg_color(search_key_, ui::color(theme::ACCENT), 0);
    ui::set_color(search_label_, theme::ON_ACCENT);
    for (int i = 0; i < controls_; ++i) {
      lv_obj_set_style_bg_color(control_[i], ui::color(theme::BUTTON), 0);
      ui::set_color(control_icon_[i], theme::INK);
    }
  }

  // The volume keys take every tap, however fast: each is a step of a wish, and the steps add up.
  bool tap_repeats() override { return control_at(tessera::tap_point()) >= 3; }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    if (p.y >= row1_y_ && p.y < row1_y_ + key_h_) {
      if (p.x >= search_x_) open_search();
      else if (p.x < player_w_ && count_ > 1) {
        // Another player shows: a choice of this tile, not a value of Home Assistant, so it is painted at once.
        selected_ = (selected_ + 1) % count_;
        paint();
      }
      return;
    }
    const int key = control_at(p);
    if (key < 0) {
      open_search();
      return;
    }
    if (!count_) return;
    const Player &pl = players_[selected_];
    if (!pl.known) return;
    switch (key) {
      case 0: tessera::action("media_player.media_previous_track", pl.entity); break;
      case 1: tessera::wish(pl.entity, tessera::Wish::PLAYING, strcmp(pl.state, "playing") == 0 ? "0" : "1"); break;
      case 2: tessera::action("media_player.media_next_track", pl.entity); break;
      case 3:
      case 4: {
        if (pl.volume < 0) return;
        int percent = static_cast<int>(pl.volume * 100.0f + 0.5f) + (key == 4 ? VOLUME_STEP : -VOLUME_STEP);
        percent = std::max(0, std::min(100, percent));
        char value[8];
        snprintf(value, sizeof(value), "%d", percent);
        tessera::wish(pl.entity, tessera::Wish::VOLUME, value);
        break;
      }
    }
  }

 private:
  struct Player {
    char entity[96], option[12], state[16], name[52], title[52], artist[52];
    float volume;
    bool known;
  };
  static constexpr const char *EXTRA[3] = {"player_2", "player_3", "player_4"};
  static constexpr int VOLUME_STEP = 5;

  void add_player(const char *entity, const char *option) {
    if (!entity || !entity[0] || count_ >= 4) return;
    for (int i = 0; i < count_; ++i)
      if (strcmp(players_[i].entity, entity) == 0) return;
    Player &p = players_[count_++];
    p = Player{};
    copy(p.entity, sizeof(p.entity), entity);
    copy(p.option, sizeof(p.option), option);
    copy(p.name, sizeof(p.name), entity);
    p.volume = -1.0f;
  }

  int control_at(const tessera::Point &p) const {
    if (p.y < row2_y_ || p.y >= row2_y_ + key_h_ || p.x < 0) return -1;
    const int i = p.x / (control_w_ + ui::px(6));
    return i < controls_ ? i : -1;
  }

  void open_search() {
    copy(plugin_->kind_, sizeof(plugin_->kind_), kind_);
    copy(plugin_->enqueue_, sizeof(plugin_->enqueue_), enqueue_);
    plugin_->library_ = library_;
    tessera::open_card(plugin_->plugin_id(), "search", count_ ? std::string(players_[selected_].entity) : "", tile_);
  }

  void paint() {
    if (!count_) {
      ui::set_text(title_, plugin_->text("no_player"));
      ui::set_text(artist_, "");
      ui::set_text(player_name_, "");
      if (cover_) ui::set_picture(cover_, "", tessera::Fit::COVER);
      return;
    }
    if (selected_ >= count_) selected_ = 0;
    const Player &p = players_[selected_];
    const bool on = strcmp(p.state, "playing") == 0 || strcmp(p.state, "paused") == 0;
    ui::set_text(title_, on && p.title[0] ? std::string(p.title) : std::string(plugin_->text("nothing_playing")));
    ui::set_text(artist_, on ? p.artist : "");
    ui::set_text(player_name_, p.name);
    lv_obj_set_style_opa(player_next_, count_ > 1 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (controls_ > 1)
      ui::set_text(control_icon_[1], ui::icon(strcmp(p.state, "playing") == 0 ? ICON_PAUSE : ICON_PLAY));
    // Home Assistant's cover of the tile's own player; for another player none, and the icon under it shows.
    if (cover_) ui::set_picture(cover_, selected_ == 0 && on ? "cover:" + std::string(p.entity) : "", tessera::Fit::COVER);
  }

  MaSearch *plugin_;
  int width_ = 0, height_ = 0, tile_ = -1;
  int row1_y_ = 0, row2_y_ = 0, key_h_ = 0, search_x_ = 0, search_w_ = 0, player_w_ = 0;
  int controls_ = 0, control_w_ = 0;
  char kind_[12] = "", enqueue_[12] = "";
  bool library_ = false;
  Player players_[4]{};
  int count_ = 0, selected_ = 0;
  lv_obj_t *art_icon_{}, *cover_{}, *title_{}, *artist_{};
  lv_obj_t *player_key_{}, *player_name_{}, *player_next_{}, *search_key_{}, *search_label_{};
  lv_obj_t *control_[5]{}, *control_icon_[5]{};
};

constexpr const char *PlayerTile::EXTRA[3];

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
      char n[4], a[4], u[4];
      snprintf(n, sizeof(n), "n%d", i);
      snprintf(a, sizeof(a), "a%d", i);
      snprintf(u, sizeof(u), "u%d", i);
      const char *name = result[n] | "";
      if (!name[0]) continue;
      copy(results_[found_].name, sizeof(results_[found_].name), name);
      copy(results_[found_].artist, sizeof(results_[found_].artist), result[a] | "");
      copy(results_[found_].uri, sizeof(results_[found_].uri), result[u] | "");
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
    char name[52], artist[52], uri[52];
  };
  // Four results of a name, an artist and an address: the twelve fields an answer may map.
  static constexpr int MAX_ROWS = 4;
  // A text reaches the screen cut at 48 bytes: an address that long may be cut, and names another item or none.
  static constexpr size_t WHOLE_BELOW = 48;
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
    // The item itself by the address the search gave it (spotify://playlist/...), so Music Assistant plays exactly
    // what was tapped. Only when that address may have been cut on its way here, by name, with the artist where it
    // helps Music Assistant find the one meant.
    const char *kind = KINDS[kind_];
    const Result &r = results_[i];
    JsonDocument fields;
    const size_t uri_len = strlen(r.uri);
    if (uri_len && uri_len < WHOLE_BELOW && strstr(r.uri, "://")) {
      fields["media_id"] = r.uri;
    } else {
      fields["media_id"] = r.name;
      if (r.artist[0] && (strcmp(kind, "track") == 0 || strcmp(kind, "album") == 0)) fields["artist"] = r.artist;
    }
    fields["media_type"] = kind;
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
  add_tile("search", [this]() { return new PlayerTile(this); });
  add_card("search", [this]() { return new SearchCard(this); }, true);
}

void MaSearch::on_message(JsonObjectConst message) {
  if (card_) card_->answer(message);
}

}  // namespace esphome::ma_search
