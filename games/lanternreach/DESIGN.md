# Design notes

## Why it is made this way

The wish was a 3D online RPG in the spirit of the classic ones that is engaging and worth coming
back to. Most of the work went where games made with a lot of help from a model are said to fall
short: they look good in a picture, and then the controls, the challenge or the reasons to go on are missing.

What was read before starting, and what it changed here:

- [Harness design for long-running apps](https://www.anthropic.com/engineering/harness-design-long-running-apps):
  build one feature at a time, judge the running program instead of the code, with hard criteria and
  a sceptical eye. Hence `src/client/script.h` (the real client driven by words, with pictures), the bots, and tests that
  play whole descents.
- [Prompting Opus 5.6](https://platform.claude.com/docs/en/build-with-claude/prompt-engineering/prompting-claude-opus-5-6):
  pictures stay plain unless one insists. Hence a full look: light, fog, bloom, grass, a palette for each land and hour.
- [An early 3D demo review](https://www.mindstudio.ai/blog/claude-opus-5-6-3d-game-demo/) found cameras
  stuck in walls, clipping props, foes that get stuck, unclear goals. The camera here sees through what stands behind it, and foes
  find their way around things or walk home. The next errand is always on the glass with an arrow.
- [Players' complaints](https://www.gizbot.com/gaming/news/people-are-building-games-in-hours-with-claude-opus-5-6-ai-but-reddit-is-not-fully-convinced-130613.html)
  about such games: pretty, but no fun, no challenge. Foes warn on the ground before they strike,
  a roll dodges, leaders have patterns, and depth raises the stakes for as long as somebody goes on.
- [A comparison with careful design](https://decrypt.co/374560/dumbest-ai-prompt-claude-beat-careful-game-design):
  a concrete bar for quality and separate rounds of criticism beat one long wish list.
- [How far one game server goes](https://braindetox.kr/en/posts/game_server_scaling_limits.html): crowds are the
  problem, because everybody sees everybody. Hence the cut to the 96 bodies that matter.

From the owner's game Delve and its review came the feel of the network: act at once on one's own keys, draw others between
two known moments, fade corrections, never take a move twice, and mind the thumbs on a phone.

## Loops

| How long | What |
| :--- | :--- |
| seconds | build charges, spend them, step out of the red |
| minutes | an errand, a bounty, a name with gold around it, something better to wear |
| ten minutes | the Hush, a reason for everybody to run to the same beacon |
| four minutes | a long watch against other people, or against hired fighters who play to win |
| five to ten minutes | the last lamp: one wave more than last time |
| half an hour | a descent with companions, one step deeper than last time |
| a day | the dark of the day, the same for all, with its own table |
| weeks | records, titles, +10, kindled pieces, lamplings, the afterglow, a lodge that grows |

## Numbers worth knowing

- A bot that never sleeps reaches level 20 in about an hour; a person will need several.
- Every calling clears the first depths alone at about the same pace. A company of four wears what it finds down
  to depth 10 without falling, begins to fall around 16, and needs skill beyond 20.
- Each step of the afterglow costs what a last level cost, and 5 percent more with every step taken, up to five times
  that. A full statistic (40 steps) is worth 20 percent might or 40 percent health, about two or three depths.
- Whoever asks for strangers waits half a minute at most; hired companions fill what is still empty. A lampling comes by
  luck, and for certain after twice the expected number of tries.
- 1,000 bots in one world: 28 KB/s down each, about 75 percent of one core, 217 MB, longest silence 100 ms.
- Health of foes grows 5 percent a depth and their damage 2.2 percent; both are live rules.

- A long watch between eight hired fighters lasts about three and a half minutes; over 60 of them neither side won
  more than its share (35 to 25).
- The last lamp, played by bots at levels 3 to 20 in plain to kindled gear, alone or with three hired companions, stood
  5 to 16 waves and 4 to 11 minutes, each calling 10 to 12 on average over eight worlds. Foes gain 7.5 percent health and 4.5 percent damage with every wave.

## Not done

- No accounts: a hero belongs to whoever holds its token, and UDP is in the clear.
- One process holds the world. There is no second server to walk to.
- Nobody but bots has played it for long. Expect the balance to want a hand after real evenings.
- Performance was measured without a graphics card; frame rates on real machines and phones are unknown.
