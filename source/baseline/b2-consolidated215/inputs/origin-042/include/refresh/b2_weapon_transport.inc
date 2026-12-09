// Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
/* Modified 11 November 2026: added provenance notice for the Q2RTX VR
 * source selection. Earlier adaptations retain their original notices;
 * see docs/MODIFICATIONS.md and docs/PROVENANCE.md. */
// SPDX-License-Identifier: GPL-2.0-or-later
// Included by the canonical math owner. All entries are immutable copies.
#include "b2_weapon_presentation.h"
#include "b2_weapon_observation.h"
#include "b2_weapon_display.h"
#include "b2_weapon_visual.h"
enum { B2W_COMMANDS=128, B2W_PACKETS=128, B2W_ORDINALS=32, B2WE_EVENTS=32 };
typedef struct {
    b2w_command_t command;
    b2w_packet_t packet;
    uint32_t number;
    b2wp_source_t presentation;
    bool valid, presentation_valid, aged_at_bind;
    const char *refusal;
    uint64_t latest_serial;
    uint32_t refused_at, latest_capture_ms, latest_head_ms;
} b2w_final_t;
typedef struct {
    b2w_final_t commands[B2W_ORDINALS];
    bool used[B2W_ORDINALS];
    uint32_t sequence;
    bool valid;
} b2w_bound_t;
static struct {
    bool requested, attack, published, in_command, fresh_command, current_valid, last_valid;
    b2w_epochs_t epochs;
    b2w_packet_t publication, current, last, obstruction;
    b2wp_source_t presentation;
    b2we_event_t events[B2WE_EVENTS];
    uint64_t event_count;
    b2wp_record_t last_presentation;
    b2w_gap_t before_command;
    bool last_aged_at_bind;
    const char *refusal;
    b2w_gap_t refusal_detail;
    bool presentation_valid, last_presentation_valid;
    struct {
        b2w_gap_t owner;
        uint64_t queued_serial, first_fresh;
        uint32_t number, first_capture_ms, first_head_ms;
        bool resuming;
    } gap;
    uint64_t retired_serial, resumed_hold;
    uint32_t resumed_number;
    b2w_packet_t acknowledgement;
    bool acknowledged, selection_accepted;
    uint32_t acknowledged_ms;
    b2w_final_t final[B2W_COMMANDS];
    b2w_bound_t bound[B2W_PACKETS];
} b2w_transport;

void B2W_Reset(void)
{
    B2WP_RetireView();
    bool requested=b2w_transport.requested;
    memset(&b2w_transport,0,sizeof(b2w_transport));
    b2w_transport.requested=requested;
}
void B2W_SetContext(bool requested, const b2w_epochs_t *epochs, bool attack, uint32_t now)
{
    (void)now;
    if (requested!=b2w_transport.requested || !epochs ||
        !B2W_EpochsEqual(epochs,&b2w_transport.epochs)) B2W_Reset();
    b2w_transport.requested=requested;
    b2w_transport.attack=requested && attack;
    if (epochs) b2w_transport.epochs=*epochs;
    if (!requested) B2W_Reset();
}
bool B2W_Requested(void) { return b2w_transport.requested; }
unsigned B2W_Context(void)
{
    return (b2w_transport.requested ? B2W_CONTEXT_REQUESTED : 0) |
        (b2w_transport.in_command ? B2W_CONTEXT_COMMAND : 0) |
        (b2w_transport.in_command && b2w_transport.fresh_command ? B2W_CONTEXT_NEW_COMMAND : 0) |
        (b2w_transport.gap.owner.hold && !b2w_transport.gap.resuming ? B2W_CONTEXT_SUSPENDED : 0) |
        (b2w_transport.gap.resuming ? B2W_CONTEXT_RESUMING : 0);
}
static bool b2w_packet_current(const b2w_packet_t *p, uint32_t now)
{
    return b2w_transport.requested && B2W_PoseCurrent(&p->pose,&b2w_transport.epochs,now) &&
        p->game_epoch && p->weapon>=0 && p->weapon<12 && p->hold<=p->pose.serial &&
        (!p->blocked || (p->hold && !p->attack && !p->selection && p->slot==-1)) &&
        (!p->selection || (p->slot>=0 && p->slot<12 && (uint32_t)(now-p->selection_ms)<=100));
}
static bool b2w_gap_live(uint32_t now)
{
    if (b2w_transport.gap.owner.reason!=B2W_AGE_CACHED_HEAD || !b2w_transport.gap.first_fresh)
        return now-b2w_transport.gap.owner.cached_ms<=100;
    return now-b2w_transport.gap.first_capture_ms<=100 && now-b2w_transport.gap.first_head_ms<=100;
}

bool B2W_CachedHold(uint64_t hold, uint64_t serial, uint32_t now)
{
    return hold && b2w_transport.gap.owner.reason==B2W_AGE_CACHED_HEAD &&
        b2w_transport.gap.owner.hold==hold && b2w_transport.gap.owner.cached_serial==serial &&
        !b2w_transport.gap.first_fresh && b2w_gap_live(now);
}

static bool b2w_gap_owner(const b2w_gap_t *g, const b2w_packet_t *p, const b2wp_source_t *s)
{
    return p->hold==g->hold && p->attack && !p->selection && !p->blocked && p->slot==-1 &&
        p->weapon==g->model.slot && p->game_epoch==g->game_epoch && p->pose.hand==g->hand &&
        B2W_EpochsEqual(&p->pose.epochs,&g->epochs) &&
        s->handle==g->handle && !memcmp(&s->model,&g->model,sizeof(g->model));
}

// This identifies an immutable ordinary held command, including after its
// pose expires. Only b2w_packet_current(...,now) can authorise a shot.
static bool b2w_hold_record(b2w_gap_t *g, const b2wp_record_t *r)
{
    const b2w_packet_t *p=&r->packet;
    if (!p->hold || p->weapon==5 || p->weapon==10 || (r->command.buttons&~128u)!=1 ||
        p->pose.serial<=b2w_transport.obstruction.pose.serial ||
        !b2w_packet_current(p,p->pose.capture_ms)) return false;
    *g=(b2w_gap_t){.hold=p->hold,.consumed_serial=p->pose.serial,.consumed_ms=p->pose.capture_ms,
        .game_epoch=p->game_epoch,.hand=p->pose.hand,.epochs=p->pose.epochs,
        .handle=r->source.handle,.model=r->source.model,.number=r->number};
    return b2w_gap_owner(g,p,&r->source);
}

static bool b2w_age_only(const b2w_packet_t *p, const b2wp_source_t *s, uint32_t now)
{
    const b2w_packet_t *latest=&b2w_transport.publication;
    const b2wp_source_t *owner=&b2w_transport.presentation;
    return p->hold && (now-p->pose.head_ms>100 || now-p->pose.capture_ms>100) &&
        b2w_packet_current(p,p->pose.capture_ms) && p->attack && !p->selection && !p->blocked &&
        p->weapon!=5 && p->weapon!=10 && p->pose.serial>b2w_transport.obstruction.pose.serial &&
        b2w_transport.presentation_valid && b2w_transport.attack && B2W_HoldCurrent(p->hold,now) &&
        latest->attack && !latest->selection && !latest->blocked && latest->pose.serial>p->pose.serial &&
        latest->weapon==p->weapon && latest->game_epoch==p->game_epoch && latest->pose.hand==p->pose.hand &&
        s->handle==owner->handle && !memcmp(&s->model,&owner->model,sizeof(s->model));
}

