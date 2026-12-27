/* crowd.c: a crowd of visitors for load tests, much cheaper than as many browsers.
 *
 *   build/crowd [options] <port>
 *     -m 1      models                     -n 100    visitors, spread over the models
 *     -v 1      views per model            -w 100    how many of the visitors move their pointer
 *     -e 0      edits per second in total  -t 10     seconds to measure
 *     -p 0      the server's process id, to report its CPU and memory
 *     -s 2      seconds to settle first
 *     -c        without compression, which browsers do have
 *     -k <id>:<key>   an existing model instead of new ones, and -l its current version if it is large
 *
 * Every visitor has a real connection and speaks the real protocol; the first one also decodes
 * every message about people, to prove that they are right. An edit moves one figure, like a
 * drag does. Its delay is measured from sending it to its arrival at each other visitor.
 * Run it against a server of your own only: it is a flood of traffic. */
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#define MARSHAL_STREAM_IMPLEMENTATION
#define MS_API static
#include "marshal_stream.h"
#include "../presence/presence.h"

#define KEPT 120u                      /* bytes of each message that are looked at */
#define WATCHERS 20u                   /* visitors that read every edit, to measure delays */
#define SAMPLES_MAX 4000000u

typedef struct Visitor {
    int fd;
    MsU32 stage;                       /* 0 connecting, 1 asked to upgrade, 2 joined, 3 ready */
    MsU32 model, number, interval;
    MsU32 head_size, kept_size;
    unsigned long long left;           /* of the current payload */
    unsigned char head[10], kept[KEPT + 1];
    double next, angle;
    Person me, told;
    char *text;                        /* watchers: the whole message */
    size_t text_size, text_capacity;
} Visitor;

static struct { char id[24], edit[32]; } models[65536];
static Visitor *visitors;
static float *samples;
static MsU32 sample_count, ready_count, lost_count, rejected_count;
static unsigned long long bytes_in, messages_in, edits_seen, packets_people;
static int port, epoll_fd, is_plain, loaded_version;
static z_stream unpack;
static char unpacked[1u << 22];
static MsU32 slowest_interval;
static unsigned char everyone_packet[1u << 21];
static MsU32 everyone_size;
static unsigned long long people_decoded, decode_errors;

static double now_seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static double random_unit(void) { return (double)rand() / ((double)RAND_MAX + 1.0); }

static int connect_from(MsU32 number, int wait)
{
    struct sockaddr_in to, from;
    int fd = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    memset(&to, 0, sizeof to);
    memset(&from, 0, sizeof from);
    to.sin_family = from.sin_family = AF_INET;
    to.sin_port = htons((unsigned short)port);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    from.sin_addr.s_addr = htonl(INADDR_LOOPBACK + 1u + number / 20000u); /* one address has too few ports */
    if (fd < 0) return -1;
    setsockopt(fd, IPPROTO_IP, IP_BIND_ADDRESS_NO_PORT, &on, sizeof on);
    if (bind(fd, (struct sockaddr *)&from, sizeof from) != 0 || connect(fd, (struct sockaddr *)&to, sizeof to) != 0) { close(fd); return -1; }
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    (void)wait;
    return fd;
}

static int frame_send(Visitor *v, unsigned opcode, const void *data, size_t size)
{
    unsigned char out[70000];
    size_t head = 6, i;
    out[0] = (unsigned char)(128u | opcode);
    if (size < 126) out[1] = (unsigned char)(128u | size);
    else { out[1] = 254; out[2] = (unsigned char)(size >> 8); out[3] = (unsigned char)size; head = 8; }
    out[head - 4] = 1; out[head - 3] = 2; out[head - 2] = 3; out[head - 1] = 4;
    for (i = 0; i < size; i++) out[head + i] = (unsigned char)(((const unsigned char *)data)[i] ^ (1u + (i & 3u)));
    return send(v->fd, out, head + size, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)(head + size);
}

static void visitor_drop(Visitor *v)
{
    if (v->fd < 0) return;
    if (v->stage == 3) ready_count--;
    lost_count++;
    close(v->fd);
    v->fd = -1;
}

