#include "player_clock.h"

void player_clock_set(player_clock_t *c, uint32_t pos_ms, uint32_t dur_ms, bool playing, uint32_t now_ms)
{
    if (dur_ms > 0 && pos_ms > dur_ms) pos_ms = dur_ms;
    c->pos_ms_at_packet = pos_ms;
    c->packet_tick_ms = now_ms;
    c->dur_ms = dur_ms;
    c->playing = playing;
}

uint32_t player_clock_pos_ms(const player_clock_t *c, uint32_t now_ms)
{
    uint64_t pos = c->pos_ms_at_packet;
    if (c->playing) pos += (uint32_t)(now_ms - c->packet_tick_ms);
    if (c->dur_ms > 0 && pos > c->dur_ms) pos = c->dur_ms;
    return pos > UINT32_MAX ? UINT32_MAX : (uint32_t)pos;
}