bool B2W_AgedHoldAt(b2w_gap_t *out, uint32_t now)
{
    if (!out) return false;
    if (b2w_transport.gap.owner.hold) {
        if (b2w_transport.gap.resuming || !b2w_gap_live(now)) return false;
        *out=b2w_transport.gap.owner;
        return true;
    }
    const b2wp_record_t *r=&b2w_transport.last_presentation;
    const b2w_packet_t *p=&r->packet, *latest=&b2w_transport.publication;
    if (!b2w_transport.last_valid || !b2w_transport.last_presentation_valid ||
        (b2w_transport.in_command && (!b2w_transport.fresh_command || !b2w_transport.current_valid)) ||
        (r->command.buttons&~128u)!=1 || !b2w_age_only(p,&r->source,now)) return false;
    b2w_gap_t g={0};
    if (b2w_transport.in_command) {
        g=b2w_transport.before_command;
        if (!g.hold || r->number!=g.number+1 || p->pose.serial<g.consumed_serial ||
            !b2w_gap_owner(&g,p,&r->source)) return false;
    } else if (!b2w_hold_record(&g,r)) return false;

    // The deadline belongs to the actual controller capture. Re-reading an
    // aged queued command or retained tick cannot renew it. The successor's
    // own head and capture must both be current when it is used.
    g.reason=b2w_transport.in_command ? (b2w_transport.last_aged_at_bind ? B2W_AGE_BIND : B2W_AGE_COMMAND) : B2W_AGE_TICK;
    g.cached_serial=latest->pose.serial;g.cached_ms=latest->pose.capture_ms;g.latest_head_ms=latest->pose.head_ms;
    g.refused_serial=p->pose.serial;g.refused_ms=p->pose.capture_ms;g.refused_head_ms=p->pose.head_ms;
    g.number=r->number;g.sequence=r->sequence;g.ordinal=r->ordinal;
    *out=g;
    return true;
}

// Only the synchronous game command/tick may commit a new episode. Game and
// transport retire together after the game verifies its actual consumed hold.
bool B2W_AcceptAgedHold(const b2w_gap_t *g, bool (*accept)(const b2w_gap_t *))
{
    if (b2w_transport.gap.owner.hold) return !accept && b2w_transport.gap.owner.hold==g->hold;
    if (!accept || !accept(g)) return false;
    b2w_transport.gap.owner=*g;b2w_transport.gap.number=g->number;
    b2w_transport.gap.queued_serial=g->refused_serial;
    b2w_transport.gap.first_fresh=g->cached_serial;
    b2w_transport.retired_serial=g->refused_serial;
    b2w_transport.current_valid=b2w_transport.last_valid=b2w_transport.last_presentation_valid=false;
    b2w_transport.event_count=0;
    B2WP_RetireView();
    return true;
}

bool B2W_SuspendHold(uint64_t hold, uint64_t serial, const b2w_epochs_t *epochs,
    const b2w_game_api_t *game, uint32_t now)
{
    const b2w_packet_t *p=&b2w_transport.publication;
    const b2wp_record_t *last=&b2w_transport.last_presentation;
    if (!hold || !game || !game->suspend_hold || b2w_transport.in_command ||
        b2w_transport.gap.owner.hold || !b2w_transport.published || !b2w_transport.presentation_valid ||
        !b2w_transport.last_valid || !b2w_transport.last_presentation_valid ||
        !b2w_transport.attack || p->pose.serial!=serial || !B2W_EpochsEqual(epochs,&b2w_transport.epochs) ||
        now-p->pose.capture_ms>100 || now-p->pose.head_ms<=100 ||
        !b2w_packet_current(p,p->pose.capture_ms) || last->packet.pose.serial>serial ||
        p->pose.capture_ms-last->packet.pose.capture_ms>100 ||
        (last->command.buttons&~128u)!=1 || last->packet.pose.serial<=b2w_transport.obstruction.pose.serial)
        return false;
    b2w_gap_t g={.hold=hold,.cached_serial=serial,.cached_ms=p->pose.capture_ms,
        .consumed_serial=last->packet.pose.serial,.consumed_ms=last->packet.pose.capture_ms,
        .refused_serial=serial,.refused_ms=p->pose.capture_ms,.refused_head_ms=p->pose.head_ms,
        .latest_head_ms=p->pose.head_ms,.number=last->number,.sequence=last->sequence,.ordinal=last->ordinal,
        .game_epoch=p->game_epoch,.hand=p->pose.hand,.epochs=*epochs,
        .handle=b2w_transport.presentation.handle,.model=b2w_transport.presentation.model};
    if (!b2w_gap_owner(&g,p,&b2w_transport.presentation) ||
        !b2w_gap_owner(&g,&last->packet,&last->source) || !game->suspend_hold(&g)) return false;

    // Retain immutable bindings solely to recognise already queued input.
    // No reader may return their aim or presentation after this boundary.
    b2w_transport.gap.owner=g;
    b2w_transport.gap.number=last->number;
    b2w_transport.gap.queued_serial=g.consumed_serial;
    b2w_transport.retired_serial=serial;
    b2w_transport.published=b2w_transport.presentation_valid=b2w_transport.attack=false;
    b2w_transport.current_valid=b2w_transport.last_valid=b2w_transport.last_presentation_valid=false;
    b2w_transport.event_count=0;
    B2WP_RetireView();
    return true;
}

