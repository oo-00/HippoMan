/* mm1_weapons.inc — Mega Man's MM1 weapons (docs/MM1_PORT_PLAN.md M5).
 *
 * NOT a lift of MM2.  MM1's weapon code (engine/weapons.asm,
 * engine/weapons_collision.asm, home/collision.asm), transcribed onto the MM1
 * object runtime: Mega Man's weapon objects are MM1 slots 2-15, as in MM1.
 * They run in MM1 stages and, weapons only, in MM2 stages too.  Port weapon
 * ids 12-18 are MM1's zcurrent_weapon 1-7 (m1_player_weapon).
 *
 * Mega Man as this code sees him is MM1's slot 0: o->flag[0] (facing), and
 * o->ptr[0] (pose: $09 jumping, $15/$17 on a ladder), mirrored from MM2's
 * player each frame; o->wpad is the held pad in MM1's bit order (B = $02).
 * What the code writes to Mega Man (o->t[0] = $1F: the shoot pose;
 * o->wheavy: the heavy throw) is turned into MM2's poses by the caller.
 *
 * #included into mm1_objects.inc. */

#define M1_B5_CONSUME_FRAC   0xA8D8u  /* [w-1] uses per charge            */
#define M1_B5_CONSUME        0xA8DFu  /* [w-1] energy per charge          */
#define M1_B5_FIRE_STORM_Y   0xA4FAu  /* [8] shield orbit                 */
#define M1_B5_FIRE_STORM_X   0xA502u
#define M1_B5_FIRE_STORM_S   0xA50Au
#define M1_B5_THUNDER_X      0xA5A9u  /* [ptr-$62] leap                   */
#define M1_B5_THUNDER_Y      0xA5B1u
#define M1_B5_THUNDER_P      0xA5B9u
#define M1_B7_THUNDER_RECOIL 0xC824u  /* ysf[5], ys[5], xs|xsf[5]         */
#define M1_B7_EXPL_XSF       0xF88Au  /* [12] explosion pieces            */
#define M1_B7_EXPL_XS        0xF896u
#define M1_B7_EXPL_YSF       0xF8A2u
#define M1_B7_EXPL_YS        0xF8AEu
#define M1_B7_EXPL_FLAG      0xF8BAu

#define M1_B5_HOLD_GUTS      0xA888u  /* [stage] the lifted block's pointer   */
#define M1_B7_SA_PROBE_X     0xF78Bu  /* 2 x (dx, dscreen): left, right      */
#define M1_B7_FRAG_X         0xF826u  /* [4] block fragments                 */
#define M1_B7_FRAG_Y         0xF82Au
#define M1_B7_FRAG_XS        0xF82Eu
#define M1_B7_FRAG_YS        0xF832u
#define M1_B7_FRAG_PTR       0xF836u  /* [stage]                             */

#define M1S_THROW_BOULDER 0x17u
#define M1S_ICE_SLASHER   0x2Au
#define M1S_FIRE_STORM    0x2Eu
#define M1S_THUNDER_BEAM  0x1Eu
#define M1S_MAGNET_BEAM   0x13u
#define M1S_ENEMY_HIT_W   0x1Bu

/* _set_weapon_attributes 5:A913: row `row` of 5:A999 into slot x, placed on
 * Mega Man.  Returns 1 (and writes nothing) if the slot is in use. */
static uint8_t m1_set_wattr(Mm1ObjState *o, uint8_t row, uint8_t x)
{
    uint16_t a = (uint16_t)(M1_B5_WEAPON_ATTRS + row * 9u), px;
    uint8_t right = (uint8_t)(o->flag[0] & M1F_RIGHT), y;
    if (o->y[x] != 0xF8u) { return 1u; }
    o->ptr[x] = m1rd(5u, a);
    o->fst[x] = m1rd(5u, (uint16_t)(a + 1u));
    o->flag[x] = (uint8_t)(right | m1rd(5u, (uint16_t)(a + 2u)));
    o->frozen[x] = o->t[x] = o->xf[x] = o->yf[x] = 0u;
    o->ysf[x] = m1rd(5u, (uint16_t)(a + 3u));
    o->ys[x]  = m1rd(5u, (uint16_t)(a + 4u));
    o->xsf[x] = m1rd(5u, (uint16_t)(a + 5u));
    o->xs[x]  = m1rd(5u, (uint16_t)(a + 6u));
    y = (uint8_t)(o->y[0] + m1rd(5u, (uint16_t)(a + 7u)));
    o->y[x] = (y == 0xF8u) ? 0xF9u : y;
    px = (uint16_t)((o->screen[0] << 8) | o->x[0]);
    px = right ? (uint16_t)(px + m1rd(5u, (uint16_t)(a + 8u)))
               : (uint16_t)(px - m1rd(5u, (uint16_t)(a + 8u)));
    o->x[x] = (uint8_t)px;  o->screen[x] = (uint8_t)(px >> 8);
    return 0u;
}

/* _calc_weapon_consume 5:A8C0: MM1 weapon w's energy (the port's byte for
 * id w + 11).  No clamp, as in MM1. */
