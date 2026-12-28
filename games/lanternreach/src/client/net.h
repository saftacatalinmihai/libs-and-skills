/* net.h - the wire between Link and a world: a socket, a browser WebSocket, or a Hall inside this program. */
#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#include <emscripten/websocket.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

/* Keeps the browser's packets until the next picture. */
typedef struct { U8 bytes[64][1500]; U32 length[64]; U32 head, tail; int open, failed; } WebQueue;
static WebQueue web_queue;
static int web_failed(const App *a) { (void)a; return web_queue.failed; }

#define WANDERERS 7u
typedef struct Wanderer { Link link; Bot bot; U32 guest; int live; F32 quiet; U32 level, tide, known; } Wanderer;       /* solo worlds are not empty: rule-made travellers share them */
static const char *const WANDERER_NAMES[WANDERERS] = { "Corwin", "Ysolde", "Tamsin", "Brindle", "Oswin", "Marigold", "Fenn" };

/* Saves live in one folder: ~/.local/share/lanternreach, or the browser's own storage. */
static const char *save_path(const char *name)
{
#if defined(PLATFORM_WEB)
    return TextFormat("/save/%s", name);
#else
    static int made; const char *own = getenv("LANTERNREACH_HOME"), *home = getenv("HOME"); if (own) return TextFormat("%s/%s", own, name);
    if (!made) { MakeDirectory(TextFormat("%s/.local/share/lanternreach", home ? home : ".")); made = 1; } return TextFormat("%s/.local/share/lanternreach/%s", home ? home : ".", name);
#endif
}
static void save_flush(void)
{
#if defined(PLATFORM_WEB)
    EM_ASM({ try { if (Module.saveKept) FS.syncfs(false, function(e) { }); } catch (e) { } });
#endif
}
static void net_save(App *a) { if (a->net == NET_SOLO && a->hall_ready) { hall_collect(a->hall); store_write(save_path("solo.marshal"), a->hall->heroes, a->hall->hero_count, &a->hall->save); save_flush(); } }

static void net_close(App *a)
{
    U32 i;
    if (a->net == NET_SOLO && a->hall)
    {
        for (i = 0; i < WANDERERS; i++) if (a->wanderers[i].live) { hall_close(a->hall, a->wanderers[i].guest); link_free(&a->wanderers[i].link); a->wanderers[i].live = 0; }
        if (a->hall_ready) { hall_collect(a->hall); store_write(save_path("solo.marshal"), a->hall->heroes, a->hall->hero_count, &a->hall->save); hall_close(a->hall, a->guest); }
        a->hall_ready = 0;
    }
#if defined(PLATFORM_WEB)
    if (a->net == NET_WEB && a->socket > 0) { emscripten_websocket_close(a->socket, 1000, "bye"); emscripten_websocket_delete(a->socket); }
#else
    if (a->net == NET_UDP && a->socket >= 0) close(a->socket);
#endif
    a->socket = -1; if (a->link_ready) link_free(&a->link); a->link_ready = 0; a->net = NET_NONE; a->has_frame = 0;
}

static U64 random_seed(void)
{
    U64 v = (U64)time(NULL) * 0x9e3779b97f4a7c15ull ^ (U64)(uintptr_t)&v;
#if defined(PLATFORM_WEB)
    v ^= (U64)(emscripten_random() * 4294967296.0) << 32 | (U64)(emscripten_random() * 4294967296.0);
#else
    int f = open("/dev/urandom", O_RDONLY); if (f >= 0) { U64 r; if (read(f, &r, 8) == 8) v ^= r; close(f); }
#endif
    return v;
}

#if defined(PLATFORM_WEB)
static EM_BOOL web_open(int t, const EmscriptenWebSocketOpenEvent *e, void *u) { (void)t; (void)e; (void)u; web_queue.open = 1; return EM_TRUE; }
static EM_BOOL web_message(int t, const EmscriptenWebSocketMessageEvent *e, void *u) { (void)t; (void)u; if (!e->isText && e->numBytes <= 1500 && web_queue.head - web_queue.tail < 64u) { U32 i = web_queue.head++ & 63u; memcpy(web_queue.bytes[i], e->data, e->numBytes); web_queue.length[i] = e->numBytes; } return EM_TRUE; }
static EM_BOOL web_error(int t, const EmscriptenWebSocketErrorEvent *e, void *u) { (void)t; (void)e; (void)u; web_queue.failed = 1; return EM_TRUE; }
static EM_BOOL web_close(int t, const EmscriptenWebSocketCloseEvent *e, void *u) { (void)t; (void)e; (void)u; web_queue.failed = 1; web_queue.open = 0; return EM_TRUE; }
#endif