bool B2W_Publish(const b2w_packet_t *packet, uint32_t now)
{
    if (!packet || !b2w_packet_current(packet,now) ||
        (b2w_transport.published && (packet->pose.serial<=b2w_transport.publication.pose.serial ||
            packet->pose.pose_time<b2w_transport.publication.pose.pose_time))) {
        B2W_Reset(); return false;
    }
    if (b2w_transport.gap.owner.hold) {
        const b2w_gap_t *g=&b2w_transport.gap.owner;
        const b2w_pose_t *previous=&b2w_transport.publication.pose;
        // Every intervening sample must remain an ordinary held publication.
        // Only the first independent successor establishes the command deadline.
        if (!packet->hold || packet->hold!=g->hold) {
            memset(&b2w_transport.gap,0,sizeof(b2w_transport.gap));
        } else if (!b2w_gap_live(now) || !packet->attack || packet->blocked ||
            packet->selection || packet->pose.serial!=previous->serial+1 ||
            packet->pose.capture_ms-previous->capture_ms>100 ||
            (!b2w_transport.gap.first_fresh && (packet->pose.capture_ms==previous->capture_ms ||
                (int32_t)(packet->pose.head_ms-previous->head_ms)<=0))) {
            B2W_Reset();
            return false;
        } else if (!b2w_transport.gap.first_fresh) {
            b2w_transport.gap.first_fresh=packet->pose.serial;
            b2w_transport.gap.first_capture_ms=packet->pose.capture_ms;
            b2w_transport.gap.first_head_ms=packet->pose.head_ms;
        }
    }
    b2w_transport.publication=*packet; b2w_transport.published=true;
    b2w_transport.presentation_valid=false;
    if (packet->blocked) {
        // Even a render-only input update retires earlier muzzle/display authority.
        // Keep the bound commands so the game can recognise their physical hold.
        b2w_transport.obstruction=*packet;
        B2WP_RetireView();
    }
    return true;
}
bool B2W_Ready(uint32_t now)
{
    return b2w_transport.published && !b2w_transport.publication.blocked &&
        b2w_packet_current(&b2w_transport.publication,now);
}
bool B2W_HoldCurrent(uint64_t hold, uint32_t now)
{
    return hold && b2w_transport.published && b2w_transport.publication.hold==hold &&
        b2w_packet_current(&b2w_transport.publication,now);
}
void B2W_Acknowledge(const b2w_packet_t *packet, bool accepted, uint32_t now)
{
    // Only the actual current new command can acknowledge its immutable token.
    // A later duplicate refusal cannot replace the first authoritative result.
    if (!packet || !packet->selection || !b2w_transport.in_command || !b2w_transport.fresh_command ||
        !b2w_transport.current_valid || packet->selection!=b2w_transport.current.selection ||
        packet->pose.serial!=b2w_transport.current.pose.serial ||
        packet->slot!=b2w_transport.current.slot || packet->attack ||
        packet->game_epoch!=b2w_transport.current.game_epoch || packet->weapon!=b2w_transport.current.weapon ||
        packet->selection_ms!=b2w_transport.current.selection_ms ||
        memcmp(&packet->pose,&b2w_transport.current.pose,sizeof(packet->pose)) || !b2w_packet_current(packet,now) ||
        (b2w_transport.acknowledged && packet->selection<=b2w_transport.acknowledgement.selection)) return;
    b2w_transport.acknowledgement=*packet;
    b2w_transport.selection_accepted=accepted;b2w_transport.acknowledged=true;
    b2w_transport.acknowledged_ms=now;
}
// An accepted result is an event, not another pose sample. Keep it briefly
// after command expiry; context retirement still discards it immediately.
bool B2W_SelectionAck(uint64_t token, int *slot, bool *accepted, uint32_t now)
{
    if (!token || !slot || !accepted || !b2w_transport.acknowledged ||
        b2w_transport.acknowledgement.selection!=token ||
        !b2w_transport.requested ||
        !B2W_EpochsEqual(&b2w_transport.acknowledgement.pose.epochs,&b2w_transport.epochs) ||
        (uint32_t)(now-b2w_transport.acknowledged_ms)>1000) return false;
    *slot=b2w_transport.acknowledgement.slot;*accepted=b2w_transport.selection_accepted;return true;
}
static bool b2w_command_valid(const b2w_command_t *c)
{
    // The admitted controller command is represented exactly by old, R1Q2
    // and enhanced encodings. Refuse unsupported inputs, never guess truncation.
    return c && c->forward>=-400 && c->forward<=400 && c->side>=-400 && c->side<=400 &&
        c->up>=-400 && c->up<=400 && !(c->buttons&~131u) && !c->impulse;
}
static bool b2w_command_equal(const b2w_command_t *a, const b2w_command_t *b, bool light)
{
    return a->angles[0]==b->angles[0] && a->angles[1]==b->angles[1] && a->angles[2]==b->angles[2] &&
        a->forward==b->forward && a->side==b->side && a->up==b->up && a->buttons==b->buttons &&
        a->msec==b->msec && a->impulse==b->impulse && (!light || a->light==b->light);
}
void B2W_Finalise(uint32_t number, const b2w_command_t *command, uint32_t now)
{
    b2w_final_t *entry=&b2w_transport.final[number%B2W_COMMANDS];
    memset(entry,0,sizeof(*entry)); entry->number=number;
    if (b2w_transport.published) entry->packet=b2w_transport.publication;
    if (!b2w_command_valid(command)) entry->refusal="finalise-wire";
    else if (!b2w_transport.published) entry->refusal="finalise-no-publication";
    else if (!b2w_packet_current(&entry->packet,now)) entry->refusal="finalise-pose";
    else if (entry->packet.blocked && (command->buttons&1)) entry->refusal="finalise-obstruction";
    if (entry->refusal) {
        entry->refused_at=now;
        entry->latest_serial=entry->packet.pose.serial;
        entry->latest_capture_ms=entry->packet.pose.capture_ms;entry->latest_head_ms=entry->packet.pose.head_ms;
        return;
    }
    entry->command=*command;
    entry->presentation=b2w_transport.presentation;
    entry->presentation_valid=b2w_transport.presentation_valid;
    entry->packet.attack=entry->packet.attack && (command->buttons&1)!=0;
    entry->valid=true;
}
void B2W_BeginPacket(uint32_t sequence)
{
    b2w_bound_t *p=&b2w_transport.bound[sequence%B2W_PACKETS];
    memset(p,0,sizeof(*p)); p->sequence=sequence; p->valid=true;
}
void B2W_Bind(uint32_t sequence, unsigned ordinal, uint32_t number,
    const b2w_command_t *wire, uint32_t now)
{
    b2w_bound_t *p=&b2w_transport.bound[sequence%B2W_PACKETS];
    const b2w_final_t *f=&b2w_transport.final[number%B2W_COMMANDS];
    if (!p->valid || p->sequence!=sequence || ordinal>=B2W_ORDINALS) return;
    b2w_final_t *bound=&p->commands[ordinal];
    bound->valid=false;bound->refusal=NULL;bound->number=number;
    if (f->number==number) bound->packet=f->packet;
    else memset(&bound->packet,0,sizeof(bound->packet));
    if (p->used[ordinal]) bound->refusal="bind-used-ordinal";
    else if (f->number!=number || !f->valid) bound->refusal=f->number==number && f->refusal ? f->refusal : "bind-no-final-command";
    else if (f->packet.pose.serial<=b2w_transport.retired_serial &&
        (!b2w_transport.gap.owner.hold || b2w_transport.gap.owner.reason==B2W_AGE_CACHED_HEAD)) bound->refusal="bind-retired";
    else if (!b2w_command_valid(wire) || !b2w_command_equal(&f->command,wire,false)) bound->refusal="bind-wire";
    bool aged=!bound->refusal && !b2w_packet_current(&f->packet,now);
    if (aged && (!f->presentation_valid || (wire->buttons&~128u)!=1 ||
        !b2w_age_only(&f->packet,&f->presentation,now))) bound->refusal="bind-pose-or-lineage";
    if (bound->refusal) {
        if (f->number==number && f->refusal==bound->refusal) {
            bound->refused_at=f->refused_at;bound->latest_serial=f->latest_serial;
            bound->latest_capture_ms=f->latest_capture_ms;bound->latest_head_ms=f->latest_head_ms;
        } else {
            const b2w_pose_t *latest=&b2w_transport.publication.pose;
            bound->refused_at=now;bound->latest_serial=latest->serial;
            bound->latest_capture_ms=latest->capture_ms;bound->latest_head_ms=latest->head_ms;
        }
        return;
    }
    *bound=*f;bound->command=*wire;bound->aged_at_bind=aged;
}
bool B2W_Enter(uint32_t sequence, unsigned ordinal, const b2w_command_t *command,
    bool fresh, uint32_t now)
{
    const char *why="enter-backup";
    b2w_final_t *f=NULL;
    b2w_transport.in_command=true; b2w_transport.current_valid=false;
    b2w_transport.fresh_command=fresh;b2w_transport.refusal=NULL;
    if (!b2w_transport.requested) return false;
    if (!fresh) {
        if (b2w_transport.gap.owner.hold) goto reject_gap;
        return true; // Movement recovery remains; no tracked attack/select.
    }
    b2w_transport.before_command.hold=0;
    if (b2w_transport.last_valid && b2w_transport.last_presentation_valid &&
        !b2w_hold_record(&b2w_transport.before_command,&b2w_transport.last_presentation))
        b2w_transport.before_command.hold=0;
    b2w_transport.last_valid=false;
    b2w_transport.last_presentation_valid=false;
    b2w_transport.event_count=0;
    b2w_bound_t *p=&b2w_transport.bound[sequence%B2W_PACKETS];
    if (!p->valid || p->sequence!=sequence || ordinal>=B2W_ORDINALS) { why="enter-sequence-or-ordinal";goto reject_gap; }
    f=&p->commands[ordinal];
    bool used=p->used[ordinal]; p->used[ordinal]=true;
    if (used) { why="enter-used-ordinal";goto reject_gap; }
    if (!f->valid) { why=f->refusal ? f->refusal : "enter-unbound-ordinal";goto reject_gap; }
    if (!b2w_command_valid(command) || !b2w_command_equal(&f->command,command,true)) {
        why="enter-wire";goto reject_gap;
    }
    if (b2w_transport.gap.owner.hold) {
        const b2w_gap_t *g=&b2w_transport.gap.owner;
        if (!b2w_gap_live(now)) { why="suspended-deadline";goto reject_gap; }
        if (f->number!=b2w_transport.gap.number+1) { why="suspended-command-order";goto reject_gap; }
        if (!f->presentation_valid || !b2w_gap_owner(g,&f->packet,&f->presentation)) {
            why="suspended-owner";goto reject_gap;
        }
        if ((command->buttons&~128u)!=1) { why="suspended-buttons";goto reject_gap; }
        b2w_transport.gap.number=f->number;
        if (f->packet.pose.serial<b2w_transport.gap.queued_serial) { why="suspended-sample-order";goto reject_gap; }
        bool queued=f->packet.pose.serial<=g->refused_serial;
        if (g->reason!=B2W_AGE_CACHED_HEAD && !b2w_packet_current(&f->packet,now))
            queued=b2w_age_only(&f->packet,&f->presentation,now);
        if (queued) {
            b2w_transport.gap.queued_serial=f->packet.pose.serial;
            return true;
        }
        if (!b2w_transport.gap.first_fresh || !b2w_packet_current(&f->packet,now) ||
            !B2W_HoldCurrent(g->hold,now) || !b2w_transport.attack) { why="suspended-successor-unavailable";goto reject_gap; }
        b2w_transport.gap.resuming=true;
        b2w_transport.resumed_hold=g->hold;
    }
    if (f->packet.pose.serial<=b2w_transport.retired_serial) { why="enter-retired";goto reject_gap; }
    bool aged=f->aged_at_bind || !b2w_packet_current(&f->packet,now);
    if (aged && (!f->presentation_valid || (command->buttons&~128u)!=1 ||
        !b2w_age_only(&f->packet,&f->presentation,now))) { why="enter-pose-or-lineage";goto reject_gap; }
    if (b2w_transport.resumed_hold && f->packet.hold==b2w_transport.resumed_hold) {
        if (!b2w_transport.gap.resuming && (int32_t)(f->number-b2w_transport.resumed_number)<=0) {
            why="enter-replayed-command";goto reject_gap;
        }
        b2w_transport.resumed_number=f->number;
    }
    b2w_transport.current=b2w_transport.last=f->packet;
    b2w_transport.last_aged_at_bind=f->aged_at_bind;
    b2w_transport.current_valid=b2w_transport.last_valid=true;
    if (f->packet.pose.serial<=b2w_transport.obstruction.pose.serial) return true;
    if (f->presentation_valid) {
        b2wp_record_t *r=&b2w_transport.last_presentation;
        memset(r,0,sizeof(*r));r->size=sizeof(*r);r->version=B2WP_VERSION;
        r->source=f->presentation;r->packet=f->packet;r->command=f->command;
        r->number=f->number;r->sequence=sequence;r->ordinal=ordinal;
        b2w_transport.last_presentation_valid=true;
    }
    return aged || !f->packet.attack || !b2w_transport.attack;

reject_gap: {
    const b2w_pose_t *latest=&b2w_transport.publication.pose;
    b2w_gap_t detail={.sequence=sequence,.ordinal=ordinal,.observed_ms=now,.cached_serial=latest->serial,
        .cached_ms=latest->capture_ms,.latest_head_ms=latest->head_ms};
    if (f && (f->valid || f->refusal)) {
        detail.number_known=true;detail.number=f->number;detail.refused_serial=f->packet.pose.serial;
        detail.refused_ms=f->packet.pose.capture_ms;detail.refused_head_ms=f->packet.pose.head_ms;
        if (why==f->refusal && !f->valid) {
            detail.observed_ms=f->refused_at;detail.cached_serial=f->latest_serial;
            detail.cached_ms=f->latest_capture_ms;detail.latest_head_ms=f->latest_head_ms;
        }
    }
    if (b2w_transport.gap.owner.hold) {
        B2W_Reset();
        b2w_transport.in_command=true;
        b2w_transport.fresh_command=fresh;
    }
    b2w_transport.refusal=why;b2w_transport.refusal_detail=detail;
    return true;
}
}
void B2W_Leave(void)
{
    if (b2w_transport.gap.resuming) memset(&b2w_transport.gap,0,sizeof(b2w_transport.gap));
    b2w_transport.in_command=b2w_transport.fresh_command=b2w_transport.current_valid=false;
}
static bool b2w_consumed_at(b2w_packet_t *out, uint32_t now, bool blocked)
{
    if (!out) return false;
    memset(out,0,sizeof(*out));
    const b2w_packet_t *p=b2w_transport.in_command ? &b2w_transport.current : &b2w_transport.last;
    bool valid=b2w_transport.in_command ? b2w_transport.current_valid : b2w_transport.last_valid;
    const char *why=NULL;
    if (!valid) why="read-no-consumed-command";
    else if (p->pose.serial<=b2w_transport.retired_serial) why="read-retired";
    else if (b2w_transport.gap.resuming && !b2w_gap_live(now)) why="read-resume-deadline";
    else if (now-p->pose.capture_ms>100) why="read-capture-expired";
    else if (now-p->pose.head_ms>100) why="read-head-expired";
    else if (!b2w_packet_current(p,now)) why="read-packet-invalid";
    else if (p->hold && !B2W_HoldCurrent(p->hold,now)) why="read-hold-changed-or-expired";
    if (why) {
        // Keep a failed bind/enter's original observation. A later empty game
        // read cannot replace it with an unknown command or a later clock.
        if (!blocked && (valid || !b2w_transport.refusal)) {
            const b2w_pose_t *latest=&b2w_transport.publication.pose;
            b2w_gap_t d={.observed_ms=now,.cached_serial=latest->serial,.cached_ms=latest->capture_ms,
                .latest_head_ms=latest->head_ms};
            if (valid) {
                d.refused_serial=p->pose.serial;d.refused_ms=p->pose.capture_ms;d.refused_head_ms=p->pose.head_ms;
                if (b2w_transport.last_presentation_valid) {
                    const b2wp_record_t *r=&b2w_transport.last_presentation;
                    d.number_known=true;d.number=r->number;d.sequence=r->sequence;d.ordinal=r->ordinal;
                }
            }
            b2w_transport.refusal=why;b2w_transport.refusal_detail=d;
        }
        return false;
    }
    if (!blocked) b2w_transport.refusal=NULL;
    const b2w_packet_t *obstruction=&b2w_transport.obstruction;
    if (p->pose.serial<=obstruction->pose.serial) {
        // An earlier, still-valid held command can witness only the obstruction.
        // A later clear publication cannot reinstate that command or its muzzle.
        if (!blocked || p->hold!=obstruction->hold || (!p->attack && !p->blocked) ||
            p->selection || p->weapon!=obstruction->weapon || p->game_epoch!=obstruction->game_epoch ||
            p->pose.hand!=obstruction->pose.hand || !b2w_packet_current(obstruction,now)) return false;
        // The obstruction suppresses this command without lending it a newer
        // serial, pose or capture time. Only its own sample can renew the hold.
        *out=*p;
        out->blocked=true;
        out->attack=false;
        return true;
    }
    if (blocked || p->blocked) return false;
    *out=*p; out->attack=out->attack && b2w_transport.attack;
    return true;
}