static void m1_calc_consume(MM2FrameState *frame, uint8_t w)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t *e = mm2_wpn_energy(frame, (uint8_t)(w + 11u));
    o->wfrac[w - 1u]++;
    if (o->wfrac[w - 1u] != m1rd(5u, (uint16_t)(M1_B5_CONSUME_FRAC + w - 1u))) { return; }
    o->wfrac[w - 1u] = 0u;
    if (e != NULL) { *e = (uint8_t)(*e - m1rd(5u, (uint16_t)(M1_B5_CONSUME + w - 1u))); }
}

/* _weapons_trajectory 5:A709: every weapon slot (2-15) empty -> none out. */
static void m1_weapons_trajectory(Mm1ObjState *o)
{
    uint8_t s;
    for (s = 2u; s < 0x10u; ++s) { if (o->y[s] != 0xF8u) { return; } }
    o->wfiring = 0u;
    o->wtimer = 0u;
}

/* _use_weapons_heavily 5:A8E6: the heavy throw pose (MM1 writes Mega Man's
 * own state; the port keeps the request for MM2's pose). */
static void m1_use_heavily(Mm1ObjState *o)
{
    if (o->ptr[0] == 0x09u) { o->t[0] = 0u; return; }
    if (o->ptr[0] == 0x15u || o->ptr[0] == 0x17u) { o->t[0] = 0x1Fu; return; }
    o->wheavy = 1u;
}

/* _use_weapons_heavily_common 5:A7AF: 1 = MM1 pops the caller (no throw). */
static uint8_t m1_use_heavily_common(MM2FrameState *frame, uint8_t w, uint8_t row)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->wfiring != 0u) { return 1u; }
    o->wfiring = (uint8_t)(w | 0xC0u);
    if (m1_set_wattr(o, row, 5u)) { return 1u; }
    o->wtimer = 0u;
    m1_use_heavily(o);
    return 0u;
}

static uint8_t m1_aim(Mm1ObjState *o, uint8_t x, uint8_t z00, uint8_t z01,
                      uint8_t z02, uint8_t z03, uint8_t c);

/* _use_weapons 5:A71E, weapon w (1-7), on a new B press with its energy
 * not 0 (the caller's gate). */
static void m1_super_arm_use(MM2FrameState *frame, MM2ResetNmiState *nmi);

static void m1_use_weapon(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t w)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t row, x;
    switch (w) {
    case 1u:                                   /* _use_rolling_cutter 5:A76D */
        if (m1_use_heavily_common(frame, w, 0x0Eu)) { return; }
        o->wysf = 0x80u;  o->wys = 0x02u;
        mm1_track_push(frame, M1S_ROLLING_CUTTER);
        m1_calc_consume(frame, w);
        return;
    case 2u:                                   /* _use_ice_slasher 5:A784 */
        o->wfiring = (uint8_t)(w | 0xC0u);
        if (m1_set_wattr(o, 0x05u, 5u)) { return; }
        o->t[0] = 0x1Fu;
        mm1_track_push(frame, M1S_ICE_SLASHER);
        m1_calc_consume(frame, w);
        return;
    case 3u:                                   /* _use_hyper_bomb 5:A7A1 */
        if (m1_use_heavily_common(frame, w, 0x0Du)) { return; }
        o->hbys = 0x03u;
        m1_calc_consume(frame, w);
        /* ... and falls into _use_weapons_heavily_common again, which pops
         * _run_megaman_on_stage: Mega Man skips the rest of this frame's
         * update (not modelled: MM2 moves its player). */
        return;
    case 4u:                                   /* _use_fire_storm 5:A7CD */
        o->wfiring = (uint8_t)(w | 0xC0u);
        if (m1_set_wattr(o, 0x00u, 5u)) { o->t[0] = 0u; return; }
        (void)m1_set_wattr(o, 0x01u, 6u);
        o->t[0] = 0x1Fu;
        o->wtimer = 0u;
        mm1_track_push(frame, M1S_FIRE_STORM);
        m1_calc_consume(frame, w);
        return;
    case 5u:                                   /* _use_thunder_beam 5:A7FA */
        if (o->wfiring != 0u) { return; }
        o->wfiring = (uint8_t)(w | 0xC0u);
        for (row = 0x06u; row < 0x0Du; ++row) { (void)m1_set_wattr(o, row, (uint8_t)(row - 1u)); }
        o->wtimer = 0u;
        o->t[0] = 0x1Fu;
        mm1_track_push(frame, M1S_THUNDER_BEAM);
        m1_calc_consume(frame, w);
        return;
    case 6u:                                   /* _use_super_arm 5:A827 */
        m1_super_arm_use(frame, nmi);
        return;
    case 7u:                                   /* _use_magnet_beam 5:A893 */
        for (x = 5u; x < 0x0Au; ++x) { if (o->mtim[x] == 0u) { break; } }
        if (x == 0x0Au) { return; }
        o->mlen[0] = x;
        (void)m1_set_wattr(o, 0x0Fu, x);
        o->mlen[x] = o->mfs[x] = 0u;
        o->mtim[x] = 0x9Cu;
        o->wfiring = (uint8_t)(w | 0xC0u);
        mm1_track_push(frame, M1S_MAGNET_BEAM);
        m1_calc_consume(frame, w);
        return;
    default:
        return;
    }
}

