# Lanternreach

A small online role-playing game in 3D: an island whose lamps went out, four callings, five
lands, and stairs that lead somewhere else every time. Written in C with raylib, on top of
[marshal_stream](../../libs/marshal_stream/README.md) for the network and
[Marshal](../../vendor/marshal/README.md) for saves and live settings.

It takes its genre from the big online RPGs of the 2000s: a trinity of tank, healer and
fighters, quests, talents, gear, dungeons, guilds. The world, names, creatures, music and
pictures are its own. Sculptures and painted surfaces were generated with Higgsfield from concept pictures made for this
game, then made light, jointed and packed by [tools/art](tools/art); animation, light, sky, water, effects, icons and
every sound are code.

| | |
| :--- | :--- |
| ![A town square at dusk](media/town.jpg) | ![Wrecked ships on a dried sea](media/flats.jpg) |
| ![A glass giant about to strike along four lines](media/vault.jpg) | ![The Hollow Cantor in the Sunken Choir, about to strike in a circle](media/keeper.jpg) |
| ![The last lamp burning in a dark hall](media/lamp.jpg) | ![A leader of the Sunken Choir on a phone, with buttons for two thumbs](media/phone.jpg) |
| ![A rider on a stag between old oaks and heather](media/ride.jpg) | |

## Play

```sh
make play RAYLIB=/path/to/raylib/src     # raylib 6, built for the desktop
make web  RAYLIB=/path/to/raylib/src     # build/web/index.html, one file, needs Emscripten 4 or newer
```

Without `RAYLIB=` the installed raylib is used (`pkg-config`). "Alone" on the title screen starts a
whole world inside the client, with seven other travellers in it, who are bots. The page also works from a
plain file server, on phones too, and keeps heroes in the browser.

| Key | |
| :--- | :--- |
| W A S D, mouse drag, wheel | walk, look, zoom |
| Space, Shift | jump, roll. A roll dodges everything for a moment |
| 1 to 8, R, Q | abilities, start or stop striking, tonic. 1 walks up to a foe that is too far and goes on striking; the other close blows walk the last few steps |
| Tab or click, E, H | choose a foe, talk, gather or fish, ride |
| G, or click an errand or a spot on the map | walk there by oneself; a fight or any step of one's own stops it |
| B N L M P | bag, talents, quests, map, deeds and lodge |
| Enter, O | chat; talk and friends. `/w NAME` whispers, `/r` answers, `/p` company, `/l` lodge, `/trade`, `/duel`, `/lodge NAME` |
| Gamepad | left stick walks, right stick looks, X Y RB RT and the same with LB held are the abilities, A talks or jumps, B rolls, LT chooses a foe; F5 lists the rest |
| F10, F6 | radial view settings; reload the client's code (`make hot-play`) |

## What there is to do

- **Four callings**: Bulwark (holds foes), Ashblade (quick knives), Emberwright (fire and frost),
  Chimewright (mends with bells). Eight abilities each, four times a choice of three talents, a build-and-spend rhythm.
- **Five lands** for levels 1 to 20 with 37 errands, gathering, fishing (ten kinds, the heaviest you caught is remembered, and they bite sooner when a shower comes over),
  suppers cooked from the catch that feed everybody near, wandering terrors that
  want a group, and bounties that never run out.
- **The Hush**: every ten minutes or so fog comes in from the sea. Beacons that stay lit make their whole
  land give more experience, so strangers have a reason to stand together.
- **Four descents**, dug anew each time, with depths up to 60, eight omens that bend the rules, a
  swift reward and a table of records. On the way down one picks sparks, one of three at a time out of sixteen,
  which last until the way back up, so no two descents are played alike. Side rooms hold a chest,
  or a cold lamp, a wishing well or a quiet bell. Go with friends, with hired companions,
  or ask for strangers from anywhere: whoever wants the same descent is put together.
- **Keepers' letters**: foes, chests and fishing lines give up letters that say where something is buried. The
  map shows a circle, a glint on the ground shows the spot, and somebody is always sitting on it. Half of them hold
  another letter, and the third of a row pays best. Company shares in it.
- **The long watch**: four against four over three lamps, three or four minutes, everybody equally
  strong. Hired fighters fill the empty places, so there is always a match.
- **The last lamp**: one hall, one light and four ways in for the dark. Waves grow until the light goes out, usually after
  five to ten minutes; omens bend some of them, and the chest and the table of the best count how many it stood. From level 3 on, alone, in company or with strangers.
- **Lamplings**: nineteen small creatures with a light of their own, each found by doing one thing often enough.
  One of them trots along behind you, and others see it.
- **After level 20**: the afterglow (experience goes on becoming small steps you place where you like), deeper descents, gear to strengthen and reforge, kindled items with powers of their
  own, 32 deeds with titles, lodges (guilds) that grow, and the dark of the day: one descent a
  day that is the same for everybody.