// Called only while logging a rejected local game command or tick.
const char *B2W_Refusal(b2w_gap_t *out)
{
    if (b2w_transport.refusal) { *out=b2w_transport.refusal_detail;return b2w_transport.refusal; }
    const b2wp_record_t *r=&b2w_transport.last_presentation;
    const b2w_packet_t *p=&r->packet,*latest=&b2w_transport.publication;
    *out=(b2w_gap_t){.cached_serial=latest->pose.serial,.cached_ms=latest->pose.capture_ms,
        .latest_head_ms=latest->pose.head_ms};
    if (!b2w_transport.last_presentation_valid) return "read-no-consumed-owner";
    out->number_known=true;out->number=r->number;out->sequence=r->sequence;out->ordinal=r->ordinal;
    out->refused_serial=p->pose.serial;out->refused_ms=p->pose.capture_ms;out->refused_head_ms=p->pose.head_ms;
    return "game-packet-or-presentation";
}

bool B2W_CurrentAt(b2w_packet_t *out,uint32_t now) { return b2w_consumed_at(out,now,false); }
bool B2W_BlockedAt(b2w_packet_t *out,uint32_t now) { return b2w_consumed_at(out,now,true); }

bool B2WE_OwnerAt(b2we_owner_t *out, uint32_t now)
{
    b2w_packet_t packet;
    if (!out) return false;
    memset(out,0,sizeof(*out));
    if (!b2w_transport.last_presentation_valid || !B2W_CurrentAt(&packet,now)) return false;
    const b2wp_record_t *r=&b2w_transport.last_presentation;
    if (memcmp(&packet.pose,&r->packet.pose,sizeof(packet.pose)) ||
        packet.game_epoch!=r->packet.game_epoch || packet.weapon!=r->packet.weapon ||
        (uint32_t)(now-r->source.preview_ms)>100) return false;
    out->size=sizeof(*out);out->version=B2WE_VERSION;
    out->packet=r->packet;out->command=r->command;
    out->number=r->number;out->sequence=r->sequence;out->ordinal=r->ordinal;
    out->handle=r->source.handle;out->model=r->source.model;out->aim=r->source.aim;
    return true;
}
bool B2WE_RecordAt(const b2we_event_t *event, uint32_t now)
{
    b2we_owner_t current;
    if (!event || event->size!=sizeof(*event) || event->version!=B2WE_VERSION ||
        !event->serial || event->frame<0 || event->gunframe<0 ||
        (uint32_t)(now-event->completed_ms)>100 || !B2WE_OwnerAt(&current,now) ||
        memcmp(&current,&event->owner,sizeof(current)) ||
        !finite_values(event->corrected,3) || !finite_values(event->direction,3) ||
        !finite_values(event->body_angles,3) || !finite_values(event->anchor,3)) return false;
    float n=0;for(unsigned i=0;i<3;i++)n+=event->direction[i]*event->direction[i];
    if (fabsf(n-1)>.02f) return false;
    if (b2w_transport.event_count) {
        const b2we_event_t *last=&b2w_transport.events[(b2w_transport.event_count-1)%B2WE_EVENTS];
        if (event->serial<=last->serial || event->frame<last->frame) return false;
    }
    // Bounded event history belongs only to this consumed command. Retiring
    // that owner clears the history; no later publication refreshes it.
    b2w_transport.events[b2w_transport.event_count%B2WE_EVENTS]=*event;
    b2w_transport.event_count++;
    return true;
}
bool B2WE_NextAt(uint64_t after, b2we_event_t *out, uint32_t now)
{
    b2we_owner_t current;
    if (!out) return false;
    memset(out,0,sizeof(*out));
    if (!B2WE_OwnerAt(&current,now)) return false;
    uint64_t end=b2w_transport.event_count,begin=end>B2WE_EVENTS?end-B2WE_EVENTS:0;
    for(uint64_t i=begin;i<end;i++) {
        const b2we_event_t *e=&b2w_transport.events[i%B2WE_EVENTS];
        if (e->serial>after && (uint32_t)(now-e->completed_ms)<=100 &&
            !memcmp(&current,&e->owner,sizeof(current))) { *out=*e;return true; }
    }
    return false;
}

