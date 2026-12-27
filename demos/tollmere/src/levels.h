/* levels.h - the twelve isles of the demo. `make test` proves that every one can be solved.
   Isles 3, 5, 6, 8, 9 and the duets were found by tools/forge.c and chosen by hand. */
#ifndef TOLLMERE_LEVELS_H
#define TOLLMERE_LEVELS_H

typedef struct Level { const char *name, *hint, *map; const char *guide[2]; } Level;

#define LEVEL_COUNT 12u
#define LEVEL_FIRST_DUET 9u

static const Level levels[LEVEL_COUNT] = {
    /* The Low Water: bronze and lilies */
    { "First Toll", "Push the bell into its cradle.",
      "..#..\n"
      "@.b..\n"
      "..#._\n"
      ".....\n", { 0, 0 } },
    { "The Lily Stair", "A bell that cannot move rings. Bronze sends lilies away.",
      "...@#..\n"
      "...b#..\n"
      "...o#..\n"
      ".b.~#..\n"
      "...~.._\n", { 0, 0 } },
    { "Two Banks", "Lilies carry bells as well as keepers.",
      "..~@#.\n"
      "...b~.\n"
      "..b._.\n"
      "~~o..~\n"
      "._~.#.\n", { 0, 0 } },
    /* The Reedbed */
    { "Bowing Reeds", "Reeds bow to a ring. Bowed reeds rise again.",
      "##...##\n"
      "@.b.r._\n"
      "##...##\n", { 0, 0 } },
    { "The Comb", "One ring turns every clump on its way.",
      "..~.#~\n"
      "~~##_.\n"
      "...r,,\n"
      "@br,b_\n"
      "~..~#.\n", { 0, 0 } },
    { "Long Grass", "A ring that meets a bell goes on in that bell's voice.",
      "#.~~#.~\n"
      "#..o..~\n"
      "~#~~._#\n"
      "~~.r.r.\n"
      "@br,br.\n"
      "#...~~_\n", { 0, 0 } },
    /* Glasswater */
    { "Glass Calls", "Glass calls lilies back.",
      "..@#..\n"
      "..g#..\n"
      ".b~.._\n"
      "..~...\n"
      "..o...\n", { 0, 0 } },
    { "The Ferry Voice", "Both bells are glass. Which one stays behind?",
      "#...~.\n"
      "#....~\n"
      "~@gg..\n"
      "..~~._\n"
      ".#o_~~\n", { 0, 0 } },
    { "Conversation", "Bronze sends, glass calls, reeds listen to both.",
      "#~...~.\n"
      "...~#o#\n"
      ".~._.~~\n"
      "_gr.gr~\n"
      "#.@g.r.\n"
      "_r.~...\n", { 0, 0 } },
    /* The Duet Shore: keepers 0 and 1 move together */
    { "Someone Was Here", "An echo moves when you do. It cannot hear you.",
      "..#~~\n"
      "r.g..\n"
      "r~.~&\n"
      "_@b~,\n", { "eeeeeeeeee", "nwwwwnwsss" } },
    { "Across the Reeds", "Wait for each other. That is a move too.",
      "~##@.\n"
      "._.g.\n"
      "~.~#.\n"
      "_&rg.\n", { "eswweesswwww", "nnsnnnnnnnnn" } },
    { "Four Hands", "Neither of you can do this alone.",
      "..r&.\n"
      "~~rb.\n"
      "_.@b#\n"
      "#_r.#\n", { "eeeenensnenwnesw", "eswwnwsseewnwssw" } },
};

static const char *const grove_names[4] = { "The Low Water", "The Reedbed", "Glasswater", "The Duet Shore" };

#endif
