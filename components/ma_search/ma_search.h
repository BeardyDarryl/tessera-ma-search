#pragma once
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::ma_search {

class SearchCard;

// The plugin: a tile of a Music Assistant player ("search") and the card it opens ("search"), which asks Home
// Assistant through the app (tessera::send) and hears the answers here.
class MaSearch : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;

  // The card that is open, to hand it its answers.
  SearchCard *card_ = nullptr;
  // Music Assistant's config entry, found once (music_assistant.search needs it); "" until then.
  char entry_[48] = "";
  // The choices of the tile that opened the card: a card gets no options of its own, so the tile leaves them here in
  // its on_tap, just before it opens the card.
  char kind_[12] = "track";
  char enqueue_[12] = "play";
  bool library_ = false;
};

}  // namespace esphome::ma_search
