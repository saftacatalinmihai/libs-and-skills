/* words.h - words typed on a phone. The game's own text line needs keys; a phone only shows some for
   a real text field of the page, so the web build opens one and picks the words up when it closes. */

enum { WORDS_NONE, WORDS_CHAT, WORDS_LODGE, WORDS_WHISPER, WORDS_NAME, WORDS_SERVER };
#if defined(PLATFORM_WEB)
EM_JS(void, web_words_open, (const char *title, const char *text, int most, int field), { Module.wordsOpen(UTF8ToString(title), UTF8ToString(text), most, field); });
/* 0: still being typed, 1: here they are, 2: put away */
EM_JS(int, web_words_take, (char *out, int capacity), {
    var w = Module.words; if (w === undefined) return 0;
    Module.words = undefined; if (w === null) return 2;
    stringToUTF8(w, out, capacity); return 1;
});
#endif

/* Asks the page for words; 0 when there is no page to ask or no need to. */
static int words_ask(App *a, U32 what, const char *title, const char *text, U32 capacity)
{
#if defined(PLATFORM_WEB)
    if (!a->touch) return 0;
    a->words = what; web_words_open(title, text, (int)capacity - 1, what == WORDS_NAME || what == WORDS_SERVER); return 1;
#else
    (void)a; (void)what; (void)title; (void)text; (void)capacity; return 0;
#endif
}
/* What was asked for, once it is there. */
static U32 words_take(App *a, char *out, U32 capacity)
{
#if defined(PLATFORM_WEB)
    U32 what = a->words; int got;
    if (!what) return WORDS_NONE;
    got = web_words_take(out, (int)capacity); if (!got) return WORDS_NONE;
    a->words = WORDS_NONE; return got == 1 ? what : WORDS_NONE;
#else
    (void)a; (void)out; (void)capacity; return WORDS_NONE;
#endif
}