/* The first visitor keeps the list of people, exactly like a browser does. */
static void people_decode(void)
{
    static Person people[PRESENCE_PEOPLE_MAX];
    static unsigned char present[PRESENCE_PEOPLE_MAX];
    MsRangeCoder coder;
    PresenceModels m;
    MsU32 slot = 0;
    if (everyone_packet[0] == PRESENCE_KEY) memset(present, 0, sizeof present);
    presence_models_init(&m);
    ms_range_decode_begin(&coder, everyone_packet + 2, everyone_size - 2);
    for (;;) {
        MsU32 gap = ms_range_u32(&coder, &m.gap, 0);
        if (coder.error || gap >= PRESENCE_PEOPLE_MAX - slot) { decode_errors++; return; }
        if (gap == 0) return;
        slot += gap;
        if (ms_range_bit(&coder, &m.gone[0], 0)) { if (!present[slot]) decode_errors++; present[slot] = 0; if (!ms_range_bit(&coder, &m.again[0], 0)) continue; }
        if (!present[slot]) person_init(&people[slot]);
        present[slot] = 1;
        person_code(&coder, &m, &people[slot], NULL);
        people_decoded++;
        if (people[slot].place[PP_X] < -100000 || people[slot].place[PP_X] > 100000 || ((people[slot].view & 0xffff0000u) != 0x77770000u && people[slot].view != 0)) decode_errors++;
    }
}

static void message_handle(Visitor *v)
{
    unsigned opcode = v->head[0] & 15u;
    double sent;
    messages_in++;
    if (opcode == 2) {
        packets_people++;
        v->interval = v->kept[1] * 10u;
        if (v->interval > slowest_interval) slowest_interval = v->interval;
        if (v == visitors) people_decode();
        return;
    }
    if (opcode == 8) { if (lost_count == 0) fprintf(stderr, "the server closed a connection: %u %.*s\n", (unsigned)v->kept[0] << 8 | v->kept[1], (int)v->kept_size - 2, (char *)v->kept + 2); visitor_drop(v); return; }
    v->kept[v->kept_size] = 0;
    if (v->text != NULL) {
        char *text = v->text;
        size_t size = v->text_size;
        if ((v->head[0] & 0x40u) != 0) {
            static const unsigned char tail[4] = { 0, 0, 255, 255 };
            if (size + 4 > v->text_capacity) return;
            memcpy(text + size, tail, 4);
            inflateReset(&unpack);
            unpack.next_in = (Bytef *)text;
            unpack.avail_in = (uInt)size + 4;
            unpack.next_out = (Bytef *)unpacked;
            unpack.avail_out = sizeof unpacked - 1;
            if (inflate(&unpack, Z_SYNC_FLUSH) != Z_OK) { decode_errors++; return; }
            text = unpacked;
            size = unpack.total_out;
        }
        text[size] = 0;
        if (strncmp(text, "{\"t\":\"txns\"", 11) == 0) {
            for (text = strstr(text, "\"id\":\"n"); text != NULL; text = strstr(text + 1, "\"id\":\"n")) {
                sent = strtod(text + 7, NULL) * 1e-6;
                edits_seen++;
                if (sample_count < SAMPLES_MAX) samples[sample_count++] = (float)((now_seconds() - sent) * 1000);
            }
            return;
        }
    }
    if ((v->head[0] & 0x40u) != 0) return;
    if (strncmp((char *)v->kept, "{\"t\":\"ready\"", 12) == 0) { v->stage = 3; ready_count++; }
    else if (strncmp((char *)v->kept, "{\"t\":\"welcome\"", 14) == 0 && strstr((char *)v->kept, "\"load\":true") != NULL) {
        /* A large model: say that it was loaded, without doing it. */
        char text[64];
        int length = snprintf(text, sizeof text, "{\"t\":\"loaded\",\"version\":%d}", loaded_version);
        frame_send(v, 1, text, (size_t)length);
    }
    else if (strncmp((char *)v->kept, "{\"t\":\"rej", 9) == 0) rejected_count++;
}