/* address: "" for a world of one's own, host[:port] otherwise. Returns 0 with a reason in net_text. */
static int net_open(App *a, const char *address)
{
    U64 seed = random_seed(); U32 i;
    net_close(a); a->net_text[0] = 0; a->silence = 0; a->event_seen = a->said_seen = 0; a->space = 0; a->sequence = 0; a->play_tick = 0; a->target = 0; memset(a->actors, 0, sizeof a->actors);
    if (!link_init(&a->link, seed)) { text_copy(a->net_text, sizeof a->net_text, "Out of memory."); return 0; }
    a->link_ready = 1;
    if (!address[0])
    {
        if (!a->hall) { a->hall = calloc(1, sizeof *a->hall); a->wanderers = calloc(WANDERERS, sizeof *a->wanderers); }
        if (!a->hall->world) { if (!hall_init(a->hall, 16, 64, seed, save_path("solo.marshal"))) { text_copy(a->net_text, sizeof a->net_text, "Out of memory."); return 0; } }
        a->hall->own = 1; a->hall->world->rules.watch_wait = 5; a->hall->world->rules.seek_wait = 12; a->guest = (U32)hall_open(a->hall, 0); a->hall_ready = 1; a->net = NET_SOLO; a->net_time = 0;
        for (i = 0; i < WANDERERS; i++)
        {
            Wanderer *w = &a->wanderers[i]; S32 g = hall_open(a->hall, 0); if (g < 0 || !link_init(&w->link, seed + 77u * i + 1u)) continue;
            w->guest = (U32)g; w->live = 1; w->quiet = 8; w->level = w->tide = w->known = 0; bot_init(&w->bot, 500u + i); w->link.me.token[0] = (U8)(i + 1u); w->link.me.token[15] = 0x77; w->link.me.class_id = (U8)((i + 1u) % CLASS_COUNT); w->link.me.look[0] = (U8)(i * 3u); w->link.me.look[1] = (U8)(i & 7u); w->link.me.look[2] = (U8)(i * 5u); w->link.me.look[3] = (U8)(1u + i); text_copy(w->link.me.name, NAME_MAX_LR, WANDERER_NAMES[i]);
        }
        return 1;
    }
#if defined(PLATFORM_WEB)
    {
        EmscriptenWebSocketCreateAttributes q; char url[160]; emscripten_websocket_init_create_attributes(&q);
        if (!emscripten_websocket_is_supported()) { text_copy(a->net_text, sizeof a->net_text, "This browser has no WebSocket."); return 0; }
        snprintf(url, sizeof url, "%s%s%s", strstr(address, "://") ? "" : EM_ASM_INT({ return location.protocol === "https:" ? 1 : 0; }) ? "wss://" : "ws://", address, strstr(address, "://") ? "" : "/play"); q.url = url; q.protocols = NULL; q.createOnMainThread = EM_TRUE; memset(&web_queue, 0, sizeof web_queue);
        a->socket = emscripten_websocket_new(&q); if (a->socket <= 0) { text_copy(a->net_text, sizeof a->net_text, "Could not connect."); return 0; }
        emscripten_websocket_set_onopen_callback(a->socket, NULL, web_open); emscripten_websocket_set_onmessage_callback(a->socket, NULL, web_message); emscripten_websocket_set_onerror_callback(a->socket, NULL, web_error); emscripten_websocket_set_onclose_callback(a->socket, NULL, web_close);
        a->net = NET_WEB; return 1;
    }
#else
    {
        char host[64], port[8] = "7777"; const char *colon = strrchr(address, ':'); struct addrinfo want, *found = NULL; U32 n = colon ? (U32)(colon - address) : (U32)strlen(address);
        if (n >= sizeof host) n = sizeof host - 1u; memcpy(host, address, n); host[n] = 0; if (colon) text_copy(port, sizeof port, colon + 1);
        memset(&want, 0, sizeof want); want.ai_family = AF_UNSPEC; want.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(host, port, &want, &found) || !found) { snprintf(a->net_text, sizeof a->net_text, "Nobody knows the name \"%s\".", host); return 0; }
        a->socket = socket(found->ai_family, SOCK_DGRAM, 0);
        if (a->socket < 0 || connect(a->socket, found->ai_addr, found->ai_addrlen)) { freeaddrinfo(found); text_copy(a->net_text, sizeof a->net_text, "Could not open a socket."); return 0; }
        freeaddrinfo(found); fcntl(a->socket, F_SETFL, O_NONBLOCK); a->net = NET_UDP; return 1;
    }