/* _rolling_cutter_trajectory 5:A393: 42 frames rising along the throw, then
 * home on Mega Man, faster every frame, until caught. */
static void m1_cutter_trajectory(Mm1ObjState *o)
{
    uint8_t heavy = (uint8_t)(o->wtimer < 0x0Fu &&
                              (o->ptr[0] == 0x09u || o->ptr[0] == 0x15u || o->ptr[0] == 0x17u));
    if (heavy) { o->ptr[0] = 0x6Fu; }
    else { o->t[0] = 0u; }
    if (!heavy && o->wtimer >= 0x2Au) {                   /* @rolling_back */
        uint16_t me = (uint16_t)((o->screen[0] << 8) | o->x[0]);
        uint16_t cu = (uint16_t)((o->screen[5] << 8) | o->x[5]);
        uint8_t z02 = (uint8_t)(me - cu), z03;
        uint16_t v;
        if (o->wtimer == 0x2Au) { o->wxsf = 0x80u;  o->wxs = 0x02u;  o->wtimer++; }
        o->flag[5] &= (uint8_t)~M1F_RIGHT;
        if (me >= cu) { o->flag[5] |= M1F_RIGHT; } else { z02 = (uint8_t)(0u - z02); }
        v = (uint16_t)(((o->wxs << 8) | o->wxsf) + 0x08u);
        o->wxs = (uint8_t)(v >> 8);  o->wxsf = (uint8_t)v;
        z03 = m1_aim(o, 5u, o->wxsf, o->wxs, z02, (uint8_t)(o->y[5] - o->y[0]),
                     (uint8_t)(o->y[5] >= o->y[0]));
        if (z03 < 0x0Cu && z02 < 0x0Cu) {                 /* caught */
            o->y[5] = 0xF8u;
            o->wfiring = 0u;
            return;
        }
        if ((o->wys | o->wysf) != 0u) {                   /* a fading drop */
            v = (uint16_t)(((o->wys << 8) | o->wysf) - 0x20u);
            o->wys = (uint8_t)(v >> 8);  o->wysf = (uint8_t)v;
            v = (uint16_t)(((o->ys[5] << 8) | o->ysf[5]) - v);
            o->ys[5] = (uint8_t)(v >> 8);  o->ysf[5] = (uint8_t)v;
        }
        m1_weapons_trajectory(o);
        return;
    }
    if (!heavy) { m1_weapons_trajectory(o); }
    o->wtimer++;
    {
        uint16_t v = (uint16_t)(((o->ys[5] << 8) | o->ysf[5]) - 0x1Au);
        o->ys[5] = (uint8_t)(v >> 8);  o->ysf[5] = (uint8_t)v;
    }
}

/* _hyper_bomb_trajectory 5:A465: 146 frames of bomb, then 12 pieces from
 * slots 2-13 flying out, gone at frame $A0. */
static void m1_bomb_trajectory(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->wtimer++;
    if (o->wtimer < 0x0Fu &&
        (o->ptr[0] == 0x09u || o->ptr[0] == 0x15u || o->ptr[0] == 0x17u)) {
        o->ptr[0] = 0x6Fu;
        return;
    }
    o->t[0] = 0u;
    if (o->wtimer < 0x92u) { m1_weapons_trajectory(o); return; }
    if (o->wtimer == 0x92u) {                            /* explode */
        uint8_t x, i = 0x0Bu;
        for (x = 2u; x <= 0x0Du; ++x, --i) {             /* _create_explosion_object */
            o->y[x] = o->y[5];  o->x[x] = o->x[5];  o->screen[x] = o->screen[5];
            o->ptr[x] = 0x5Fu;
            o->xsf[x] = m1rd(7u, (uint16_t)(M1_B7_EXPL_XSF + i));
            o->xs[x]  = m1rd(7u, (uint16_t)(M1_B7_EXPL_XS + i));
            o->ysf[x] = m1rd(7u, (uint16_t)(M1_B7_EXPL_YSF + i));
            o->ys[x]  = m1rd(7u, (uint16_t)(M1_B7_EXPL_YS + i));
            o->flag[x] = m1rd(7u, (uint16_t)(M1_B7_EXPL_FLAG + i));
            o->fst[x] = 0x10u;
            o->frozen[x] = o->t[x] = 0u;
        }
        mm1_track_push(frame, M1S_EXPLOSION);
        m1_weapons_trajectory(o);
        return;
    }
    if (o->wtimer == 0xA0u) {
        uint8_t x;
        for (x = 2u; x < 0x10u; ++x) { o->y[x] = 0xF8u; }
        o->wfiring = 0u;
        return;
    }
    m1_weapons_trajectory(o);
}

/* _fire_storm_trajectory 5:A4C7: the shield (slot 6) orbits Mega Man one
 * 45-degree step a frame for 31 frames; the shot flies on its own. */