// Engine presentation state is staged once with the entity snapshot. Render
// roles reuse it without polling controllers, changing time or tracing again.
typedef struct {
    bool requested, valid;
    uint32_t handle;
    const void *model;
    int frame, oldframe;
    float backlerp, matrix[16], base_matrix[16], rebase[16];
    b2wp_record_t record;
    bool display_mode, display_used, display_decided;
    int64_t display_time;
    uint32_t display_capture_ms;
} b2wp_view_t;
static b2wp_view_t b2wp_view, b2wp_committed;
static bool b2wp_committed_valid;
static bool b2wp_observing;
static unsigned b2wp_observed_reads;
void B2WP_ObserveWindow(bool enabled)
{
    if (!enabled && !b2wp_observing) return;
    b2wp_observing=enabled;b2wp_observed_reads=0;
}
void B2WP_ObserveSnapshot(b2wp_observation_t *out)
{
    // Copy only; do not call Presentation/FrameReady or renew any pose/guard.
    const b2wp_record_t *r=&b2wp_view.record;
    memset(out,0,sizeof(*out));
    out->requested=b2wp_view.requested;out->valid=b2wp_view.valid;
    out->record_present=r->size==sizeof(*r) && r->version==B2WP_VERSION;
    out->matrix_reads=b2wp_observed_reads;out->slot=r->source.model.slot;
    out->number=r->number;out->sequence=r->sequence;out->ordinal=r->ordinal;
    out->serial=r->source.aim.serial;out->pose_time=r->source.aim.pose_time;
    out->capture_ms=r->source.aim.capture_ms;out->head_ms=r->source.aim.head_ms;
    out->frame=b2wp_view.frame;out->oldframe=b2wp_view.oldframe;
    out->backlerp=b2wp_view.backlerp;out->emission=r->emission_pose;out->idle=r->idle_pose;
    out->display_mode=b2wp_view.display_mode;out->display_used=b2wp_view.display_used;
    out->display_time=b2wp_view.display_used ? b2wp_view.display_time : r->source.aim.pose_time;
    out->display_capture_ms=b2wp_view.display_used ? b2wp_view.display_capture_ms : r->source.aim.capture_ms;
    memcpy(out->matrix,b2wp_view.matrix,sizeof(out->matrix));
    memcpy(out->recoil,r->recoil,sizeof(out->recoil));
}
static bool b2wp_key_equal(const b2wm_key_t *a, const b2wm_key_t *b)
{
    return a->slot==b->slot && a->calibration==b->calibration &&
        a->generation==b->generation && !memcmp(a->sha256,b->sha256,sizeof(a->sha256));
}
bool B2WP_TryPreview(b2w_packet_t *packet, b2wp_source_t *source,
    uint32_t handle, const void *model, const b2w_game_api_t *game, uint32_t now, bool *blocked, bool *move_only)
{
    if (blocked) *blocked=false;
    if (move_only) *move_only=false;
    b2wm_info_t info;
    if (!packet || !source || !handle || !game || game->version!=B2W_API ||
        game->size!=sizeof(*game) || !(game->capabilities&B2W_CAP_PREVIEW) || !game->preview ||
        !b2w_packet_current(packet,now) ||
        !B2WM_Query(model,B2WM_VERSION,sizeof(info),&info) ||
        info.key.slot!=(unsigned)packet->weapon || (info.requires_body_partition && !game->grenade)) return false;
    b2wp_source_t value={0};
    value.size=sizeof(value);value.version=B2WP_VERSION;value.handle=handle;
    value.model=info.key;value.aim=packet->pose;value.preview_ms=now;
    if (!B2WM_Desired(model,&info.key,&value.aim,value.desired)) return false;
    b2w_packet_t candidate=*packet;
    memcpy(candidate.pose.origin,value.desired,sizeof(value.desired));
    b2w_muzzle_t result=game->preview(&candidate,value.preview);
    if (result!=B2W_MUZZLE_CLEAR) {
        // Only a physically obstructed, otherwise usable muzzle can carry a held input.
        if (blocked) *blocked=result==B2W_MUZZLE_OBSTRUCTED;
        if (move_only) *move_only=true;
        *source=value;
        return false;
    }
    if (!finite_values(value.preview,3)) return false;
    *packet=candidate;*source=value;return true;
}
bool B2WP_Preview(b2w_packet_t *packet, b2wp_source_t *source,
    uint32_t handle, const void *model, const b2w_game_api_t *game, uint32_t now)
{
    return B2WP_TryPreview(packet,source,handle,model,game,now,NULL,NULL);
}
bool B2WP_Publish(const b2w_packet_t *packet, const b2wp_source_t *source, uint32_t now)
{
    if (!packet || packet->blocked || !source || source->size!=sizeof(*source) || source->version!=B2WP_VERSION ||
        !source->handle || !source->model.generation || source->model.calibration!=B2WM_CALIBRATION ||
        source->model.slot!=(unsigned)packet->weapon ||
        !B2W_PoseCurrent(&source->aim,&packet->pose.epochs,now) ||
        (uint32_t)(now-source->preview_ms)>100 ||
        !finite_values(source->desired,3) || !finite_values(source->preview,3) ||
        !finite_values(source->body_origin,3) || !finite_values(source->body_angles,3)) return false;
    b2w_pose_t expected=source->aim;
    memcpy(expected.origin,source->desired,sizeof(source->desired));
    if (memcmp(&expected,&packet->pose,sizeof(expected)) || !B2W_Publish(packet,now)) return false;
    b2w_transport.presentation=*source;b2w_transport.presentation_valid=true;return true;
}
bool B2WP_CurrentAt(b2wp_record_t *out, uint32_t now)
{
    b2w_packet_t packet;
    if (!out) return false;
    memset(out,0,sizeof(*out));
    // Presentation belongs to an actually consumed new command. Publication
    // alone, a movement backup or a newer controller sample cannot replace it.
    if (!b2w_transport.last_presentation_valid || !B2W_CurrentAt(&packet,now)) return false;
    const b2wp_record_t *r=&b2w_transport.last_presentation;
    if (memcmp(&packet.pose,&r->packet.pose,sizeof(packet.pose)) ||
        packet.game_epoch!=r->packet.game_epoch || packet.weapon!=r->packet.weapon ||
        packet.selection!=r->packet.selection || (uint32_t)(now-r->source.preview_ms)>100) return false;
    *out=*r;
    if (b2w_transport.event_count) {
        const b2we_event_t *e=&b2w_transport.events[(b2w_transport.event_count-1)%B2WE_EVENTS];
        b2we_owner_t owner;
        if (!B2WE_OwnerAt(&owner,now) || memcmp(&owner,&e->owner,sizeof(owner)) ||
            (uint32_t)(now-e->completed_ms)>100) return false;
        memcpy(out->source.preview,e->anchor,sizeof(e->anchor));
        out->emission_serial=e->serial;out->emission_frame=e->frame;out->emission_gunframe=e->gunframe;
    }
    return true;
}
void B2WP_BeginView(bool requested)
{
    memset(&b2wp_view,0,sizeof(b2wp_view));b2wp_view.requested=requested;
}
void B2WP_RetireView(void) { b2wp_view.valid=false; }
// Stock Weapon_Generic activation endpoints, in the calibrated slot order.
// The hand grenade activates directly at ready16 and has no draw sequence.
static bool b2wp_draw_matrix(const void *model, const b2wm_info_t *info,
    int frame, int oldframe, float backlerp, const b2wp_record_t *record, float matrix[16])
{
    static const int last[12]={4,7,6,3,4,-1,5,4,5,3,8,8};
    if (info->key.slot>=12 || frame<0 || oldframe<0 ||
        !isfinite(backlerp) || backlerp<0 || backlerp>1) return false;
    int end=last[info->key.slot];
    if (end>=0 && (frame<=end || frame==info->ready) &&
        (oldframe<=end || oldframe==info->ready) && (frame<=end || oldframe<=end)) {
        // Keep the ready calibration fixed while the genuine stock vertices
        // draw relative to the controller. The blend to ready converges to the
        // accepted held transform without another clock or firing-pose change.
        frame=oldframe=info->ready;backlerp=0;
    }
    return B2WM_Matrix(model,&info->key,frame,oldframe,backlerp,&record->source.aim,
        record->source.preview,matrix);
}
bool B2WP_Stage(uint32_t handle, const void *model, int frame, int oldframe,
    float backlerp, const b2wp_record_t *record, uint32_t now)
{
    b2wp_record_t current;
    b2wm_info_t info;
    b2wp_view.valid=false;
    if (!b2wp_view.requested || !record || record->size!=sizeof(*record) ||
        record->version!=B2WP_VERSION ||
        !B2W_Presentation(&current) ||
        memcmp(record,&current,sizeof(current)) || handle!=record->source.handle ||
        !B2WM_Query(model,B2WM_VERSION,sizeof(info),&info) ||
        !b2wp_key_equal(&info.key,&record->source.model)) return false;
    b2wp_record_t posed=*record;
    if (!B2WM_Recoil(&record->source.aim,record->recoil,&posed.source.aim)) return false;
    if (info.requires_body_partition) {
        b2wm_part_t parts[3];
        unsigned state=record->grenade.state;
        if (state<B2WG_READY || state>B2WG_DETONATED ||
            !B2WM_GrenadeParts(model,&info.key,frame,oldframe,backlerp,&posed.source.aim,
                record->source.preview,state==B2WG_READY||state==B2WG_HELD,parts)) return false;
        memcpy(b2wp_view.matrix,parts[0].matrix,sizeof(b2wp_view.matrix));
    } else if (!b2wp_draw_matrix(model,&info,frame,oldframe,backlerp,
        &posed,b2wp_view.matrix)) return false;
    b2wp_view.handle=handle;b2wp_view.model=model;b2wp_view.frame=frame;
    b2wp_view.oldframe=oldframe;b2wp_view.backlerp=backlerp;b2wp_view.record=*record;
    memcpy(b2wp_view.base_matrix,b2wp_view.matrix,sizeof(b2wp_view.matrix));
    memset(b2wp_view.rebase,0,sizeof(b2wp_view.rebase));
    for (unsigned i=0;i<4;i++) b2wp_view.rebase[i*5]=1;
    b2wp_view.valid=true;return true;
}

