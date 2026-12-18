# Amplia Help

Amplia is a new player for the Linux desktop, inspired by the soul of Winamp: one window, no
browser, and the music keeps playing while you fiddle with the list.

## The main window

- **Display**: elapsed time (or remaining, with `Ctrl+T`), track title, artist, and on the
  right the bitrate, sample rate and channel indicators. `kHz` and `STEREO` light up when
  the file has something to show.
- **Buttons**: previous, play, pause, stop, next, eject and volume. `L R` is the level
  meter; `EQ` and `123` light up the equalizer and the track counter.
- **A wider window reveals more**: the panel uses whatever width is left. Widened, the
  window fits the **album cover** in the gap between the level meters and the spectrum — if
  there is no room for the twenty bands to stay readable, the cover simply does not appear,
  and nothing else moves.
- **Scrolling title**: the title bar shows the track and artist, scrolling when it does not
  fit.
- **Footer**: on the left the metadata queue counter and the version; on the right the
  transient messages.

## The playlist

One row per track, with duration; the playing track is marked and, when the queue panel is
open, the queue sits right under it.

- **Sort**: title, artist, album, path, duration or modification date. `Shuffle` shuffles
  the order; `Repeat` makes the list loop.
- **Enqueue** (or `Alt+click` a row; again to take it out of the queue) puts the track ahead
  of the order without losing the rest. Queue entries carry an origin: playlist, library or radio.
- **Remove**: `Delete` or `Alt+click` on a queue row drops the track; `Delete` removes the selection, `Ctrl+Delete` keeps only it, `Alt+Delete`
  drops files that vanished from disk.
- **Editing**: drag rows to reorder; `Alt+↑`/`Alt+↓` move the selection up or down;
  `Ctrl+Z`/`Ctrl+B` go to the start/end; `Ctrl+F` opens the selected track's folder.
- **Font**: `Ctrl+=` and `Ctrl+-` grow and shrink the text; `Ctrl+Shift+0` resets it.

## Bookmarks

Bookmarks store a point in a track so you can come back to it later.

- `Ctrl+Alt+B` bookmarks the current position of the playing track.
- `Ctrl+Alt+I` opens the bookmark list; there, `Go to` (or double-click, or Enter) starts
  playing the bookmarked track at the saved time, and `Remove` (or `Delete`) removes the
  bookmark.
- With the playlist focused, `Alt+I` (or `Mark selection` in the playlist menu) adds the
  selected rows as bookmarks at their start. The playlist context menu also offers
  `Mark selection`.
- A bookmark stores the path, title and time; it does not change the playlist. If the file
  is gone, the jump fails and the bookmark stays in the list.

Bookmarks live in `amplia.ini`, next to the preferences.

## The queue (N)

The `Fila (N) ⌄` button opens and closes the panel. Each row says where the track came from
(`PLAYLIST`, `BIBLIOTECA`, `RÁDIO`) and how long it is. The queue **survives closing**: the
app stores the list and the origins, and on the next start it comes back — paused, on the
same track, so you decide when to continue.

While a track is playing (or paused), it appears on its own line at the top of the queue
block, marked with ▶, so you can see what is playing without looking in the playlist.
That line is display only: it is not counted in *Queue (N)*, is not played, removed or
reordered with the queue, and goes away when playback stops or the track ends. On it,
`Alt+3` shows the file information; no other actions apply.

Rejecting a radio track (removing it from the queue) is information: it feeds the history
the station uses to avoid what you did not want to hear.

While a station is running the header reads **"Queue (N) — station running"**: the list
belongs to the station, it refills when the list ends, and **your playlist is not touched** —
no station track is added to it.

## The Library

`Opções ▸ Biblioteca` opens a window with the whole collection, separate from what is
playing.

- **Views**: all tracks, added in the last 3 days, modified in the last 3 days, played in
  the last 2 weeks, never played, most played and top rated.
- **Search**: filters by title, artist or album as you type.
- **Columns**: click a header to sort; `Nota` takes a click to rate 0 to 5 stars, and
  clicking the same rating clears it.