static void m1_fire_trajectory(Mm1ObjState *o)
{
    uint8_t k;
    uint16_t v;
    o->wtimer++;
    if (o->wtimer == 0x20u) { o->y[6] = 0xF8u;  o->wfiring = 0u;  return; }
    k = (uint8_t)(o->wtimer & 7u);
    o->y[6] = (uint8_t)(o->y[0] + m1rd(5u, (uint16_t)(M1_B5_FIRE_STORM_Y + k)));
    v = (uint16_t)(o->x[0] + m1rd(5u, (uint16_t)(M1_B5_FIRE_STORM_X + k)));
    o->x[6] = (uint8_t)v;
    o->screen[6] = (uint8_t)(o->screen[0] + m1rd(5u, (uint16_t)(M1_B5_FIRE_STORM_S + k)) + (v >> 8));
}

/* ── Guts blocks: lifted (Super Arm), broken (Super Arm, Thunder Beam) ───── */

/* _super_arm_thunder_beam_special_blockset_collision_common 7:F7B5: four
 * fragments from the block at (z01:z00, z03), flying the way slot 5 faces;
 * slots 9-15 go. */
static void m1_block_fragments(MM2FrameState *frame, uint8_t z00, uint8_t z01, uint8_t z03)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t z02 = (uint8_t)((o->flag[5] & M1F_RIGHT) | M1F_SHOOTABLE), k, x;
    int stage = m1_stage(frame);
    for (k = 0u, x = 5u; x < 9u; ++k, ++x) {             /* _special_blockset_fragment */
        uint16_t v = (uint16_t)(z00 + m1rd(7u, (uint16_t)(M1_B7_FRAG_X + k)));
        o->x[x] = (uint8_t)v;
        o->screen[x] = (uint8_t)(z01 + (v >> 8));
        o->y[x] = (uint8_t)(z03 + m1rd(7u, (uint16_t)(M1_B7_FRAG_Y + k)));
        o->xs[x] = m1rd(7u, (uint16_t)(M1_B7_FRAG_XS + k));
        o->ys[x] = m1rd(7u, (uint16_t)(M1_B7_FRAG_YS + k));
        o->flag[x] = z02;
        o->ptr[x] = m1rd(7u, (uint16_t)(M1_B7_FRAG_PTR + (stage < 0 ? 0 : stage)));
        o->xsf[x] = o->ysf[x] = o->fst[x] = o->t[x] = o->frozen[x] = 0u;
    }
    for (x = 9u; x < 0x10u; ++x) { o->y[x] = 0xF8u; }
    mm1_track_push(frame, M1S_THROW_BOULDER);
}

/* _super_arm_collision_common 5:A335: the thrown block in slot s breaks. */
static void m1_super_arm_break(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint16_t v = (uint16_t)(((o->screen[s] << 8) | o->x[s]) - 0x10u);
    m1_block_fragments(frame, (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(o->y[s] - 0x10u));
    if (o->wtimer < 0x10u) { o->wtimer = 0x1Fu; }
}

/* _super_arm_special_blockset_collision 7:F6FD: while Super Arm is equipped
 * and nothing is out, the Guts block Mega Man faces blinks (slot 5 laid over
 * it, 4 frames on, 4 off); zsuper_arm_block_index names it. */
static void m1_super_arm_highlight(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    const uint8_t *t = m1_sbt(frame);
    uint8_t k = (o->flag[0] & M1F_RIGHT) ? 2u : 0u, rec = 0u;
    uint16_t v;
    if (o->wfiring != 0u) { return; }
    v = (uint16_t)(o->x[0] + m1rd(7u, (uint16_t)(M1_B7_SA_PROBE_X + k)));
    if (m1_sblk_collision(frame,
                          (uint8_t)(o->screen[0] + m1rd(7u, (uint16_t)(M1_B7_SA_PROBE_X + k + 1u)) + (v >> 8)),
                          (uint8_t)v, o->y[0], 1u, &rec) == 0x82u && t != NULL) {
        o->sablk = rec;
        if (nmi->znmi_frame & 4u) { o->y[5] = 0xF8u; return; }
        (void)m1_set_wattr(o, 0x02u, 5u);
        o->x[5] = (uint8_t)(t[1u + rec + 2u] + 0x10u);
        o->y[5] = (uint8_t)(t[1u + rec + 3u] + 0x0Fu);
        o->ptr[5] = 0x6Cu;
        o->flag[5] &= (uint8_t)~(M1F_MAP | M1F_RIGHT);
        return;
    }
    if (o->sablk == 0xFFu) { return; }
    o->sablk = 0xFFu;
    o->y[5] = 0xF8u;
}

/* _use_super_arm 5:A827: lift the highlighted block off the map; a second B
 * throws it (2 energy). */
static void m1_super_arm_use(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame);
    uint8_t hold = m1rd(5u, (uint16_t)(M1_B5_HOLD_GUTS + (stage < 0 ? 0 : stage)));
    if (o->wfiring & 0x40u) {                            /* holding: throw */
        if (o->wtimer >= 0x10u) { return; }
        o->y[5] = 0xF8u;
        (void)m1_set_wattr(o, 0x03u, 5u);
        o->wtimer = 0x10u;
        m1_use_heavily(o);
        o->ptr[5] = hold;
        m1_calc_consume(frame, 6u);
        return;
    }
    if (o->sablk == 0xFFu) { o->t[0] = 0u; return; }
    o->wfiring = 0x86u;
    o->wtimer = 0u;
    m1_sblk_remove(frame, nmi, o->sablk);
    o->y[5] = 0xF8u;
    (void)m1_set_wattr(o, 0x02u, 5u);
    o->ptr[5] = hold;
}