static void visitor_read(Visitor *v)
{
    static unsigned char data[262144];
    ssize_t got = recv(v->fd, data, sizeof data, MSG_DONTWAIT);
    size_t at = 0, size;
    if (got < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (got <= 0) { visitor_drop(v); return; }
    size = (size_t)got;
    bytes_in += size;
    if (v->stage == 1) {
        char join[160];
        int length;
        unsigned char *end = memmem(data, size, "\r\n\r\n", 4);
        if (end == NULL) { visitor_drop(v); return; }
        at = (size_t)(end - data) + 4;
        length = snprintf(join, sizeof join, "{\"t\":\"join\",\"key\":\"%s\",\"since\":-1,\"name\":\"Visitor %u\",\"color\":\"#336699\"}", models[v->model].edit, v->number);
        frame_send(v, 1, join, (size_t)length);
        v->stage = 2;
    }
    while (at < size && v->fd >= 0) {
        if (v->left == 0) {
            MsU32 need = v->head_size < 2 ? 2 : (v->head[1] & 127) == 126 ? 4 : (v->head[1] & 127) == 127 ? 10 : 2, i;
            if (v->head_size < need) { v->head[v->head_size++] = data[at++]; if (v->head_size != 2 && v->head_size < need) continue; need = (v->head[1] & 127) == 126 ? 4 : (v->head[1] & 127) == 127 ? 10 : 2; }
            if (v->head_size < need) continue;
            v->left = v->head[1] & 127;
            if (need > 2) for (v->left = 0, i = 2; i < need; i++) v->left = v->left << 8 | v->head[i];
            v->kept_size = 0;
            v->text_size = 0;
            if (v == visitors) everyone_size = 0;
            if (v->left == 0) { v->head_size = 0; }
        }
        if (v->left != 0) {
            size_t part = size - at < v->left ? size - at : (size_t)v->left, keep = part < KEPT - v->kept_size ? part : KEPT - v->kept_size;
            memcpy(v->kept + v->kept_size, data + at, keep);
            v->kept_size += (MsU32)keep;
            if (v->text != NULL) {
                while (v->text_size + part + 5 > v->text_capacity) { v->text_capacity *= 2; v->text = (char *)realloc(v->text, v->text_capacity); if (v->text == NULL) abort(); }
                memcpy(v->text + v->text_size, data + at, part);
                v->text_size += part;
            }
            if (v == visitors && everyone_size + part <= sizeof everyone_packet) { memcpy(everyone_packet + everyone_size, data + at, part); everyone_size += (MsU32)part; }
            at += part;
            v->left -= part;
            if (v->left == 0) { v->head_size = 0; message_handle(v); }
        }
    }
}

static void visitor_move(Visitor *v, int first)
{
    unsigned char packet[PRESENCE_UPDATE_MAX];
    MsRangeCoder coder;
    PresenceModels m;
    /* A hand does not move at a constant speed or in a straight line. */
    v->angle += (random_unit() - 0.5) * 1.5;
    if (!first) { double speed = random_unit() * 60; v->me.place[PP_X] += (MsS32)(cos(v->angle) * speed); v->me.place[PP_Y] += (MsS32)(sin(v->angle) * speed); }
    if (abs(v->me.place[PP_X]) > 3000) v->me.place[PP_X] = 0;
    if (abs(v->me.place[PP_Y]) > 3000) v->me.place[PP_Y] = 0;
    packet[0] = PRESENCE_UPDATE;
    presence_models_init(&m);
    ms_range_encode_begin(&coder, packet + 1, sizeof packet - 1);
    ms_range_bit(&coder, &m.gone[0], 0);
    person_code(&coder, &m, &v->told, &v->me);
    frame_send(v, 2, packet, 1 + ms_range_encode_end(&coder));
}

static void server_usage(int pid, double *cpu, double *megabytes)
{
    char path[64], line[1024], *at;
    unsigned long user = 0, kernel = 0;
    FILE *file;
    *cpu = *megabytes = 0;
    if (pid == 0) return;
    snprintf(path, sizeof path, "/proc/%d/stat", pid);
    file = fopen(path, "r");
    if (file == NULL) return;
    if (fgets(line, sizeof line, file) != NULL && (at = strrchr(line, ')')) != NULL) sscanf(at + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &user, &kernel);
    fclose(file);
    *cpu = (double)(user + kernel) / (double)sysconf(_SC_CLK_TCK);
    snprintf(path, sizeof path, "/proc/%d/status", pid);
    file = fopen(path, "r");
    while (file != NULL && fgets(line, sizeof line, file) != NULL) if (strncmp(line, "VmRSS:", 6) == 0) *megabytes = strtod(line + 6, NULL) / 1024;
    if (file != NULL) fclose(file);
}

static double kernel_megabytes(void) /* socket buffers in use */
{
    char line[256];
    double pages = 0;
    FILE *file = fopen("/proc/net/sockstat", "r");
    while (file != NULL && fgets(line, sizeof line, file) != NULL) { const char *at = strstr(line, " mem "); if (strncmp(line, "TCP:", 4) == 0 && at != NULL) pages = strtod(at + 5, NULL); }
    if (file != NULL) fclose(file);
    return pages * 4096 / 1e6;
}

static int float_compare(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

static void model_make(MsU32 at)
{
    char text[4096];
    ssize_t got = 0, part;
    int fd = connect_from(0, 1), size = snprintf(text, sizeof text, "POST /api/models HTTP/1.1\r\nx-forwarded-for: load-%d-%u\r\nconnection: close\r\ncontent-length: 0\r\n\r\n", (int)getpid(), at / 20);
    const char *id, *edit;
    if (fd < 0 || send(fd, text, (size_t)size, 0) != size) { fprintf(stderr, "no server on port %d\n", port); exit(1); }
    while ((part = recv(fd, text + got, sizeof text - 1 - (size_t)got, 0)) > 0) got += part;
    text[got] = 0;
    close(fd);
    id = strstr(text, "\"id\":\"");
    edit = strstr(text, "\"edit\":\"");
    if (id == NULL || edit == NULL) { fprintf(stderr, "no new model: %.300s\n(is TRUST_PROXY=1 set?)\n", text); exit(1); }
    memcpy(models[at].id, id + 6, 16);
    memcpy(models[at].edit, edit + 8, 24);
}

int main(int count, char **arguments)
{
    MsU32 model_count = 1, total = 100, views = 1, movers = 100, i, base_samples;
    double settle = 2, edits = 0, seconds = 10, start, end, next_edit = 0, cpu0 = 0, cpu1 = 0, memory = 0, elapsed;
    unsigned long long bytes0 = 0, messages0 = 0, seen0 = 0, sent_edits = 0, people0 = 0;
    int pid = 0, option, is_measuring = 0;
    struct rlimit files;
    static struct epoll_event events[4096];
    static unsigned long long edit_number;
    while ((option = getopt(count, arguments, "cl:s:m:n:v:w:e:t:p:k:")) != -1) switch (option) {
    case 'm': model_count = (MsU32)atoi(optarg); break;
    case 'n': total = (MsU32)atoi(optarg); break;
    case 'v': views = (MsU32)atoi(optarg); break;
    case 'w': movers = (MsU32)atoi(optarg); break;
    case 'e': edits = atof(optarg); break;
    case 's': settle = atof(optarg); break;
    case 'c': is_plain = 1; break;
    case 'l': loaded_version = atoi(optarg); break;
    case 't': seconds = atof(optarg); break;
    case 'p': pid = atoi(optarg); break;
    case 'k': if (strlen(optarg) != 41) return 2; memcpy(models[0].id, optarg, 16); memcpy(models[0].edit, optarg + 17, 24); break;
    default: return 2;
    }
    if (optind >= count || model_count > 65536 || total == 0) { fprintf(stderr, "usage: see the top of tests/crowd.c\n"); return 2; }
    port = atoi(arguments[optind]);
    if (getrlimit(RLIMIT_NOFILE, &files) == 0) { files.rlim_cur = files.rlim_max; setrlimit(RLIMIT_NOFILE, &files); }
    visitors = (Visitor *)calloc(total, sizeof *visitors);
    samples = (float *)malloc(SAMPLES_MAX * sizeof *samples);
    epoll_fd = epoll_create1(0);
    if (visitors == NULL || samples == NULL || inflateInit2(&unpack, -15) != Z_OK) return 1;
    for (i = 0; i < model_count; i++) if (models[i].id[0] == 0) model_make(i);

    start = now_seconds();
    for (i = 0; i < total; i++) {
        Visitor *v = &visitors[i];
        struct epoll_event event;
        char text[400];
        int size;
        v->model = i % model_count;
        v->number = i;
        v->interval = PRESENCE_INTERVAL_MIN;
        v->fd = connect_from(i, 0);
        if (v->fd < 0) { fprintf(stderr, "only %u connections: %s\n", i, strerror(errno)); return 1; }
        size = snprintf(text, sizeof text, "GET /api/models/%s/socket HTTP/1.1\r\nhost: x\r\nupgrade: websocket\r\nconnection: Upgrade\r\nsec-websocket-version: 13\r\nsec-websocket-key: dGhlIHNhbXBsZSBub25jZQ==\r\n%s\r\n", models[v->model].id, is_plain ? "" : "sec-websocket-extensions: permessage-deflate\r\n");
        if (i < WATCHERS) { v->text_capacity = 1u << 16; v->text = (char *)malloc(v->text_capacity); }
        if (send(v->fd, text, (size_t)size, MSG_NOSIGNAL) != size) return 1;
        v->stage = 1;
        person_init(&v->me);
        person_init(&v->told);
        v->me.view = 0x77770000u + (i / model_count) % views;
        v->me.flags = 1;
        v->me.place[PP_X] = (MsS32)(random_unit() * 3000);
        v->me.place[PP_Y] = (MsS32)(random_unit() * 2000);
        v->angle = random_unit() * 6.28;
        event.events = EPOLLIN;
        event.data.ptr = v;
        epoll_ctl(epoll_fd, EPOLL_CTL_ADD, v->fd, &event);
        if (i % 200 == 199) { int ready = epoll_wait(epoll_fd, events, 4096, 0), k; for (k = 0; k < ready; k++) { Visitor *r = events[k].data.ptr; if (r->fd >= 0) visitor_read(r); } }
    }
    end = 0;
    base_samples = 0;
    for (;;) {
        int ready = epoll_wait(epoll_fd, events, 4096, 1), k;
        double now = now_seconds();
        for (k = 0; k < ready; k++) { Visitor *v = events[k].data.ptr; if (v->fd >= 0) visitor_read(v); }
        if (!is_measuring && end == 0 && (ready_count + lost_count >= total || now - start > 60)) {
            printf("%u visitors in %u models, joined in %.1f s, %u lost\n", ready_count, model_count, now - start, lost_count);
            for (i = 0; i < total; i++) if (visitors[i].fd >= 0) { visitor_move(&visitors[i], 1); visitors[i].next = now + random_unit() * 0.05; }
            for (i = 0; i < model_count && edits > 0; i++) if (visitors[i].fd >= 0) {
                static const char first[] = "{\"t\":\"txn\",\"id\":\"start\",\"ops\":[[\"add\",\"view\",\"v\",{\"name\":\"Main\"}],[\"add\",\"node\",\"n\",{\"view\":\"v\",\"kind\":\"note\",\"x\":0,\"y\":0,\"w\":120,\"h\":60}]]}";
                frame_send(&visitors[i], 1, first, sizeof first - 1);
            }
            end = now + settle + total / 5000.0; /* let it settle first */
            next_edit = now + 0.5;
        }
        if (end == 0) continue;
        for (i = 0; i < movers && i < total; i++) if (visitors[i].fd >= 0 && visitors[i].next <= now) { visitor_move(&visitors[i], 0); visitors[i].next += visitors[i].interval / 1000.0; if (visitors[i].next < now) visitors[i].next = now + visitors[i].interval / 1000.0; }
        while (edits > 0 && next_edit <= now) {
            char text[200];
            Visitor *v = &visitors[(edit_number * 7919u) % total];
            int size = snprintf(text, sizeof text, "{\"t\":\"txn\",\"id\":\"n%.0f-%llu\",\"label\":\"Move\",\"ops\":[[\"set\",\"node\",\"n\",{\"x\":%llu,\"y\":%.0f}]]}", now_seconds() * 1e6, edit_number, edit_number % 1000000u, floor(random_unit() * 1000));
            if (v->fd >= 0) { frame_send(v, 1, text, (size_t)size); sent_edits += (unsigned long long)is_measuring; }
            edit_number++;
            next_edit += 1 / edits;
        }
        if (now < end) continue;
        if (!is_measuring) {
            is_measuring = 1;
            start = now;
            end = now + seconds;
            bytes0 = bytes_in; messages0 = messages_in; seen0 = edits_seen; people0 = packets_people;
            base_samples = sample_count;
            slowest_interval = 0;
            server_usage(pid, &cpu0, &memory);
            continue;
        }
        server_usage(pid, &cpu1, &memory);
        elapsed = now - start;
        break;
    }
    qsort(samples + base_samples, sample_count - base_samples, sizeof *samples, float_compare);
    printf("server: %.1f%% of a core, %.0f MB, socket buffers %.0f MB (both ends)\n", (cpu1 - cpu0) / elapsed * 100, memory, kernel_megabytes());
    /* TCP, IP and TLS add about 70 bytes to each message that travels alone. */
    printf("on the wire: about %.1f MB/s; ", ((double)(bytes_in - bytes0) + 70.0 * (double)(messages_in - messages0)) / elapsed / 1e6);
    printf("messages: %.2f MB/s, %.0f messages/s, %.0f of them about people; largest interval %u ms\n", (double)(bytes_in - bytes0) / elapsed / 1e6, (double)(messages_in - messages0) / elapsed, (double)(packets_people - people0) / elapsed, slowest_interval);
    if (edits > 0) {
        MsU32 n = sample_count - base_samples;
        printf("edits: %.0f/s sent, %.0f/s arrived at each visitor, %u refused", (double)sent_edits / elapsed, (double)((edits_seen - seen0)) / elapsed / (total < WATCHERS ? total : WATCHERS), rejected_count);
        if (n != 0) printf("; delay median %.1f ms, 99%% under %.1f ms, worst %.1f ms", (double)samples[base_samples + n / 2], (double)samples[base_samples + n / 100 * 99], (double)samples[sample_count - 1]);
        printf("\n");
    }
    printf("still connected: %u, lost %u; people decoded %llu, mistakes %llu\n", ready_count, lost_count, people_decoded, decode_errors);
    return decode_errors != 0;
}