- **Coming back**: time away rests a hero, and a rested one learns twice as much from foes for a while.
- **People**: companies of four, trade, duels, lodges, chat, whispers, and a list of friends that says who is awake and where and
  calls them along from anywhere. Gestures and ready words need no keyboard; on a phone the page opens a real text field for the rest. Ivy at the stable gives anybody another look for gold.
  Every shop shows the same market board: offer things for gold and the gold finds you, awake or later. The game's own
  travellers offer and buy a little too, so a quiet world has a market.

## Run a world

```sh
make web serve                           # port 7777: UDP, WebSocket and the page itself
./build/lanternreach-server --port 7777 --players 1000 --save world.marshal --rules rules.marshal \
                            --web build/web --origin https://play.example.org
```

While anybody is there, eight travellers played by the game itself walk the island too, marked as such. They keep up
with the people, and come along when somebody asks for strangers. `--travellers 0` sends them home.

The server is one Linux process with one port. Desktop clients speak UDP; browsers load the page
and open a WebSocket on the same number. A page that comes from a world
that is awake says how many are there and goes to it by itself; playing alone is one click beside it. For browsers on the internet, put a TLS proxy in front of
the TCP port and name the page with `--origin`. UDP is not encrypted, and a hero belongs to whoever
holds its 16-byte token, so treat it as a game among friends until that changes.

The world is saved every minute and when the server stops, to a new file that then takes the old one's
place. `rules.marshal` holds the balance (experience, health, damage, drop chance, length of the tide
and more) and is read again whenever it changes, without a restart.

## How it is put together

```
src/data.h        every number and word of the game: classes, foes, quests, people, places
src/place.h       the island and the descents, built from a seed on both sides alike
src/sim.c, sim_*  the world: 30 steps a second, no allocation, no raylib, no network
src/wire.h        what travels: one flat frame per player, no pointers
src/hall.[ch]     guests of a world: one MsSession each, heroes, joining
src/link.h        the other end of that, used by clients and by bots
src/server.c      sockets, page, save thread
src/store.[ch]    Marshal files: heroes, records, lodges, rules, settings
src/bot.h         a player made of rules, for tests, load and the wanderers in a solo world
src/client/       the picture, the sound and the glass
```

- **The server decides.** A client sends its last few moves and orders; it gets back a frame
  with what it can see. marshal_stream sends the difference to the last frame that arrived.
- **Your own steps are not waited for.** Client and server run the same `motion_step`, bit for bit
  (hence `-ffp-contract=off`), so walking, jumping and rolling answer at once. When the server
  disagrees, the difference fades over a tenth of a second. Everybody else is drawn slightly in the past, between
  two frames that did arrive.
- **Crowds** are cut by distance: a frame carries the 96 bodies that matter most out of a grid. One
  thread holds a thousand players: with all of them crowded around the first town on a 4-core cloud
  machine it used about 75 percent of one core and sent 27 KB a second to each; spread out it is 4 to 5 KB.
- **Solo is the same code** with the network left out: client, hall and bots in one process.
- **Saves are read by name**, so a file from an older build loads and new fields keep their defaults.

## The picture, and how fast it is

`assets/art.pack` (9.5 MB) holds 69 sculptures with a near and a far shape each, 16 surfaces and 8 kinds of leaves.
To make it again: `python3 tools/art/bake.py SOURCE_DIR BAKED_DIR`, then `python3 tools/art/pack.py BAKED_DIR TILES_DIR assets/art.pack`.
The sources (GLB files and paintings) are not in the repository.

The menu has three picture settings: Fast, Good and Finest, which draw up to 1.5, 2.6 and 6 million pixels of the 3D. Letters
and buttons always have the full sharpness of the screen, phones included. When pictures come too slowly the 3D is drawn
smaller, but only if that turns out to be faster, and it grows back when there is time again; if it is not enough and nobody
chose a setting, the game goes to Fast. A phone starts there. The last line of the menu says how many pictures a second
there are and how large the 3D is drawn.

Milliseconds for one picture of 1280x720, on four processor cores with **no graphics card**, before and after the sculptures:

| | Fast, before (793x446) | Fast | Good, before | Good |
| :--- | ---: | ---: | ---: | ---: |
| Town | 93 | 258 | 163 | 374 |
| Woods | 117 | 264 | 193 | 349 |
| Belfries | 63 | 148 | 115 | 200 |

That compares one version with the other. It says little about a real graphics card, which nobody has measured yet.

## Checks

```sh
make test      # the real server under a flood and over a restart, rules, a bot party through a descent, trade and lodges, saves, network, nonsense orders; ASan and UBSan
make sound     # renders every tune and effect and measures loudness and clipping
make crowd     # five hundred bots against a server on this machine; start `make serve` first, with --local
```