// Re-express a consumed pose in the current admitted body frame. This never
// modifies the immutable source, command, packet, emission event or animation.
static void b2wp_transform_matrix(const float transform[16], const float source[16], float out[16])
{
    float result[16]={0};
    for (unsigned col=0;col<4;col++) for (unsigned row=0;row<4;row++)
        for (unsigned k=0;k<4;k++) result[col*4+row]+=transform[k*4+row]*source[col*4+k];
    memcpy(out,result,sizeof(result));
}
void B2WP_DisplayBegin(bool requested)
{
    // The natural scene/crosshair retains the immutable command base matrix.
    // Reset even for a held scene so an earlier B matrix cannot leak into A.
    if (b2wp_view.display_used && b2wp_view.valid)
        b2wp_transform_matrix(b2wp_view.rebase,b2wp_view.base_matrix,b2wp_view.matrix);
    b2wp_view.display_mode=requested;
    b2wp_view.display_used=b2wp_view.display_decided=false;
    b2wp_view.display_time=0;b2wp_view.display_capture_ms=0;
}
bool B2WP_DisplayApply(const b2wp_record_t *owner, const b2w_pose_t *aim,
    const float preview[3], int64_t eye_time, uint32_t now)
{
    if (!b2wp_view.display_mode || b2wp_view.display_decided) return false;
    b2wp_view.display_decided=true;
    b2wm_info_t info;
    if (!owner || !aim || !preview || !B2WV_Held(owner) ||
        !B2WP_FrameReady(now) || !b2wp_view.valid ||
        memcmp(owner,&b2wp_view.record,sizeof(*owner)) ||
        eye_time<=0 || aim->pose_time!=eye_time ||
        aim->hand!=owner->source.aim.hand ||
        !B2W_PoseCurrent(aim,&owner->source.aim.epochs,now) ||
        !finite_values(preview,3) ||
        !B2WM_Query(b2wp_view.model,B2WM_VERSION,sizeof(info),&info) ||
        info.requires_body_partition || !b2wp_key_equal(&info.key,&owner->source.model)) return false;
    b2wp_record_t posed=*owner;float matrix[16];
    if (!B2WM_Recoil(aim,owner->recoil,&posed.source.aim)) return false;
    memcpy(posed.source.preview,preview,sizeof(posed.source.preview));
    if (!b2wp_draw_matrix(b2wp_view.model,&info,b2wp_view.frame,
        b2wp_view.oldframe,b2wp_view.backlerp,&posed,matrix)) return false;
    // Aim/preview are already in this frame's body space: do not rebase twice.
    memcpy(b2wp_view.matrix,matrix,sizeof(matrix));
    b2wp_view.display_time=aim->pose_time;b2wp_view.display_capture_ms=aim->capture_ms;
    b2wp_view.display_used=true;return true;
}

