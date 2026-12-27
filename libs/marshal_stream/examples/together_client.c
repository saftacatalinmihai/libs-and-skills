/* together_client.c - the player's end of together_server.c, the same program for a terminal and a browser.
   In a terminal it walks in a circle, puts down a stone every second and prints what it sees:
       build/together_client [host[:port]] [seconds] */
#define MARSHAL_STREAM_IMPLEMENTATION
#define MARSHAL_CLIENT_IMPLEMENTATION
#include "marshal_client.h"
#include "together.h"
#include <math.h>
#include <time.h>

static MsClient *client;
static MsSession *session;
static void *memory;
static Input input;

static int game_open(const char *address)
{
    MsSessionConfig c;
    MsAddress server = ms_address_opaque_make(1u);      /* there is only one, so any name will do */
    ms_session_config_init(&c);
    c.role = MS_ROLE_CLIENT;
    c.schema_id = TOGETHER_SCHEMA;
    c.frame_size = sizeof(Frame);
    c.input_size = sizeof(Input);
    c.slot_count = PEOPLE_MAX;
    c.random_seed = ((MsU64)time(NULL) << 20 ^ (MsU64)(size_t)&c ^ (MsU64)clock()) | 1u;
    memory = malloc((size_t)ms_session_memory_size(&c));
    session = memory != NULL ? ms_session_init(memory, ms_session_memory_size(&c), &c) : NULL;
    if (session == NULL) return 0;
    ms_session_client_server_set(session, &server);
    client = ms_client_open(address, TOGETHER_PORT);
    return client != NULL;
}

/* The newest frame, or NULL while there is none. */
static const Frame *game_receive(double now)
{
    MsAddress server = ms_address_opaque_make(1u);
    MsU8 packet[MS_DATAGRAM];
    MsU32 length;
    while ((length = ms_client_receive(client, packet, sizeof packet)) != 0u)
        ms_session_packet_receive(session, &server, packet, length, now);
    ms_session_time_advance(session, now);
    return (const Frame *)ms_session_client_frame_latest(session);
}
static void game_send(void)
{
    MsAddress to;
    MsU8 packet[MS_DATAGRAM];
    MsU32 length;
    ms_session_client_input_queue(session, &input);
    while (ms_session_packet_pop(session, &to, packet, sizeof packet, &length))
        ms_session_send_account(session, length, ms_client_send(client, packet, length));
}

#if defined(__EMSCRIPTEN__)
EM_JS(void, page_open, (void), {
    var c = Module.canvas = document.querySelector("canvas"), m = Module.me = { x: 0.5, y: 0.5, stones: 0 };
    c.onpointermove = c.onpointerdown = function (e) { m.x = e.offsetX / c.clientWidth; m.y = e.offsetY / c.clientHeight; if (e.type === "pointerdown") m.stones++; };
});
EM_JS(double, page_x, (void), { return Module.me.x; });
EM_JS(double, page_y, (void), { return Module.me.y; });
EM_JS(int, page_stones, (void), { return Module.me.stones; });
EM_JS(void, page_begin, (const char *text), {
    var c = Module.canvas, g = c.getContext("2d");
    c.width = c.clientWidth; c.height = c.clientHeight; g.fillStyle = "#16202c"; g.fillRect(0, 0, c.width, c.height);
    document.querySelector("p").textContent = UTF8ToString(text);
});
EM_JS(void, page_dot, (double x, double y, int is_person), {
    var c = Module.canvas, g = c.getContext("2d");
    g.fillStyle = is_person ? "#ffc861" : "#5f7f9c"; g.beginPath(); g.arc(x * c.width, y * c.height, is_person ? 12 : 5, 0, 7); g.fill();
});

static void picture(void)
{
    static double next;
    double now = emscripten_get_now() * 0.001;
    const Frame *f = game_receive(now);
    char text[120];
    MsU32 i;
    if (now >= next)
    {
        next = now - next > 0.5 ? now : next + 1.0 / TOGETHER_HZ;
        input.x = (MsF32)page_x(); input.y = (MsF32)page_y(); input.stones = (MsU32)page_stones();
        game_send();
    }
    if (f == NULL) { page_begin(ms_client_state(client) == MS_CLIENT_CLOSED ? "No connection. Load the page again to try once more." : "Connecting"); return; }
    sprintf(text, "%u visits, %u stones. Click to put one down.", (unsigned)f->visits, (unsigned)f->stone_count);
    page_begin(text);
    for (i = 0u; i < STONES_MAX && i < f->stone_count; i++) page_dot((double)f->stones[i].x, (double)f->stones[i].y, 0);
    for (i = 0u; i < PEOPLE_MAX; i++) if (f->people[i].is_here) page_dot((double)f->people[i].x, (double)f->people[i].y, 1);
}
int main(void)
{
    page_open();
    if (!game_open("")) { page_begin("This browser cannot connect."); return 1; }
    emscripten_set_main_loop(picture, 0, 0);
    return 0;
}
#else
static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
int main(int argc, char **argv)
{
    MsU32 step, i, steps = (argc > 2 ? (MsU32)atoi(argv[2]) : 3600u) * TOGETHER_HZ;
    const Frame *f = NULL;
    if (!game_open(argc > 1 ? argv[1] : "127.0.0.1")) { perror("client"); return 1; }
    for (step = 1u; step <= steps; step++)
    {
        struct timespec wait;
        wait.tv_sec = 0; wait.tv_nsec = 1000000000L / (long)TOGETHER_HZ;
        input.x = (MsF32)(0.5 + 0.3 * cos(step * 0.05));
        input.y = (MsF32)(0.5 + 0.3 * sin(step * 0.05));
        input.stones = step / TOGETHER_HZ;
        game_send();
        nanosleep(&wait, NULL);
        f = game_receive(now_seconds());
        if (step % TOGETHER_HZ == 0u)
        {
            MsU32 here = 0u;
            for (i = 0u; f != NULL && i < PEOPLE_MAX; i++) here += f->people[i].is_here;
            if (f == NULL) printf("nobody answers yet\n");
            else printf("%u here, %u visits, %u stones\n", (unsigned)here, (unsigned)f->visits, (unsigned)f->stone_count);
            fflush(stdout);
        }
    }
    ms_client_close(client);
    free(memory);
    return f == NULL;
}
#endif
