# Music search

Control a Music Assistant player and search Music Assistant from a Tessera screen. The tile shows what the player
plays, with its cover and keys. Its **Search** key opens a card with a keyboard: type, press **Search**, and tap a
result to play it, or its **+** key to add it to the queue.

## Set up

1. Make sure Music Assistant is set up in Home Assistant (the Music Assistant integration, not only the add-on).
2. Add the plugin to a screen in Tessera. The screen builds once.
3. In Layout, place the **Music search** tile from the library's Plugins group, at 2x2 or larger. A tall tile (2x4)
   shows the cover large. For another player, place another tile.
4. In the inspector, choose the Music Assistant player for the tile. Choose what to search for first (tracks, albums, artists, playlists or
   radio), whether to search only your library, and what a tap on a result does to the queue.

## On the tile

- The cover, as wide as the tile, and under it the title and the artist of what the player plays.
- **Search** opens the search. A tap on the cover or the title does too.
- Previous, play or pause, next, and the volume down and up (5% a tap). On a narrow tile the volume keys give way.

## Searching

- The key to the right of the search field switches between tracks, albums, artists, playlists and radio. Switching
  while results show searches again.
- **123** switches the keyboard to digits and signs. **Del** removes the last character.
- Tap the search field, or press Back, to go from the results to the keyboard again.
- Up to four results show, each with its name and artist. A tap on a result plays it (as **When you tap a result**
  says), and the search closes. Its **+** key adds it to the end of the queue and keeps the search open, so you can
  add several; the row then says **Added to queue**.
- A result plays exactly that item. Only when its Music
  Assistant address is very long (48 characters or more) does the plugin play it by name and artist instead, and then
  Music Assistant may pick another version than the one you saw.
- The plugin finds Music Assistant's config entry by itself the first time you search after the screen started. With
  more than one Music Assistant server, it uses the first one that is loaded.

## Good to know

- Search results have no covers. Music Assistant serves them from its own server in your home, and Tessera fetches a
  plugin's pictures only from public hosts.

## What it may do

- Ask Home Assistant `music_assistant.search` and read the config entries of the `music_assistant` domain
  (`config_entries/get`), through the Tessera app.
- Call `music_assistant.play_media`, `media_player.media_play_pause`, `media_player.media_previous_track`,
  `media_player.media_next_track` and `media_player.volume_set` on the tile's player.

It sends nothing outside your home.