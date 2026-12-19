# Music search

Search Music Assistant from a Tessera screen and play what you find. A tile linked to a Music Assistant player opens
a search card with a keyboard. Type, press **Search**, and tap a result to play it on that player.

## Set up

1. Make sure Music Assistant is set up in Home Assistant (the Music Assistant integration, not only the add-on).
2. Add the plugin to a screen in Tessera. The screen builds once.
3. In Layout, place the **Music search** tile from the library's Plugins group.
4. In the inspector, choose the Music Assistant player that should play what you find. Choose what to search for
   first (tracks, albums, artists, playlists or radio), whether to search only your library, and what a tap on a
   result does to the queue.
5. On the screen, tap the tile, type, and press **Search**.

## Good to know

- The key to the right of the search field switches between tracks, albums, artists, playlists and radio. Switching
  while results show searches again.
- **123** switches the keyboard to digits and signs. **Del** removes the last character.
- Tap the search field, or press Back, to go from the results to the keyboard again.
- Up to six results show, each with its name and artist. Music Assistant plays a result by its name and artist, so
  for a track that exists in several versions it may pick another version than the one you saw.
- The plugin finds Music Assistant's config entry by itself the first time you search after the screen started. With
  more than one Music Assistant server, it uses the first one that is loaded.

## What it may do

- Ask Home Assistant `music_assistant.search` and read the config entries of the `music_assistant` domain
  (`config_entries/get`), through the Tessera app.
- Call `music_assistant.play_media` on the tile's player.

It sends nothing outside your home.
