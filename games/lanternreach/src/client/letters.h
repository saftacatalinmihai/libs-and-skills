/* letters.h - a keeper's letter in the bag: what it says, where its circle lies, and the glint on the ground
   once one is close. The letter itself tells (letter_spot in place.h), so nothing extra comes from the server. */
static void letter_follow(App *a)
{
    const WireFrame *f = &a->frame; U32 i;
    for (i = 0; i < BAG_MAX && f->bag[i].kind != ITEM_LETTER; i++) { }
    if (i == BAG_MAX) { a->letter_slot = 0; return; }
    if (!a->letter_slot || memcmp(&a->letter, &f->bag[i], sizeof a->letter)) { a->letter = f->bag[i]; letter_spot(a->island, a->letter, &a->letter_x, &a->letter_z, &a->circle_x, &a->circle_z); }
    a->letter_slot = i + 1u;
}
static F32 letter_far(const App *a) { return a->letter_slot && !a->space ? distance(a->px, a->pz, a->letter_x, a->letter_z) : 1e9f; }
static int letter_here(const App *a) { return letter_far(a) < LETTER_REACH - 0.5f && !(a->frame.self_state & (ES_FIGHT | ES_DEAD)); }
/* "120 paces north-east of Mothwood": from the nearest place with a name, to the middle of the circle. */
static const char *letter_text(const Island *is, Item it)
{
    static const char *const WAY[8] = { "south", "south-east", "east", "north-east", "north", "north-west", "west", "south-west" };
    F32 x, z, cx, cz, best = 1e9f, way; U32 i, near = 0; const char *name;
    letter_spot(is, it, &x, &z, &cx, &cz);
    for (i = 0; i < PLACE_COUNT; i++) { F32 d = distance(cx, cz, PLACES[i].x, PLACES[i].z); if (d < best) { best = d; near = i; } }
    way = atan2f(cx - PLACES[near].x, cz - PLACES[near].z); if (way < 0) way += TAU_F;
    name = PLACES[near].name; if (!strncmp(name, "The ", 4)) return TextFormat("%u paces %s of the %s", (U32)(best / 10 + 0.5f) * 10u, WAY[(U32)(way / TAU_F * 8 + 0.5f) % 8u], name + 4);
    return TextFormat("%u paces %s of %s", (U32)(best / 10 + 0.5f) * 10u, WAY[(U32)(way / TAU_F * 8 + 0.5f) % 8u], name);
}
static const char *letter_feel(F32 d) { return d < LETTER_REACH ? "Here. The seal runs like honey" : d < 16 ? "The seal is melting" : d < 34 ? "The seal is soft and warm" : d < 70 ? "The seal is getting warm" : NULL; }
static void letter_glint(App *a, F32 dt)
{
    Fx *f = &a->fx; F32 d = letter_far(a), y, k; Tint c = tint(255, 226, 140); Particle *p; if (d > 26) return;
    y = app_ground(a, a->letter_x, a->letter_z); k = clampf((26 - d) / 10, 0, 1);
    fx_sprite(f, a->letter_x, y + 0.25f, a->letter_z, 1.1f, c, k * (0.35f + 0.2f * sinf(a->time * 3)), SPRITE_DOT, 0.3f, 0);
    if (rng01(&f->rng) < dt * 7 * k) { p = fx_particle(f, a->letter_x + fx_rand(f, -0.7f, 0.7f), y + 0.15f, a->letter_z + fx_rand(f, -0.7f, 0.7f), c, SPRITE_STAR, 0.26f, 1.3f); p->vy = fx_rand(f, 0.5f, 1.3f); }
    if (d < LETTER_REACH) fx_mark(f, a->letter_x, y, a->letter_z, 1.0f, 1.3f, dt * 1.5f, c, 1);
}