/* _super_arm_trajectory 5:A5C1: the block rides on Mega Man's head, arms up,
 * until thrown. */
static void m1_super_arm_trajectory(Mm1ObjState *o)
{
    if (o->wtimer == 0u) { o->wtimer = 1u; return; }
    if (o->wtimer < 0x10u) {
        o->t[0] = (o->ptr[0] == 0x12u || o->ptr[0] == 0x13u) ? 0u : 0x2Fu;
        o->flag[5] = (uint8_t)((o->flag[0] & M1F_RIGHT) | M1F_SHOOTABLE | M1F_INVISIBLE);
        o->screen[5] = o->screen[0];
        o->x[5] = o->x[0];
        o->y[5] = (uint8_t)(o->y[0] - 0x1Au);
        o->ysf[5] = o->ys[5] = 0u;
        return;
    }
    if (o->ptr[0] == 0x09u && o->wtimer != 0x1Fu) { o->wtimer++;  o->ptr[0] = 0x6Fu; }
    m1_weapons_trajectory(o);
}

/* _thunder_beam_special_blockset_collision 7:F78F: a bolt part touched a
 * Guts block: it goes (removed, redrawn), in four fragments; the rest of the
 * bolt vanishes. */
static void m1_thunder_break(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t rec)
{
    Mm1ObjState *o = &frame->mm1obj;
    const uint8_t *t = m1_sbt(frame);
    o->wtimer = 0xFFu;
    m1_sblk_remove(frame, nmi, rec);
    m1_block_fragments(frame, t[1u + rec + 2u], t[1u + rec + 1u], t[1u + rec + 3u]);
}

/* _thunder_beam_trajectory 5:A512: each bolt piece leaps a piece-length
 * forward every time its animation wraps. */
static void m1_thunder_trajectory(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x;
    if (o->wtimer != 0xFFu && o->wtimer != 0xFEu) {
        for (x = 5u; x < 0x0Au; ++x) {
            uint8_t i;
            uint16_t px;
            if (o->fst[x] != 0u || o->y[x] == 0xF8u) { continue; }
            i = (uint8_t)(o->ptr[x] - 0x62u);
            o->ptr[x] = m1rd(5u, (uint16_t)(M1_B5_THUNDER_P + i));
            o->y[x] = (uint8_t)(o->y[x] + m1rd(5u, (uint16_t)(M1_B5_THUNDER_Y + i)));
            px = (uint16_t)((o->screen[x] << 8) | o->x[x]);
            px = (o->flag[x] & M1F_RIGHT) ? (uint16_t)(px + m1rd(5u, (uint16_t)(M1_B5_THUNDER_X + i)))
                                          : (uint16_t)(px - m1rd(5u, (uint16_t)(M1_B5_THUNDER_X + i)));
            o->x[x] = (uint8_t)px;  o->screen[x] = (uint8_t)(px >> 8);
        }
        /* The Guts-block probe (5:A57D): half the parts a frame. */
        for (x = (uint8_t)(5u + (nmi->znmi_frame & 1u)); x < 0x0Cu; x = (uint8_t)(x + 2u)) {
            uint8_t rec = 0u;
            if (o->y[x] == 0xF8u) { continue; }
            if (m1_sblk_collision(frame, o->screen[x], o->x[x], o->y[x], 1u, &rec) == 0x82u) {
                m1_thunder_break(frame, nmi, rec);
                return;
            }
        }
    }
    m1_weapons_trajectory(o);
}

/* _magnet_beam_trajectory 5:A620: the growing beam follows Mega Man while B
 * is held, up to a wall; every beam is one object redrawn a segment a frame;
 * each lasts $9C frames once let go. */
