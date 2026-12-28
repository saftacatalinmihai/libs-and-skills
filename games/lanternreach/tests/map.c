/* Draws the island as a picture and walks every road. build/map out.ppm */
#include "place.h"
#include <time.h>
static Island island; static Prop scratch[PROP_MAX];
int main(int argc, char **argv)
{
    static const U8 tint[ZONE_COUNT][3] = {{150,120,140},{70,130,110},{215,215,205},{95,120,110},{110,80,70}};
    U32 x, z, i, stuck = 0; FILE *f; clock_t t = clock(); Space sp = { &island, NULL }; Dig d;
    island_build(&island, scratch);
    printf("built in %.0f ms, %u props\n", (double)(clock() - t) * 1000.0 / CLOCKS_PER_SEC, island.prop_count);
    for (i = 0; i < PLACE_COUNT; i++) printf("%-22s zone %u y %.1f\n", PLACES[i].name, island_zone(PLACES[i].x, PLACES[i].z), (double)island.place_y[i]);
    for (i = 0; i < COUNT_OF(ROADS); i++)
    {   /* walk the road's straight line, steering back when blocked */
        Motion m; MoveInput in; U32 tick, goal = ROADS[i][1]; const PlaceInfo *a = &PLACES[ROADS[i][0]], *b = &PLACES[goal]; F32 last = 1e9f, side = 0; U32 since = 0;
        motion_init(&m, a->x + 5, island.place_y[ROADS[i][0]], a->z + 7); in.face = 0; in.buttons = MOVE_GO;
        space_push_out(&sp, &m.x, &m.z, BODY_RADIUS);
        for (tick = 0; tick < 30u * 240u; tick++)
        {
            F32 dd = distance(m.x, m.z, b->x, b->z);
            if (dd < b->radius) break;
            if (dd < last - 1.0f) { last = dd; since = 0; } else if (++since > 45u) { side = side > 0 ? -1.3f : 1.3f; since = 0; last = dd + 2; }
            else if (since == 0) side *= 0.9f;
            if (since == 25u) side = 0;
            in.move_yaw = angle_pack(atan2f(b->x - m.x, b->z - m.z) + side);
            motion_step(&sp, &m, in, RUN_SPEED);
        }
        if (tick >= 30u * 240u) { stuck++; printf("stuck: %s -> %s at %.0f %.0f y %.1f\n", a->name, b->name, (double)m.x, (double)m.z, (double)m.y); }
    }
    printf("%u roads blocked\n", stuck);
    for (i = 0; i < 2000u; i++)
    {   /* every room of every descent can be reached */
        static U8 seen[DIG_N][DIG_N]; static U16 queue[DIG_N * DIG_N]; U32 head = 0, tail = 0, k;
        dig_build(&d, i * 77u, i % 4u, 1u + i % 12u); memset(seen, 0, sizeof seen);
        x = d.rooms[0].x + d.rooms[0].w / 2u; z = d.rooms[0].z + d.rooms[0].h / 2u; seen[z][x] = 1; queue[tail++] = (U16)(z * DIG_N + x);
        while (head < tail) { static const S32 sx[4] = {1,0,-1,0}, sz[4] = {0,1,0,-1}; x = queue[head] % DIG_N; z = queue[head++] / DIG_N;
            for (k = 0; k < 4u; k++) { U32 nx = x + (U32)sx[k], nz = z + (U32)sz[k]; if (nx < DIG_N && nz < DIG_N && d.open[nz][nx] && !seen[nz][nx]) { seen[nz][nx] = 1; queue[tail++] = (U16)(nz * DIG_N + nx); } } }
        for (k = 0; k < d.room_count; k++) if (!seen[d.rooms[k].z + d.rooms[k].h / 2u][d.rooms[k].x + d.rooms[k].w / 2u]) { printf("seed %u room %u cut off\n", i, k); return 1; }
        if (d.room_count < 6) { printf("seed %u: %u rooms\n", i, d.room_count); return 1; }
    }
    for (z = 0; z < 20; z++) { for (x = 0; x < DIG_N; x++) putchar(d.open[z*2][x] ? (d.open[z*2][x] == 1 ? '.' : '+') : '#'); putchar('\n'); }
    if (argc > 1 && (f = fopen(argv[1], "wb")))
    {
        fprintf(f, "P6 %u %u 255\n", GRID_N, GRID_N);
        for (z = 0; z < GRID_N; z++) for (x = 0; x < GRID_N; x++)
        {
            U32 at = z * GRID_N + x, c, q; F32 h = island.height[at], shade; U8 rgb[3];
            shade = x + 1 < GRID_N && z + 1 < GRID_N ? 0.85f + 0.16f * (h - island.height[at + GRID_N + 1 < GRID_N*GRID_N ? at + GRID_N + 1 : at]) : 1;
            for (c = 0; c < 3; c++) { F32 v = 0; for (q = 0; q < ZONE_COUNT; q++) v += (F32)tint[q][c] * island.land[at][q] / 255.0f; v = mixf(v, 200, island.road[at] / 255.0f); if (h < 0) v = c == 2 ? 130 + h * 4 : 60 + h * 3; rgb[c] = (U8)clampf(v * clampf(shade, 0.4f, 1.5f), 0, 255); }
            fwrite(rgb, 1, 3, f);
        }
        fclose(f);
    }
    return stuck ? 2 : 0;
}