#endif
}

static void net_receive(App *a, double now)
{
    if (a->net == NET_UDP)
    {
#if !defined(PLATFORM_WEB)
        U8 b[1600]; ssize_t n; while ((n = recv(a->socket, b, sizeof b, 0)) > 0) { a->bytes_in += (U32)n; link_receive(&a->link, b, (U32)n, now); }
#endif
    }
    else if (a->net == NET_WEB) while (web_queue.tail != web_queue.head) { U32 i = web_queue.tail++ & 63u; a->bytes_in += web_queue.length[i]; link_receive(&a->link, web_queue.bytes[i], web_queue.length[i], now); }
}

void solo_keep_up(Hall *h, U32 guest, U32 level);
/* What the travellers say: little, and only when something happened. */
static void wanderer_talk(App *a, Wanderer *w, U32 i)
{
    static const char *const HELLO[] = { "Evening. Or morning. Hard to say here.", "Mind the boars past the bridge.", "Lamp still lit? Good.", "If you want company, just ask.", "I heard a bell under the ground. Did you?", "My boots are full of heather.", "The stairs were different yesterday." };
    static const char *const FOG[] = { "Fog's coming in. To the beacon!", "Not again. Beacon, everybody.", "I can smell it. Get to a light." };
    static const char *const HELD[] = { "Still burning!", "Same time next tide, then.", "Who else needs to sit down?" };
    static const char *const UP[] = { "Ha! Level %u.", "Level %u. My mother would be proud.", "That makes %u." };
    const WireFrame *f = w->link.frame; U32 dice = hash2(a->hall->world->tick, i); int with = 0; F32 d = distance(f->motion.x, f->motion.z, a->px, a->pz); const char *t = NULL; U32 k;
    if (a->frame.watch.waiting && !f->watch.waiting && !f->space && f->level >= WATCH_LEVEL && i % 2u == 0 && dice % 40u == 0) link_order(&w->link, ACT_WATCH, 1, 0);       /* some like to come along */
    if (i >= 2u && f->level < 4u + i % 4u) { solo_keep_up(a->hall, w->guest, 4u + i % 4u); w->level = 0; }
    if (a->has_frame && a->frame.level > 3u && f->level + 1u + i % 3u < a->frame.level && w->quiet < 0) { solo_keep_up(a->hall, w->guest, a->frame.level - 1u - i % 3u); w->level = 0; }
    if (a->frame.seek && !f->seek && !f->watch.waiting && !f->space && !f->mates[0].id && (a->frame.seek == SEEK_HOLD ? f->level >= HOLD_LEVEL : f->level + 1u >= DESCENTS[(a->frame.seek - 1u) % DESCENT_COUNT].level) && a->hall->world->tick % 40u == i * 5u && dice % 3u == 0) link_order(&w->link, ACT_SEEK, a->frame.seek, a->frame.seek_depth);
    w->quiet -= TICK_DT; if (!w->level) w->level = f->level;
    for (k = 0; k < PARTY_MAX - 1u; k++) if (f->mates[k].id && f->mates[k].id == a->frame.self) with = 1;
    if (with && !(w->known & 2u)) { w->known |= 2u; w->quiet = 20; link_say(&w->link, SAY_NEAR, dice & 1u ? "Lead on, then." : "Gladly. After you."); return; }
    if (!with) w->known &= ~2u;
    if (f->level > w->level) { w->level = f->level; if (w->quiet <= 0) t = TextFormat(UP[dice % 3u], f->level); }
    else if (f->tide != w->tide) { if (f->tide == TIDE_WARNING && dice % 4u == 0) t = FOG[dice / 4u % 3u]; else if (w->tide == TIDE_HIGH && f->tide == TIDE_CALM && dice % 4u == 0) t = HELD[dice / 4u % 3u]; w->tide = f->tide; if (t) { link_say(&w->link, SAY_ALL, t); w->quiet = 60; return; } }
    else if (w->quiet <= 0 && d < 7 && a->has_frame && !a->space && !f->space && !(w->known & 1u) && !(f->self_state & ES_FIGHT)) { w->known |= 1u; t = HELLO[(i + dice) % COUNT_OF(HELLO)]; link_order(&w->link, ACT_EMOTE, ACTION_WAVE, 0); }
    if (t && w->quiet <= 0) { link_say(&w->link, SAY_NEAR, t); w->quiet = 45; }
}
static void wanderer_step(App *a, Wanderer *w, U32 i, double now)
{
    U8 b[MS_DATAGRAM]; U32 k; MoveInput move = { 0, 0, 0 };
    while ((k = hall_pop(a->hall, w->guest, b, sizeof b)) != 0) link_receive(&w->link, b, k, now);
    link_update(&w->link, now);
    if (w->link.self && w->link.frame)
    {
        { U32 n = a->hall->guests[w->guest].player; Player *p = n ? &a->hall->world->players[n - 1u] : NULL; if (p) { p->helper = 1; a->hall->world->helpers = 1; } if (p && !p->hero.lamplings && p->hero.level > 1u && i % 3u != 0) { p->hero.lampling = 2u + (i * 7u) % (LAMPLING_COUNT - 1u); p->hero.lamplings = 1u << (p->hero.lampling - 1u); } }      /* seasoned travellers do not come alone */
        w->bot.shy = a->has_frame && !a->space && a->frame.level < 6u && a->frame.tide != TIDE_HIGH; w->bot.shy_x = a->px; w->bot.shy_z = a->pz;
        if ((a->hall->world->tick + i) % 2u == 0) { bot_think(&w->bot, w->link.frame); while (w->bot.queue_count) { WireAction *q = &w->bot.queue[w->bot.queue_first % 16u]; link_order(&w->link, q->type, q->a, q->b); w->bot.queue_first++; w->bot.queue_count--; } }
        wanderer_talk(a, w, i);
        { const char *words = bot_answer(&w->bot, w->link.frame); if (words) { link_say(&w->link, SAY_WHISPER, words); w->quiet = maxf(w->quiet, 3); } }
        move = w->bot.in.moves[INPUT_MOVES - 1u];
    }
    link_step(&w->link, move, w->bot.in.target);
    while ((k = link_pop(&w->link, b, sizeof b)) != 0) hall_receive(a->hall, w->guest, b, k, now);
}

/* Sends what the link wants to say; in a solo world this is also one tick of the world. */
static void net_step(App *a, double now)
{
    U8 b[MS_DATAGRAM]; U32 k, i;
    while ((k = link_pop(&a->link, b, sizeof b)) != 0)
    {
        a->bytes_out += k;
        if (a->net == NET_SOLO) hall_receive(a->hall, a->guest, b, k, now);
#if defined(PLATFORM_WEB)
        else if (a->net == NET_WEB && web_queue.open) emscripten_websocket_send_binary(a->socket, b, k);
#else
        else if (a->net == NET_UDP) (void)!send(a->socket, b, k, 0);
#endif
    }
    if (a->net != NET_SOLO) return;
    for (i = 0; i < WANDERERS; i++) if (a->wanderers[i].live) wanderer_step(a, &a->wanderers[i], i, now);
    hall_tick(a->hall, now);
    while ((k = hall_pop(a->hall, a->guest, b, sizeof b)) != 0) { a->bytes_in += k; link_receive(&a->link, b, k, now); }
}