static void m1_magnet_trajectory(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x = o->mlen[0];
    if (x != 0u) {
        if ((o->wpad & 0x02u) == 0u) {
            o->mlen[0] = 0u;
        } else {
            uint8_t a, c;
            uint16_t px, d;
            o->t[0] = 0x1Fu;
            a = o->mlen[x];
            if (a != 0x41u) { o->mlen[x]++; }
            c = (uint8_t)((a << 1) + 0x10u);
            if ((c & 7u) == 0u) { c = (uint8_t)(c + 8u); }
            o->flag[x] = (uint8_t)(o->flag[0] & M1F_RIGHT);
            px = (uint16_t)((o->screen[0] << 8) | o->x[0]);
            px = o->flag[x] ? (uint16_t)(px + c) : (uint16_t)(px - c);
            o->mx[x] = (uint8_t)px;  o->mscr[x] = (uint8_t)(px >> 8);
            o->my[x] = o->y[0];
            /* _magnet_beam_object_collision 7:F6BC: the tip against the map */
            d = (uint16_t)((((o->mlen[x] & 0x7Cu) << 1) + 8u) | 2u);
            px = (uint16_t)((o->mscr[x] << 8) | o->mx[x]);
            px = o->flag[x] ? (uint16_t)(px + d) : (uint16_t)(px - d);
            if (m1_tile(frame, 5u, (uint8_t)(px >> 8), (uint8_t)px, o->my[x]) == M1T_BLOCK) {
                o->mlen[0] = 0u;
            }
        }
    }
    for (x = 5u; x < 0x10u; ++x) {
        uint8_t l2, f;
        uint16_t px;
        if (x != o->mlen[0]) {
            if (o->mtim[x] == 0u) { continue; }
            if (--o->mtim[x] == 0u) { o->y[x] = 0xF8u; continue; }
        }
        l2 = (uint8_t)((o->mlen[x] & 0x7Cu) << 1);
        px = (uint16_t)(((o->mscr[x] << 8) | o->mx[x]) - (uint8_t)(l2 + 8u));
        f = o->mfs[x];
        if ((uint8_t)(f << 3) == l2) { o->mfs[x] = 0u; } else { o->mfs[x]++; }
        px = (uint16_t)(px + (uint8_t)(((uint8_t)(f << 4)) | 8u));
        o->x[x] = (uint8_t)px;  o->screen[x] = (uint8_t)(px >> 8);
        o->y[x] = o->my[x];
    }
    for (x = 5u; x < 0x10u; ++x) { if (o->mtim[x] != 0u) { return; } }
    o->wfiring = 0u;
}

/* _run_weapons_trajectory 5:A35C: once a frame, before the boss. */
static void m1_run_weapons_trajectory(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    if ((o->wfiring & 0x80u) == 0u) {
        if (m1_player_weapon(frame) == 6u) { m1_super_arm_highlight(frame, nmi); }
        return;
    }
    o->wfiring |= 0x40u;
    switch (m1_player_weapon(frame)) {
    case 1u: m1_cutter_trajectory(o); break;
    case 3u: m1_bomb_trajectory(frame); break;
    case 4u: m1_fire_trajectory(o); break;
    case 5u: m1_thunder_trajectory(frame, nmi); break;
    case 6u: m1_super_arm_trajectory(o); break;
    case 7u: m1_magnet_trajectory(frame); break;
    default: m1_weapons_trajectory(o); break;    /* buster, ice */
    }
}

/* ── Collision (engine/weapons_collision.asm, home/collision.asm) ─────────── */

/* _check_collide_megaman_bullet 7:C9C2 on slot s against the weapon box
 * z00..z01 x z03..z02 (camera-relative, 8-bit, MM1's own carries). */
static uint8_t m1_bullet_overlap(const MM2FrameState *frame, uint8_t s,
                                 uint8_t z00, uint8_t z01, uint8_t z02, uint8_t z03)
{
    const Mm1ObjState *o = &frame->mm1obj;
    uint8_t cx, cy, sx;
    uint16_t rel;
    if (!(o->flag[s] & M1F_SHOOTABLE) || o->y[s] == 0xF8u) { return 0u; }
    if (o->ptr[s] == 0xFFu && m1rd(7u, (uint16_t)(M1_B7_COLY + o->id[s])) != 0u) {
        cx = m1rd(7u, (uint16_t)(M1_B7_COLX + o->id[s]));
        cy = m1rd(7u, (uint16_t)(M1_B7_COLY + o->id[s]));
    } else {
        uint8_t k = (o->ptr[s] == 0xFFu) ? o->id[s] : o->ptr[s];
        cx = m1rd(7u, (uint16_t)(M1_B7_COLX_NON_ENEMY + k));
        cy = m1rd(7u, (uint16_t)(M1_B7_COLY_NON_ENEMY + k));
    }
    if ((uint8_t)(o->y[s] - cy) >= z02) { return 0u; }
    if ((uint8_t)(o->y[s] + cy) < z03) { return 0u; }
    rel = (uint16_t)(((o->screen[s] << 8) | o->x[s]) -
                     ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
    if ((rel >> 8) != 0u) { return 0u; }
    sx = (uint8_t)rel;
    if (sx < cx) { return 0u; }
    if ((uint8_t)(sx - cx) > z01) { return 0u; }
    if ((uint8_t)(sx + cx) < z00) { return 0u; }
    return 1u;
}

static void m1_boss_hit(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t w);

/* _check_collision 7:C8B2 for weapon slot x: the boss first, then the first
 * enemy of this frame's parity.  Returns the slot hit ($FF: none). */
static uint8_t m1_check_collision(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t x)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t cx, cy, z00, z01, z02, z03, s, hit = 0xFFu;
    if ((o->flag[x] & M1F_INVISIBLE) || o->y[x] == 0xF8u) { return 0xFFu; }
    cx = m1rd(7u, (uint16_t)(M1_B7_COLX_NON_ENEMY + o->ptr[x]));
    cy = m1rd(7u, (uint16_t)(M1_B7_COLY_NON_ENEMY + o->ptr[x]));
    z03 = (uint8_t)(o->y[x] - cy);
    z02 = (uint8_t)(z03 + (uint8_t)(cy << 1));
    z00 = (uint8_t)((uint8_t)(o->x[x] - frame->z1f_scroll_x_lo) - cx);
    z01 = (uint8_t)(z00 + (uint8_t)(cx << 1));
    if (o->bp >= 5u && o->binv == 0u && m1_bullet_overlap(frame, 1u, z00, z01, z02, z03)) {
        m1_boss_hit(frame, nmi, m1_player_weapon(frame));
        if (o->boss_dead) { return 1u; }         /* MM2's death flow takes over */
        hit = 1u;
    } else {
        for (s = (uint8_t)(0x10u + (nmi->znmi_frame & 1u)); s < MM1_OBJ_SLOTS; s = (uint8_t)(s + 2u)) {
            if (o->flag[s] & M1F_HIT) { continue; }
            if (m1_bullet_overlap(frame, s, z00, z01, z02, z03)) {
                o->flag[s] |= M1F_HIT;
                hit = s;
                break;
            }
        }
        if (hit == 0xFFu) { return 0xFFu; }
    }
    mm1_track_push(frame, M1S_ENEMY_HIT_W);        /* @invincibility_done */
    if (!(o->flag[x] & M1F_SHOOTABLE)) { o->y[x] = 0xF8u; }
    return hit;
}