- **Footer**: Play, Enqueue, Add to playlist and (in radio mode) Play station from this
  track. `Alt+click` a row enqueues — and, if it is already queued, removes it; double click
  plays. Play station
  fills the queue from the chosen track (or the one playing) without playing anything.

- **Evaluate BPM and key**: `Options ▸ Evaluate BPM and key of the library…` measures what
  has never been measured, without playing any sound: it reads 20 seconds of each file,
  stores the result and stops. It runs **one track at a time** in a separate thread, so you
  can keep using the player while it works. The window shows progress, an **estimate of the
  finish time** and, at the end, how many were measured and how many were **not** — with the
  reason for each one (too short, no music, no beat, no key or low confidence). **A track gets
  two tries**: below the 40% confidence floor it is noted with the reason and is not tried
  again — the *How measurement works* link next to the counter in Local radio and Mood, and
  the evaluation window, explain the rule. In `Alt+3`, **Do not measure this track** keeps it
  out of every run. Check *Re-measure the tracks with low confidence too* to include those
  that already had a measurement. The
  result feeds Local radio and Mood, and never touches the tags.
- **Unmeasured tracks**: `Options ▸ Unmeasured tracks…` lists the ones that were already
  tried and did not pass the floor, grouped by reason, with the **Re-measure these** button
  giving them a new chance.

### Humor (mood)

The **Humor** node is a two-axis plane: **Agitation** (slow ↔ fast, driven by BPM) and
**Tone** (cold, minor ↔ warm, major). **Stability** sets the width of the target — from
"this track and its neighbours" to "the whole station may drift three BPM steps". The fourth
slider is the **Blend**: 0% is only the mood, 100% is only what you have been listening to.

- The mood list (factory and yours) lives in the **combo** next to the title. Picking one
  loads the four sliders.
- Moving the sliders is a **draft**: the preview below changes right away, but the queue
  only starts on **Play**. The orange notice says so, and **Revert** puts the sliders back
  on the chosen mood.
- **Save as…** stores the point under a name of yours; **Remove** deletes yours. Factory
  moods do not change: save a variation.
- Until the library has been measured, the preview is decided by the mood's **genre
  lexicon**. As you listen, measured BPM and key start to weigh in — and the station gets
  better. The footer shows how many tracks have been measured.

### Local Radio

**Local Radio** is the irradiation of the playing track: the station starts from it and
from what you have been listening to (the last five), with a slider deciding how much of
each.

- The first queue entry is the seed; the rest is the station.
- Picking rules: artist, album, genre, era, tempo and key; the same track is never
  suggested twice, repeated artists are spaced out in the first picks, and now and then a
  discovery from someone you barely play comes in.
- The panel shows the preview: 20 tracks the station would use right now.

## Sharing analyses

BPM and key measurements can leave here and enter another library. The file is **plain
text** (TSV), it holds no track path, and nothing in it is executed.

- **Export**: `Options ▸ Export analyses…` writes only what was **measured here**
  (`analyzed = 1`), with artist, album, title, duration, BPM, key and confidence. With the
  Library filtered by artist it asks whether to export **only that artist** or the whole
  library. What came from outside is never re-exported: the dataset does not become a
  chain letter.
- **Import**: `Options ▸ Import analyses…` opens the **preview** before writing anything.
  It shows, per work, what would happen — *Inherit*, *Already measured here* or *Not in this
  library* — plus the summary. Inheritance enters with **70% of the file's confidence** and
  is marked as inherited: a starting point, not a measurement made here. The local
  measurement is **never** overwritten, and a work only matches when the key (normalized
  artist, album and title) and the duration, within 3 seconds, both agree.
- **Undo**: `Options ▸ Undo analysis import…` takes the tracks back to their previous state.
  It is exact, not optimistic: a track **only** goes back if it is still the way the
  inheritance left it; if you played (or measured) it afterwards, the local measurement wins
  and the track stays as it is.
