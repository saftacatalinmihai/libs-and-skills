/* crowd.c: live cursors for everyone in a view. The format is in presence/presence.h.
 *
 * The people who have the same view open form a Group. When some of them move, the group gets
 * one message with only what changed, encoded once. The cost of a message is its size times
 * the number of readers, so for a crowd the groups send less often, and at the end only some of
 * the people in each message. All cursors together stay within a budget of bytes per second,
 * and edits always find room on the wire. */

#define CROWD_BACKLOG_MAX 65536u   /* unsent bytes; a client this far behind skips messages and then gets a KEY */
#define CROWD_OVERHEAD    70u      /* bytes around each message: frame, TCP, IP, TLS */
#define CROWD_INTERVAL_MAX 1000u   /* slower than this is not live any more: then people take turns */

struct Group {
    Group *next;
    U32 view;
    U16 *members, *gone;             /* slots, in order; who left since the last message */
    U32 member_count, member_capacity, gone_count, gone_capacity;
    U32 interval;                    /* milliseconds between messages */
    U32 most, turn;                  /* people in one message, and the slot that is next */
    F64 person_size;                 /* bytes, on average */
    U8 changed;
    S64 sent_at;
    F64 demand;                      /* bytes per second this group would send at full rate */
};

static struct {
    F64 budget;                      /* bytes per second for all groups */
    F64 demand;                      /* the sum over all groups */
    S64 due;                         /* when crowd or announcement work is next due */
} crowd;

#define TIME_NEVER ((S64)0x7fffffffffffffffll)

internal void crowd_due(S64 at) { if (at < crowd.due) crowd.due = at; }

/* Inserts a slot into an ordered list. Returns 0 if it was there. */
internal int slot_list_insert(U16 **items, U32 *count, U32 *capacity, U32 slot)
{
    U32 low = 0, high = *count;
    while (low < high) { U32 middle = (low + high) / 2; if ((*items)[middle] < slot) low = middle + 1; else high = middle; }
    if (low < *count && (*items)[low] == slot) return 0;
    if (*count == *capacity) {
        *capacity = *capacity == 0 ? 8u : *capacity * 2u;
        *items = (U16 *)realloc(*items, *capacity * sizeof **items);
        if (*items == NULL) abort();
    }
    memmove(*items + low + 1, *items + low, (*count - low) * sizeof **items);
    (*items)[low] = (U16)slot;
    *count += 1;
    return 1;
}

internal void slot_list_remove(U16 *items, U32 *count, U32 slot)
{
    U32 low = 0, high = *count;
    while (low < high) { U32 middle = (low + high) / 2; if (items[middle] < slot) low = middle + 1; else high = middle; }
    if (low == *count || items[low] != slot) return;
    memmove(items + low, items + low + 1, (*count - low - 1) * sizeof *items);
    *count -= 1;
}

internal void group_change(Group *group)
{
    group->changed = 1;
    crowd_due(group->sent_at + group->interval);
}

internal void group_leave(Group **groups, Conn *conn)
{
    Group *group = conn->group, **link = groups;
    if (group == NULL) return;
    conn->group = NULL;
    slot_list_remove(group->members, &group->member_count, conn->slot);
    if (group->member_count != 0) {
        slot_list_insert(&group->gone, &group->gone_count, &group->gone_capacity, conn->slot);
        group_change(group);
        return;
    }
    while (*link != group) link = &(*link)->next;
    *link = group->next;
    crowd.demand -= group->demand;
    free(group->members);
    free(group->gone);
    free(group);
}