// Copy only the final admitted transform. No counter, timestamp or state mutation.
bool B2WP_CopyVisual(uint32_t handle, const void *model, int frame, int oldframe,
    float backlerp, int64_t eye_time, uint32_t now, b2wv_visual_t *out)
{
    if (!out) return false;
    memset(out,0,sizeof(*out));
    b2wp_record_t current;b2wm_info_t info;
    if (eye_time<=0 || !b2wp_view.requested || !b2wp_view.valid ||
        !B2W_Presentation(&current) || memcmp(&current,&b2wp_view.record,sizeof(current)) ||
        (uint32_t)(now-current.source.preview_ms)>100 ||
        handle!=b2wp_view.handle || model!=b2wp_view.model ||
        frame!=b2wp_view.frame || oldframe!=b2wp_view.oldframe ||
        backlerp!=b2wp_view.backlerp || !finite_values(b2wp_view.matrix,16) ||
        !B2WM_Query(model,B2WM_VERSION,sizeof(info),&info) ||
        !b2wp_key_equal(&info.key,&current.source.model)) return false;
    if (b2wp_view.display_used && (!b2wp_view.display_mode ||
        b2wp_view.display_time!=eye_time ||
        (uint32_t)(now-b2wp_view.display_capture_ms)>100)) return false;
    out->owner=current;out->handle=handle;out->model=model;
    out->frame=frame;out->oldframe=oldframe;out->backlerp=backlerp;
    out->eye_time=eye_time;out->display_used=b2wp_view.display_used;
    memcpy(out->matrix,b2wp_view.matrix,sizeof(out->matrix));
    return true;
}