- **Limits**: file up to 32 MB, 2 million lines and **200 thousand works**; beyond that the
  read refuses before parsing the content. The app fetches nothing from the network to
  import or export — the file travels by your hand.

## Alt+3 — file information

Shows and edits tags (title, artist, album, track, year, genre, comment, composer,
publisher) and BPM (`TBPM`). On the right, two readings:

- **Local analysis**: `BPM da tag` and `Tom da tag` come from the file itself (`TBPM` and
  `TKEY`); `BPM percebido` and `Tom percebido` are measured while playing and are **not**
  written to the file.
- Writing is safe by construction: the app writes a temporary copy and swaps it in one go,
  and warns that interrupting the process halfway may corrupt the tags.

## Equalizer, appearance and preferences

- `Alt+G` opens the equalizer with ready-made curves and your saved curve.
- `Ctrl+,` opens Appearance: ready themes, the colour editor and the playlist font.
- `Ctrl+P` opens Preferences: output device, ReplayGain, Last.fm, library folders,
  language.

## Shortcuts

| Key | What it does |
| --- | --- |
| `X` / `Space` / `C` | Play / pause / pause |
| `B` / `Z` | Next / previous |
| `V` | Stop |
| `S` / `R` | Shuffle / repeat |
| `→` / `←` | Forward and back 5 seconds |
| `↑` / `↓` | Volume |
| `M` | Mute |
| `Num 1` / `Num 3`, `Ctrl+←` / `Ctrl+→` | Jump 10 tracks |
| `L` / `Shift+L` | Add files / add folder |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | New playlist / open / save |
| `Delete` / `Ctrl+Delete` / `Ctrl+Shift+Delete` | Remove / keep only the selection / clear |
| `Alt+Delete` | Remove the files that vanished |
| `,` (comma) / `J` / `Num .` | Jump to file… |
| `Ctrl+J` | Jump to time… |
| `1`…`9` / `0` | Jump to 10%…100% of the track |
| `Ctrl+Z` / `Ctrl+B` | Start / end of the list |
| `Alt+↑` / `Alt+↓` | Move the selection in the playlist |
| `Ctrl+F` | Open the selected track's folder (playlist) |
| `Alt+3` | File information |
| `Ctrl+Shift+Q` | Open and close the queue |
| `Ctrl+Shift+R` | Shuffle the list (playlist) |
| `Ctrl+Alt+A` / `Ctrl+Alt+D` / `Ctrl+I` | Select all / none / invert |
| `Ctrl+Alt+B` / `Ctrl+Alt+I` | Bookmark the current track / edit bookmarks |
| `Alt+I` | Bookmark the playlist selection |
| `Shift+R` / `Ctrl+V` | Stop after the current track |
| `Ctrl+T` | Toggle elapsed and remaining |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+Shift+0` | Playlist font: bigger / smaller / default |
| `Alt+W` / `Alt+E` / `Alt+G` | Main window / playlist / equalizer |
| `Ctrl+Tab` | Cycle through open windows |
| `Ctrl+P` / `Ctrl+,` | Preferences / appearance |
| `F1` | This help |

## Where Amplia keeps its files

Everything lives inside the Flatpak sandbox, under `~/.var/app/io.github.cassiofiorin.Amplia/`:

- `config/amplia/amplia.ini` — preferences, window, playlist, queue and bookmarks;
- `data/cassiofiorin/Amplia/library.db` — library, ratings, radio history and saved moods;
- `data/cassiofiorin/Amplia/` — caches (artwork, analysis).

## Sending feedback

`Ajuda ▸ Enviar opinião` opens the project issues:
<https://github.com/cassiofiorin/Amplia/issues>. A good report says what you did, what you
expected and what happened — and, for sound issues, the file format helps.

## Languages

Portuguese and English are **native languages** of the tool: both were written as source
text, not translated from each other. The help for each language is a text file in this
folder (`ajuda-pt.md`, `ajuda-en.md`), and the list sits in `idiomas.txt` — it shows up in
`Sobre o Amplia…`. A new language joins as a translation and only touches its own file and
one line of text: no code involved.