internal void group_enter(Group **groups, Conn *conn, U32 view)
{
    Group *group = *groups;
    while (group != NULL && group->view != view) group = group->next;
    if (group == NULL) {
        group = (Group *)memory_allocate(sizeof *group);
        group->next = *groups;
        group->view = view;
        group->members = group->gone = NULL;
        group->member_count = group->member_capacity = group->gone_count = group->gone_capacity = 0;
        group->interval = PRESENCE_INTERVAL_MIN;
        group->most = PRESENCE_PEOPLE_MAX;
        group->turn = 0;
        group->person_size = 6;
        group->changed = 0;
        group->sent_at = net.now - PRESENCE_INTERVAL_MIN;
        group->demand = 0;
        *groups = group;
    }
    slot_list_insert(&group->members, &group->member_count, &group->member_capacity, conn->slot);
    conn->group = group;
    person_init(&conn->sent);
    conn->changed = 1;
    conn->needs_key = 1;
    group_change(group);
}

/* Reads one update from a browser. Returns 0 if it is not one. `follow` gets the slot it follows. */
internal int crowd_update_read(Conn *conn, Slice packet, U32 *follow)
{
    MsRangeCoder coder;
    PresenceModels models;
    Person person = conn->told;
    *follow = conn->follow;
    /* The coder leaves out zeros at the end, so an update can be as short as its first byte. */
    if (packet.size < 1 || packet.size > PRESENCE_UPDATE_MAX || packet.str[0] != PRESENCE_UPDATE) return 0;
    presence_models_init(&models);
    ms_range_decode_begin(&coder, packet.str + 1, (MsU32)packet.size - 1u);
    if (ms_range_bit(&coder, &models.gone[0], 0u) != 0u) *follow = ms_range_raw(&coder, 0u, 16u);
    person_code(&coder, &models, &person, NULL);
    if (coder.error || *follow >= PRESENCE_PEOPLE_MAX) return 0;
    conn->told = person;
    return 1;
}

typedef struct CrowdWriter { MsRangeCoder coder; PresenceModels models; U32 slot; U32 count; } CrowdWriter;

internal void crowd_write_begin(CrowdWriter *writer, U8 *packet, U32 capacity, U32 kind, U32 interval)
{
    packet[0] = (U8)kind;
    packet[1] = (U8)(interval / 10u);
    presence_models_init(&writer->models);
    ms_range_encode_begin(&writer->coder, packet + 2, capacity - 2u);
    writer->slot = 0;
    writer->count = 0;
}

internal void crowd_write_slot(CrowdWriter *writer, U32 slot, int is_gone, int is_there)
{
    ms_range_u32(&writer->coder, &writer->models.gap, slot - writer->slot);
    writer->slot = slot;
    writer->count += 1;
    if (ms_range_bit(&writer->coder, &writer->models.gone[0], (MsU32)is_gone) != 0u) ms_range_bit(&writer->coder, &writer->models.again[0], (MsU32)is_there);
}

internal U32 crowd_write_end(CrowdWriter *writer)
{
    ms_range_u32(&writer->coder, &writer->models.gap, 0u);
    return 2u + ms_range_encode_end(&writer->coder);
}