bool B2WP_ReadSceneMatrix(uint32_t handle, const void *model, int frame, int oldframe,
    float backlerp, const float origin[3], const float angles[3], uint32_t now, float matrix[16])
{
    b2wp_record_t current;b2wm_info_t info;
    if (!matrix || !origin || !angles || !b2wp_view.requested || !b2wp_view.valid ||
        !B2W_Presentation(&current) || memcmp(&current,&b2wp_view.record,sizeof(current)) ||
        (uint32_t)(now-current.source.preview_ms)>100 ||
        handle!=b2wp_view.handle || model!=b2wp_view.model || frame!=b2wp_view.frame ||
        oldframe!=b2wp_view.oldframe || backlerp!=b2wp_view.backlerp ||
        !B2WM_Query(model,B2WM_VERSION,sizeof(info),&info) ||
        !b2wp_key_equal(&info.key,&current.source.model)) return false;
    const b2wp_source_t *s=&current.source;
    const float zero[3]={0},q[4]={0,0,0,1},fov[4]={-.5f,.5f,.5f,-.5f};
    b2_view_t before,after;
    if (!B2_BuildView(zero,q,fov,s->body_origin,s->body_angles,1,&before) ||
        !B2_BuildView(zero,q,fov,origin,angles,1,&after)) return false;
    float transform[16]={0};transform[15]=1;
    for (unsigned row=0;row<3;row++) {
        for (unsigned col=0;col<3;col++) for (unsigned k=0;k<3;k++)
            transform[col*4+row]+=after.invV[k*4+row]*before.invV[k*4+col];
        transform[12+row]=origin[row];
        for (unsigned col=0;col<3;col++) transform[12+row]-=transform[col*4+row]*s->body_origin[col];
    }
    // Never read the prior scene's rebase or mutate staged draw/firing state.
    b2wp_transform_matrix(transform,b2wp_view.base_matrix,matrix);
    return true;
}

bool B2WP_RebaseView(const float origin[3], const float angles[3], uint32_t now, float muzzle[3])
{
    if (!muzzle || !B2WP_FrameReady(now) || !b2wp_view.requested || !b2wp_view.valid) return false;
    const b2wp_source_t *s=&b2wp_view.record.source;
    const float zero[3]={0},q[4]={0,0,0,1},fov[4]={-.5f,.5f,.5f,-.5f};
    b2_view_t before,after;
    if (!B2_BuildView(zero,q,fov,s->body_origin,s->body_angles,1,&before) ||
        !B2_BuildView(zero,q,fov,origin,angles,1,&after)) { b2wp_view.valid=false;return false; }
    float transform[16]={0};transform[15]=1;
    for (unsigned row=0;row<3;row++) {
        for (unsigned col=0;col<3;col++) for (unsigned k=0;k<3;k++)
            transform[col*4+row]+=after.invV[k*4+row]*before.invV[k*4+col];
        transform[12+row]=origin[row];
        for (unsigned col=0;col<3;col++) transform[12+row]-=transform[col*4+row]*s->body_origin[col];
        muzzle[row]=transform[12+row];
        for (unsigned col=0;col<3;col++) muzzle[row]+=transform[col*4+row]*s->preview[col];
    }
    // Start from the immutable staged matrix each time; duplicate roles cannot
    // accumulate movement or rotation. Grenade partitions share this transform.
    b2wp_transform_matrix(transform,b2wp_view.base_matrix,b2wp_view.matrix);
    memcpy(b2wp_view.rebase,transform,sizeof(transform));
    return true;
}

bool B2WP_ViewRequested(void) { return b2wp_view.requested; }
bool B2WP_FrameReady(uint32_t now)
{
    b2wp_record_t current;
    if (!b2wp_view.requested) return true;
    if (!b2wp_view.valid ||
        !B2W_Presentation(&current) ||
        memcmp(&current,&b2wp_view.record,sizeof(current))) {
        b2wp_view.valid=false;return false;
    }
    return true;
}
bool B2WP_ViewMatrix(uint32_t handle, const void *model, int frame, int oldframe,
    float backlerp, float matrix[16])
{
    b2wm_info_t info;
    if (!matrix || !b2wp_view.requested || !b2wp_view.valid || handle!=b2wp_view.handle ||
        model!=b2wp_view.model || frame!=b2wp_view.frame || oldframe!=b2wp_view.oldframe ||
        backlerp!=b2wp_view.backlerp || !B2WM_Query(model,B2WM_VERSION,sizeof(info),&info) ||
        !b2wp_key_equal(&info.key,&b2wp_view.record.source.model)) return false;
    memcpy(matrix,b2wp_view.matrix,sizeof(b2wp_view.matrix));
    if (b2wp_observing && b2wp_observed_reads<UINT32_MAX) ++b2wp_observed_reads;
    return true;
}
static void b2wp_scale_grenade_draw(float matrix[16],const float anchor[3])
{
    for (unsigned row=0;row<3;row++) {
        for (unsigned col=0;col<3;col++) matrix[col*4+row]*=.80f;
        matrix[12+row]=anchor[row]+.80f*(matrix[12+row]-anchor[row]);
    }
}
bool B2WP_ViewPart(uint32_t handle, const void *model, int frame, int oldframe,
    float backlerp, unsigned id, b2wm_part_t *out)
{
    float matrix[16];b2wm_part_t parts[3];
    if (!out) return false;
    memset(out,0,sizeof(*out));
    if (id>=3 || b2wp_view.record.source.model.slot!=5 ||
        !B2WP_ViewMatrix(handle,model,frame,oldframe,backlerp,matrix)) return false;
    b2w_pose_t posed;
    if (!B2WM_Recoil(&b2wp_view.record.source.aim,b2wp_view.record.recoil,&posed)) return false;
    unsigned state=b2wp_view.record.grenade.state;
    if (state<B2WG_READY || state>B2WG_DETONATED ||
        !B2WM_GrenadeParts(model,&b2wp_view.record.source.model,frame,oldframe,backlerp,
            &posed,b2wp_view.record.source.preview,
            state==B2WG_READY||state==B2WG_HELD,parts)) return false;
    *out=parts[id];b2wp_transform_matrix(b2wp_view.rebase,parts[id].matrix,out->matrix);
    // All three visual partitions share the corrected hand anchor. Scale only
    // returned draw matrices, never staged pose, muzzle, collision or emission.
    float anchor[3];
    for (unsigned row=0;row<3;row++) {
        anchor[row]=b2wp_view.rebase[12+row];
        for (unsigned col=0;col<3;col++)
            anchor[row]+=b2wp_view.rebase[col*4+row]*b2wp_view.record.source.preview[col];
    }
    b2wp_scale_grenade_draw(out->matrix,anchor);
    return true;
}
bool B2WP_LeftHanded(void) { return b2wp_view.requested && b2wp_view.valid && b2wp_view.record.source.aim.hand==0; }
bool B2WP_HistoryMatches(void)
{
    const b2wp_view_t *a=&b2wp_view,*b=&b2wp_committed;
    if (!b2wp_committed_valid) return !a->requested;
    if (a->requested!=b->requested || a->valid!=b->valid) return false;
    if (!B2WV_Continuity(a->display_mode,a->display_used,b->display_mode,b->display_used)) return false;
    if (!a->requested || !a->valid) return true;
    return a->record.grenade.cycle==b->record.grenade.cycle &&
        a->record.grenade.state==b->record.grenade.state &&
        a->handle==b->handle && a->model==b->model &&
        b2wp_key_equal(&a->record.source.model,&b->record.source.model) &&
        a->record.packet.game_epoch==b->record.packet.game_epoch &&
        a->record.source.aim.hand==b->record.source.aim.hand &&
        B2W_EpochsEqual(&a->record.source.aim.epochs,&b->record.source.aim.epochs);
}
void B2WP_Commit(bool submitted)
{
    if (submitted) { b2wp_committed=b2wp_view;b2wp_committed_valid=true; }
}