/* _recoil_thunder_beam 7:C7E4: the bolt bounces back off Cut Man (and the
 * Super Cutters). */
static void m1_recoil_thunder(Mm1ObjState *o)
{
    uint8_t x, n = 0u;
    for (x = 5u; x < 0x0Au; ++x) {
        uint8_t c;
        if (o->y[x] == 0xF8u) { continue; }
        o->flag[x] = (uint8_t)((o->flag[x] ^ M1F_RIGHT) & 0xF7u);
        o->ysf[x] = m1rd(7u, (uint16_t)(M1_B7_THUNDER_RECOIL + n));
        o->ys[x]  = m1rd(7u, (uint16_t)(M1_B7_THUNDER_RECOIL + 5u + n));
        c = m1rd(7u, (uint16_t)(M1_B7_THUNDER_RECOIL + 10u + n));
        o->xsf[x] = (uint8_t)(c & 0xF0u);
        o->xs[x]  = (uint8_t)(c & 0x0Fu);
        n++;
    }
}

/* _check_weapons_collision 5:A261, the MM1 weapon's part: which slots
 * collide, and each weapon's extra effect. */
static void m1_mm1_weapon_collision(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x, h;
    switch (m1_player_weapon(frame)) {
    case 1u:                                              /* cutter: slot 5 */
        (void)m1_check_collision(frame, nmi, 5u);
        break;
    case 2u:                                              /* ice: slot 5, freezes */
        h = m1_check_collision(frame, nmi, 5u);
        if (h != 0xFFu && o->bp == 0u) { o->frozen[h] = 0xFFu; }
        break;
    case 3u:                                              /* bomb: the pieces */
        if (o->wtimer < 0x92u) { break; }
        for (x = 2u; x < 0x0Eu && !o->boss_dead; ++x) { (void)m1_check_collision(frame, nmi, x); }
        break;
    case 4u:                                              /* fire: shot and shield */
        for (x = 5u; x < 0x07u && !o->boss_dead; ++x) { (void)m1_check_collision(frame, nmi, x); }
        break;
    case 5u:                                              /* thunder */
        if (o->wtimer == 0xFFu) {
            for (x = 5u; x < 0x08u && !o->boss_dead; ++x) { (void)m1_check_collision(frame, nmi, x); }
            break;
        }
        for (x = 5u; x < 0x0Cu && !o->boss_dead; ++x) {
            h = m1_check_collision(frame, nmi, x);
            if (h == 0xFFu) { continue; }
            if ((o->ptr[h] >= 0x3Fu && o->ptr[h] < 0x48u) ||
                (o->ptr[h] == 0xFFu && (o->id[h] == 0x11u || o->id[h] == 0x1Cu))) {
                m1_recoil_thunder(o);
                o->wtimer = 0xFEu;
            }
        }
        break;
    case 6u:                                              /* super arm: 5-7 */
        for (x = 5u; x < 0x08u && !o->boss_dead; ++x) {
            int stage = m1_stage(frame);
            h = m1_check_collision(frame, nmi, x);
            if (h == 0xFFu) { continue; }
            if (o->ptr[x] == m1rd(5u, (uint16_t)(M1_B5_HOLD_GUTS + (stage < 0 ? 0 : stage)))) {
                m1_super_arm_break(frame, x);        /* the whole block breaks */
                break;
            }
        }
        break;
    default:                                              /* magnet: nothing */
        break;
    }
}