/* Sends what changed in a group since the last time. `people` finds a connection by its slot. */
internal void group_share(Group *group, Conn **people, Arena *arena)
{
    CrowdWriter writer;
    U32 capacity = (group->member_count + group->gone_count) * PRESENCE_PERSON_MAX + 64u, size, member = 0, gone = 0, only = 0, taken = 0, waiting = 0, rounds;
    U8 *packet = (U8 *)arena_push(arena, capacity);
    Blob *step = NULL, *key = NULL;
    F64 cost = 0;
    int is_behind = 0;
    group->changed = 0;
    group->sent_at = net.now;
    /* Choose who is in this message: everyone who changed, or the next ones in turn. */
    for (member = 0; member < group->member_count; member += 1) waiting += people[group->members[member]]->changed != 0;
    for (rounds = 0; rounds < 2 && taken < group->most; rounds += 1) for (member = 0; member < group->member_count; member += 1) {
        Conn *conn = people[group->members[member]];
        if ((conn->slot < group->turn) != (rounds == 1) || !conn->changed) continue;
        if (taken == group->most) { group->turn = conn->slot; group->changed = 1; break; }
        conn->changed = 2;
        taken += 1;
    }
    member = 0;
    crowd_write_begin(&writer, packet, capacity, PRESENCE_STEP, group->interval);
    while (member < group->member_count || gone < group->gone_count) {
        U32 there = member < group->member_count ? group->members[member] : 0xFFFFFFFFu, left = gone < group->gone_count ? group->gone[gone] : 0xFFFFFFFFu;
        U32 slot = there < left ? there : left;
        Conn *conn = there == slot ? people[slot] : NULL;
        gone += left == slot;
        member += there == slot;
        if (conn != NULL && (conn->changed == 2 || (conn->changed && left == slot))) {
            Person next = conn->told;
            conn->changed = 0;
            /* Where a screen is matters only to people who follow it. */
            if (conn->followers == 0) memcpy(next.place + PP_CAMERA_X, conn->sent.place + PP_CAMERA_X, (PP_COUNT - PP_CAMERA_X) * sizeof next.place[0]);
            if (left == slot || !person_equal(&next, &conn->sent)) {
                crowd_write_slot(&writer, slot, left == slot, 1);
                person_code(&writer.coder, &writer.models, &conn->sent, &next);
                only = slot;
            }
        } else if (conn == NULL) { crowd_write_slot(&writer, slot, 1, 0); only = 0; }
    }
    if (group->gone_count != 0 || writer.count != 1) only = 0;
    group->gone_count = 0;
    size = crowd_write_end(&writer);
    if (writer.count >= 20) group->person_size = (group->person_size * 3 + (F64)size / writer.count) / 4;
    if (writer.count != 0 && (group->member_count > 1 || only == 0)) step = frame_make(WS_BINARY, slice_make(packet, size));
    for (member = 0; member < group->member_count; member += 1) {
        Conn *conn = people[group->members[member]];
        if (conn->out_bytes > CROWD_BACKLOG_MAX) { conn->needs_key = 1; is_behind = 1; continue; }
        if (conn->needs_key) {
            if (key == NULL) {
                U32 i;
                crowd_write_begin(&writer, packet, capacity, PRESENCE_KEY, group->interval);
                for (i = 0; i < group->member_count; i += 1) {
                    Person blank;
                    person_init(&blank);
                    crowd_write_slot(&writer, group->members[i], 0, 1);
                    person_code(&writer.coder, &writer.models, &blank, &people[group->members[i]]->sent);
                }
                size = crowd_write_end(&writer);
                key = frame_make(WS_BINARY, slice_make(packet, size));
            }
            conn->needs_key = 0;
            conn_send(conn, key);
            cost += key->size + CROWD_OVERHEAD;
        } else if (step != NULL && conn->slot != only) {
            conn_send(conn, step);
            cost += step->size + CROWD_OVERHEAD;
        }
    }
    if (step != NULL) blob_release(step);
    if (key != NULL) blob_release(key);
    if (waiting > taken && taken != 0) cost = cost * waiting / taken; /* what it takes to send everyone */
    /* Half old, half new: one busy moment does not slow everybody down. */
    cost = (group->demand + cost * (1000.0 / PRESENCE_INTERVAL_MIN)) / 2;
    crowd.demand += cost - group->demand;
    group->demand = cost;
    cost = crowd.demand / crowd.budget;
    group->most = PRESENCE_PEOPLE_MAX;
    if (cost * PRESENCE_INTERVAL_MIN > CROWD_INTERVAL_MAX) {
        /* This group's part of the budget, for one interval, for one reader. */
        F64 bytes = crowd.budget * (group->demand / crowd.demand) * (CROWD_INTERVAL_MAX / 1000.0) / group->member_count - CROWD_OVERHEAD;
        group->most = bytes < 20 * group->person_size ? 20u : (U32)(bytes / group->person_size);
    }
    group->interval = cost <= 1 ? PRESENCE_INTERVAL_MIN : cost * PRESENCE_INTERVAL_MIN >= CROWD_INTERVAL_MAX ? CROWD_INTERVAL_MAX : (U32)(cost * PRESENCE_INTERVAL_MIN);
    if (is_behind || group->changed) group_change(group); /* so that they get their KEY even if nobody moves any more */
}
