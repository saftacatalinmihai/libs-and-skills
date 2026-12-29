/* together_server.c - a whole game server: one port, any mix of browsers and desktops, and a save file.

   make together && build/together_server            then build/together_client 127.0.0.1
   make together-web                                 then http://localhost:7788 in a few browsers

   Everybody moves a dot and puts down stones. The stones are still there after a restart. */
#define MARSHAL_STREAM_IMPLEMENTATION
#define MARSHAL_SERVER_IMPLEMENTATION
#define MARSHAL_SAVE_IMPLEMENTATION
#include "marshal_save.h"
#include "marshal_server.h"
#include "together.h"
#include <signal.h>
#include <time.h>

typedef struct { uint32 visits, stone_count; } Totals;
static const MsMarshalField TOTALS[] = { MS_SAVE_FIELD(Totals, visits, MARSHAL_TYPE_UINT32, 1), MS_SAVE_FIELD(Totals, stone_count, MARSHAL_TYPE_UINT32, 1) };
static const MsMarshalField STONE[]  = { MS_SAVE_FIELD(Stone, x, MARSHAL_TYPE_REAL32, 1), MS_SAVE_FIELD(Stone, y, MARSHAL_TYPE_REAL32, 1) };

static Frame frame;
static Totals totals;
static MsU32 stones_seen[PEOPLE_MAX], visitor[PEOPLE_MAX];
static volatile sig_atomic_t quitting;

static void on_signal(int number) { (void)number; quitting = 1; }
static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static void tables_make(MsSaveTable t[2])
{
    ms_save_table_init(&t[0], "totals", TOTALS, 2u, &totals, sizeof totals, 1u);
    ms_save_table_init(&t[1], "stones", STONE, 2u, frame.stones, sizeof frame.stones[0], STONES_MAX);
}
static void save(const char *path)
{
    MsSaveTable t[2];
    totals.visits = frame.visits;
    totals.stone_count = frame.stone_count;
    tables_make(t);
    if (!ms_save_write(path, "Together", t, 2u)) perror(path);
}

static MsF32 clamp01(MsF32 v) { return v >= 0.0f ? (v <= 1.0f ? v : 1.0f) : 0.0f; }      /* also for not-a-number */

static void simulate(const MsSession *session)
{
    MsU32 slot;
    for (slot = 1u; slot < PEOPLE_MAX; slot++)
    {
        Input in;
        MsU32 who = ms_session_host_input_get(session, slot, &in);      /* 0: nobody, otherwise the visit */
        frame.people[slot].is_here = who != 0u;
        if (who == 0u) { visitor[slot] = 0u; continue; }
        if (visitor[slot] != who) { visitor[slot] = who; stones_seen[slot] = in.stones; frame.visits++; }
        frame.people[slot].x = clamp01(in.x);
        frame.people[slot].y = clamp01(in.y);
        if (in.stones != stones_seen[slot])
        {
            Stone *s = &frame.stones[frame.stone_count++ % STONES_MAX];
            stones_seen[slot] = in.stones;
            s->x = frame.people[slot].x;
            s->y = frame.people[slot].y;
        }
    }
    frame.tick++;
}

int main(int argc, char **argv)
{
    const char *web = argc > 1 ? argv[1] : NULL, *save_path = argc > 2 ? argv[2] : "together.marshal";
    MsSessionConfig session_config;
    MsServerConfig config;
    MsServer *server;
    MsSession *session;
    MsSaveTable tables[2];
    MsSaveResult loaded;
    double due, save_due;
    void *memory;
    FILE *random;

    tables_make(tables);
    loaded = ms_save_read(save_path, tables, 2u);
    if (loaded == MS_SAVE_UNREADABLE) { fprintf(stderr, "%s and the save before it are damaged; move them away to start anew\n", save_path); return 1; }
    if (loaded == MS_SAVE_RECOVERED) fprintf(stderr, "%s was missing or damaged; recovered from a fallback save\n", save_path);
    frame.visits = totals.visits;
    frame.stone_count = totals.stone_count;

    ms_session_config_init(&session_config);
    session_config.role = MS_ROLE_HOST;
    /* Absolute positions and cumulative clicks stay valid until the visit ends.
       Zeroing a silent player's counter would place a stone on timeout and another on return. */
    session_config.input_timeout_seconds = session_config.peer_timeout_seconds;
    session_config.schema_id = TOGETHER_SCHEMA;
    session_config.frame_size = sizeof(Frame);
    session_config.input_size = sizeof(Input);
    session_config.slot_count = PEOPLE_MAX;
    random = fopen("/dev/urandom", "rb");
    if (random == NULL || fread(&session_config.random_seed, 8u, 1u, random) != 1u) { perror("/dev/urandom"); return 1; }
    fclose(random);
    session_config.random_seed |= 1u;
    memory = malloc((size_t)ms_session_memory_size(&session_config));
    session = memory != NULL ? ms_session_init(memory, ms_session_memory_size(&session_config), &session_config) : NULL;
    if (session == NULL) { fprintf(stderr, "no memory\n"); return 1; }

    ms_server_config_init(&config);
    config.port = TOGETHER_PORT;
    config.schema_id = TOGETHER_SCHEMA;
    config.guest_limit = PEOPLE_MAX - 1u;
    config.web_dir = web;
    server = ms_server_open(&config);
    if (server == NULL) { perror("server"); return 1; }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    printf("http://localhost:%u  %u stones so far\n", (unsigned)ms_server_port(server), (unsigned)frame.stone_count);
    fflush(stdout);

    due = now_seconds();
    save_due = due + 30.0;
    while (!quitting)
    {
        MsServerEvent e;
        MsAddress to;
        MsU8 packet[MS_DATAGRAM];
        MsU32 length;
        double now;
        ms_server_wait(server, due - now_seconds());
        now = now_seconds();
        while (ms_server_next(server, now, &e))
        {   /* the session finds out by itself who comes and goes, so opening and closing need nothing here */
            if (e.kind == MS_SERVER_PACKET) ms_session_packet_receive(session, &e.address, e.bytes, e.length, now);
            else if (e.kind == MS_SERVER_REQUEST && strcmp(e.path, "/health") == 0)
            {
                char text[100];
                sprintf(text, "{\"guests\":%u,\"tick\":%u}\n", (unsigned)ms_server_stats_get(server).guests, (unsigned)frame.tick);
                ms_server_reply(server, "200 OK", "application/json", text, (MsU32)strlen(text));
            }
        }
        if (now < due) continue;
        due = now - due > 0.5 ? now : due + 1.0 / TOGETHER_HZ;
        ms_session_time_advance(session, now);
        simulate(session);
        ms_session_host_publish(session, &frame);
        while (ms_session_packet_pop(session, &to, packet, sizeof packet, &length))
            ms_session_send_account(session, length, ms_server_send_to(server, &to, packet, length));
        if (now >= save_due) { save_due = now + 30.0; save(save_path); }
    }
    ms_server_close(server);
    save(save_path);
    printf("saved %u stones\n", (unsigned)frame.stone_count);
    free(memory);
    return 0;
}