/* _run_objects_super_arm_guts_block 5:9B1B: the lifted block's handler. */
static void m1_block_hit_handler(MM2FrameState *frame, uint8_t s, uint8_t code)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint16_t v;
    if (o->flag[s] & M1F_INVISIBLE) { return; }            /* held, or the highlight */
    if (code == 4u) {
        if (o->ztsa[1] == 0xFFu) {
            if (o->ys[s] & 0x80u) { o->y[s] = 0xF8u; return; }
            goto top;
        }
    } else if (code != 3u) {
        o->y[s] = 0xF8u;
        return;
    }
    if (o->y[s] >= 0xE0u) { o->y[s] = 0x04u; goto top; }   /* @on_screen */
    m1_super_arm_break(frame, s);
    return;
top:
    v = (uint16_t)(((o->ys[s] << 8) | o->ysf[s]) - 0x40u);
    o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
}

/* _run_objects_weapon_hyper_bomb 5:9B67: the bomb's own hit handler (the
 * generic mover's code 1/3/4), bouncing lower each landing. */
static void m1_bomb_hit_handler(MM2FrameState *frame, uint8_t s, uint8_t code)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint16_t v;
    if (code == 4u) {
        if (o->ztsa[1] == 0xFFu) {
            if (o->ys[s] & 0x80u) { o->y[s] = 0xF8u; return; }
            o->y[s] = 0x04u;
            goto top;
        }
        if ((o->ys[s] & 0x80u) == 0u) { o->ys[s] = 0xFFu;  o->ysf[s] = 0x40u;  return; }
        {                                                 /* @land */
            uint8_t a = o->hbys;
            if (a != 0u) { o->hbys--; }
            o->ys[s] = a;  o->ysf[s] = a;
            v = (uint16_t)(((o->xs[s] << 8) | o->xsf[s]) >> 1);
            o->xs[s] = (uint8_t)(v >> 8);  o->xsf[s] = (uint8_t)v;
        }
        return;
    }
    if (code == 3u) {
        if (o->y[s] >= 0xF0u) { o->y[s] = 0x04u; goto top; }
        m1_run_objects_ycoord(frame, s);                  /* @on_screen */
        return;
    }
    o->y[s] = 0xF8u;
    return;
top:                              /* ..._throw_on_top_done_common 5:9B03 */
    v = (uint16_t)(((o->ys[s] << 8) | o->ysf[s]) - 0x40u);
    o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
}

/* ── Against MM2's objects (M5) ──────────────────────────────────────────────
 * Mega Man's MM1 weapon published for MM2's own hit tests (LE5EC for its
 * enemies, LA59D for its bosses), which apply it with the MM2 weapon's damage
 * each MM1 weapon borrows (a tuning choice, docs/MM1_PORT_PLAN.md D3) so MM2's
 * kill path -- drops, explosions, the boss death -- is its own.  The hitting
 * parts are _check_weapons_collision's (5:A261) slots. */
static void m1_add_fshot(MM2FrameState *frame, uint8_t s, uint8_t htype,
                         uint8_t col, uint8_t bcol)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint16_t rel;
    struct Mm1ForeignShot *f;
    if (o->y[s] == 0xF8u || (o->flag[s] & M1F_INVISIBLE) || o->fshot_n >= 12u) { return; }
    rel = (uint16_t)(((o->screen[s] << 8) | o->x[s]) -
                     ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
    if ((rel >> 8) != 0u) { return; }
    f = &o->fshot[o->fshot_n++];
    f->sx = (uint8_t)rel;  f->y = o->y[s];
    f->htype = htype;  f->col = col;  f->bcol = bcol;
    f->pierce = (uint8_t)((o->flag[s] & M1F_SHOOTABLE) != 0u);
    f->slot = s;
}

static void m1_export_foreign(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x;
    o->fshot_n = 0u;
    switch (m1_player_weapon(frame)) {
    case 1u: m1_add_fshot(frame, 5u, 2u, 7u, 7u); break;                  /* cutter: Metal Blade */
    case 6u:                                                              /* super arm: Crash Bomber */
        if (o->wtimer >= 0x10u) {
            for (x = 5u; x < 0x08u; ++x) { m1_add_fshot(frame, x, 4u, 8u, 8u); }
        }
        break;
    case 2u: m1_add_fshot(frame, 5u, 2u, M1COL_FREEZE, 4u); break;        /* ice: freeze (Bubble v bosses) */
    case 3u:                                                              /* bomb: Crash Bomber */
        if (o->wtimer >= 0x92u) {
            for (x = 2u; x < 0x0Eu; ++x) { m1_add_fshot(frame, x, 4u, 8u, 8u); }
        }
        break;
    case 4u:                                                              /* fire */
        m1_add_fshot(frame, 5u, 1u, M1COL_X3, M1COL_X3);
        m1_add_fshot(frame, 6u, 4u, 0u, 0u);
        break;
    case 5u:                                                              /* thunder: 2 x buster */
        for (x = 5u; x < 0x0Cu; ++x) { m1_add_fshot(frame, x, 2u, M1COL_X2, M1COL_X2); }
        break;
    default:                                                              /* magnet */
        break;
    }
}
