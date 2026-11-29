/* mm1_objects.inc — the Mega Man 1 object runtime (docs/MM1_PORT_PLAN.md M3).
 *
 * NOT a lift of MM2.  In an MM1 stage the enemies (and the boss) are MM1's, running MM1's
 * own code on MM1's own object layout (MM2FrameState.mm1obj mirrors MM1's
 * $0400-$06FF object RAM), transcribed from the lsmmega/mm1 disassembly.
 * The routine names below are MM1's; `bank:addr` is where each lives in
 * mm1.nes.  Every data table is read from the player's mm1.nes at run time
 * (mm1_objects_bind_rom); only addresses and code are written here.
 *
 * Where MM1's engine and MM2's meet:
 *   - Mega Man: MM1 slot 0 mirrors MM2's player each frame (position only).
 *   - Camera: MM1's zscreen:zscreen_xcoord is MM2's $20:$1F.
 *   - Map: MM1's tile probes go through MM2's LCBC3 on the converted bank,
 *     whose collision codes the converter made to mean MM1's tile types.
 *   - Contact: an MM1 object touching Mega Man damages MM2's player through
 *     the same steps as MM2's LE55A; an MM1 capsule is handed to MM2's pickup
 *     latch ($AD), so MM2 applies it.
 *   - Weapons: MM2's weapon slots 2-9 are tested against MM1's enemies; the
 *     damage is MM1's buster column until MM1 weapons exist (M5).  MM1's
 *     Rolling Cutter, standing in for zone 0's weapon once Cut Man is beaten,
 *     is MM1's own slot-5 object here (M4).
 *   - The boss (M4): slot 1 runs MM1's boss code; MM2's boss flow (LC808,
 *     the bar, LC1F0's death and weapon get) sees it through
 *     mm1_boss_start / mm1_boss_proxy.
 *   - Drawing: MM1's metasprites are appended to MM2's OAM after LCC77, with
 *     tiles remapped into the converted sprite sets (mm1_spr_remap).
 *   - Sound: MM1 sound ids are pushed untranslated (mm1_track_push).
 *
 * #included into mm2_frame_loop.c (after mm2_scroll_zone.inc) for the file's
 * static OAM and collision helpers. */

/* ── MM1 addresses (bank:addr in mm1.nes) ────────────────────────────────── */
#define M1_B5_CKPT_ENEMY_IDX   0x93C3u  /* [ckpt*12 + stage] last record behind */
#define M1_B5_DROP_ODDS        0xBF3Eu  /* 6: item drop thresholds             */
#define M1_B5_WEAPON_DMG_PTRS  0xBF44u  /* word per weapon -> damage by id     */
#define M1_B5_SUZY_WAIT        0xAD26u  /* 2: Suzy wait times                  */
#define M1_B5_SCREW_COOLDOWN   0xB38Eu  /* 3                                   */
#define M1_B5_SCREW_SPEED      0xB391u  /* 10: speed entry per shot            */
#define M1_B5_SCREW_FLAG       0xB39Bu  /* 10: flags per shot                  */
#define M1_B5_WATCHER_YS       0xAD73u  /* 2 x (ysf, ys): below / above         */
#define M1_B5_WATCHER_BOLT_DY  0xB91Fu  /* 2                                   */
#define M1_B5_ELEC_BEAM_DX     0x9AF4u  /* 8 per segment id - $4C              */
#define M1_B5_ELEC_BEAM_DY     0x9AFCu
#define M1_B5_ELEC_BEAM_NEXT   0x9B04u
#define M1_B5_FIREBALL_COORD   0xB592u  /* 7: turn points by leg              */
#define M1_B5_FIREBALL_START   0xB599u  /* 2: x at the top, screens $0A/$0B    */
#define M1_B5_PILLAR_KEYS      0xB698u  /* 15: (x & $F0) | screen per record   */
#define M1_B5_PILLAR_KEYS_W1   0xB6A7u  /* 8: Wily 1's                         */
#define M1_B5_CHANGKEY_X       0xBBE6u  /* 3: ember x from the camera          */
#define M1_B5_METALL_WAIT      0xABEFu  /* 3                                   */
#define M1_B5_PICKET_TIMES     0xB2C6u  /* 2 volley sizes, then 2 cooldowns    */
#define M1_B5_TRACK_STEP       0xBA2Cu  /* 2 x (xf, x, screen): left, right    */
#define M1_B5_TRACK_RUN        0xBA32u  /* 4 per platform: start x,scr; end    */
#define M1_B5_TRACK_DROPS      0xBA42u  /* word per platform: (screen, x) list */
#define M1_B5_FOOT_HOLDER      0xB1A2u  /* ys[3] ysf[3] shot flag[2] dx[2] screen[2] */
#define M1_B5_FLOOD_PALETTE    0xBAF6u  /* 3: BG palette 1 c1-c3 (Wily 3)      */
#define M1_B5_REFIGHT_BOSSES   0xBDE7u  /* [screen - $1D]: Wily 4's refights   */
#define M1_B5_YD_COLUMNS       0xBD7Bu  /* 8 cells with a column                 */
#define M1_B5_YD_COLUMN_END    0xBD90u  /* 8: the ms at which each column goes   */
#define M1_B5_FLIP_TRAJ        0xA4FAu  /* 8 dy, 8 dx, 8 screen: the shield     */
#define M1_B5_WM_SCREEN        0x8EA1u  /* 12 rows: the machine (n hi lo bytes) */
#define M1_B5_APPEAR_PTRS      0xB486u  /* 4 words: Ice $0A/$0B, Elec $05/$06   */
#define M1_B6_FRAMESETS        0x8770u  /* word per id                         */
#define M1_B6_SPRITES_LSB      0x8650u  /* word per sprite id < $80            */
#define M1_B6_SPRITES_MSB      0x8750u  /* word per sprite id >= $80           */
#define M1_B6_COORD_PTRS       0x82AAu  /* word per coordinate list            */
#define M1_B6_OAM_Y            0x833Au
#define M1_B6_OAM_XLEFT        0x843Au
#define M1_B6_OAM_XRIGHT       0x853Au
#define M1_B6_DEFAULT_FLAGS    0xA380u  /* [id]                                */
#define M1_B6_SPEED_INDEX      0xA3C6u  /* [id] byte offset into speed table   */
#define M1_B6_MOVE_DELAY       0xA40Cu  /* [id]                                */
#define M1_B6_SPECIAL_XS       0x863Au  /* packed xsf|xs by index             */
#define M1_B6_SPECIAL_XS_IDS   0x8644u  /* projectile pointers                 */
#define M1_B6_SPECIAL_XS_IDX   0x864Au  /*   -> index                          */
#define M1_B6_OBJECT_SETS      0xA452u  /* word per stage -> 4-byte records    */
#define M1_B7_SPEED_TABLE      0xF54Cu  /* 4 B: yfrac, y, xfrac, x             */
#define M1_B7_COLX_NON_ENEMY   0xFAB5u
#define M1_B7_COLX             0xFB38u  /* [id] half-width                     */
#define M1_B7_COLY_NON_ENEMY   0xFB83u
#define M1_B7_COLY             0xFC06u  /* [id] half-height                    */
#define M1_B7_CONTACT_DMG      0xFE89u  /* [id]                                */
#define M1_B6_NE_FRAMESETS     0x8186u  /* word per pointer (non-enemy objects) */
#define M1_B6_NE_SPRITES       0x8000u  /* word per sprite id (9-bit index)    */
#define M1_B7_BOSS_PTR         0xED91u  /* [boss] pointer at the spawn         */
#define M1_B7_BOSS_X           0xED9Au  /* [boss]                              */
#define M1_B7_BOSS_Y           0xEDA3u  /* [boss]                              */
#define M1_B7_BOSS_SHOOT       0xEE98u  /* 7 B per entry: ptr, flag, fst, ysf, ys, dy, dx */
#define M1_B7_CUT_RANDOM_AI    0xDFEAu  /* 3: next state per jump kind         */
#define M1_B7_CUT_XCOORD       0xDFEDu  /* 3: jump distance bias               */
#define M1_B7_CUT_SHOOT_JUMP   0xDF47u  /* 4: state after a jump throw         */
#define M1_B7_BOSS_WPN_DMG     0xFDEEu  /* [boss*8 + weapon]                   */
#define M1_B7_BOSS_HIT_DMG     0xFEBBu  /* [boss] contact by the boss's objects */
#define M1_B7_SPARK_Y          0xC989u  /* [stage] hit spark lift              */
#define M1_B7_BOSS_INV         0xC994u  /* [boss] invincibility after a hit    */
#define M1_B5_WEAPON_ATTRS     0xA999u  /* 9 B per row: ptr fst flag ysf ys xsf xs dy dx */
#define M1_B7_WEAPON_PALETTE   0xD485u  /* 2 B per weapon: Mega Man's c1 c2    */
#define M1_B7_ELEC_FAKE_X      0xE550u  /* 4                                   */
#define M1_B7_LAVA_PALETTE     0xF3F2u  /* 5 Fire + 5 Wily 2: BG palette 3     */
#define M1_B7_RESPAWN_SCREEN   0xC2EBu  /* [ckpt*12 + stage] Mega Man's screen */
#define M1_B7_ICE_TABLES       0xE2C8u  /* fake x[4], slasher xs:xsf[4x2], ?[4],
                                           second delay[4], fall ys:ysf[4x2]    */
#define M1_B7_ICE_DOWN_Y       0xE1EBu  /* 3 */
#define M1_B7_ICE_UP_Y         0xE267u  /* 2 */
#define M1_B7_REFIGHT_PLUG     0xC14Eu  /* [boss] the refight room's plug record */
#define M1_B7_CWU_SPEEDS       0xF4F5u  /* lr[7] up[7] down[7] (speed index by kill),
                                           x[3] y[3], SP2 c2[6] (+1 past)        */
#define M1_B7_YD_PALETTE       0xE744u  /* 3: BG palette 1, the body's orange   */
#define M1_B7_YD_EYE           0xE81Bu  /* 5 x (right, left) x, then 5 y        */
#define M1_B7_YD_CELLS         0xE963u  /* 19 right cells, 19 left (x | y>>4)   */
#define M1_B7_YD_TILES         0xE989u  /* 38 x 4: TL TR BL BR, or FF k hi lo   */
#define M1_B7_YD_SPECIAL       0xEA21u  /* the doubles' extra writes            */
#define M1_B7_YD_GREY          0xCB00u  /* 3: BG palette 1 when it dies         */
#define M1_B7_CR_PALETTE       0xF069u  /* 3: SP3 after the intro              */
#define M1_B7_WM_SWAY          0xED39u  /* xf[2] x[2] screen[2] by p, part y[6] */
#define M1_B7_WM_PARTS         0xF25Eu  /* ptr[2] y[2]: the two flying in      */
#define M1_B7_WM_SHOWN         0xF282u  /* ptr[4] x[4] y[4]: the other four     */
#define M1_B7_WM_FADE          0xF262u  /* BG palettes 1-2, the fade's last     */
#define M1_B7_WM_BREAK         0xF348u  /* 7 rows: the front breaks off         */
#define M1_B7_EXPL_BEFORE      0xC30Eu  /* explosion_before x[3] screen[3] y[3]  */
#define M1_B7_WM_DEBRIS        0xF383u  /* dx[7] dy[7] speed[7] (by t 7..1, one
                                           past), then BG palette 1 [3]         */
#define M1_B7_BOMB_AI          0xE03Bu  /* 6 x 3: p, ptr, xsf, xs, ysf, ys     */
#define M1_B7_SPAWN_TILES      0xC6B0u  /* (PPU hi, tiles_address) by record y */
#define M1_B7_TRACK_PLATFORMS  0xDAE6u  /* 7 B per platform (find_enemies.asm) */
#define M1_B7_SPECIAL_IDS      0xDB53u  /* 4 wave ids                          */
#define M1_B7_SPECIAL_PTRS     0xDB57u  /* word per wave: timer, dx, y rows    */

/* MM1 flag bits (constants/flags.asm). */
#define M1F_MAP       0x01u   /* can_collide_map              */
#define M1F_MEGAMAN   0x02u   /* can_collide_megaman          */
#define M1F_SHOOTABLE 0x04u   /* can_collide_megaman_bullet   */
#define M1F_MISC      0x08u
#define M1F_TEMPORARY 0x10u   /* gravity                      */
#define M1F_INVISIBLE 0x20u
#define M1F_RIGHT     0x40u
#define M1F_HIT       0x80u   /* objects_hitting_bullet       */

/* MM1 tile types (constants/tsa.asm). */
enum { M1T_BACKGROUND, M1T_BLOCK, M1T_LADDER, M1T_SPIKE, M1T_ICE, M1T_WATER };

/* MM1 sound ids (constants/track.asm). */
#define M1S_ENEMY_BULLET 0x15u
#define M1S_ENEMY_HIT    0x1Bu
#define M1S_ENEMY_IMMUNE 0x1Du
#define M1S_BIG_EYE      0x29u
#define M1S_EXPLOSION    0x12u
#define M1S_REFILL       0x18u
#define M1S_CUTMAN_MOVE  0x26u
#define M1S_ROLLING_CUTTER 0x25u
#define M1S_MUTE_SFX     0xFEu
#define M1S_MAGNET_BEAM  0x13u
#define M1S_APPEARING_BLOCK 0x2Cu
#define M1S_PICKUP_BALL  0x1Au
#define M1S_THUNDER_BEAM 0x1Eu
#define M1S_FIREMAN_MOVE 0x2Du
#define M1S_TRACK_PLATFORM 0x23u
#define M1S_EARTHQUAKE   0x28u
#define M1S_FLOOD        0x30u
#define M1S_ICE_SLASHER  0x2Au

static const uint8_t *s_mm1_prg;   /* mm1.nes PRG, 8 x 16 KB; NULL = none */
static MM2ResetNmiState *s_m1_nmi; /* this frame's NMI state (palette, CHR stream) */
static const MM2GameFrameCallbacks *s_m1_cbs;   /* the host's (MM2 metasprites) */
static uint8_t s_m1_nmi_frame;                  /* this pass's frame counter ($23) */
static int s_mm1_rnd_override = -1; /* replay tool: MM1's own zrandom this frame */
static int s_mm1_replaying = 0;     /* replay tool: events, not frames */
static int s_mm1_hit_override = -1; /* replay tool: MM1's own weapon-hit flags */
static uint8_t s_mm1_oam_base = 0u; /* replay tool: ROM's OAM index at slot $10 */
static int s_mm1_oam_at1 = -1;      /* replay tool: ROM's OAM index at slot 1 */
static int s_mm1_boss_hit = -1;     /* replay tool: MM1's weapons hit the boss */

void mm1_objects_bind_rom(const uint8_t *mm1_prg) { s_mm1_prg = mm1_prg; }

static uint8_t m1rd(uint8_t bank, uint16_t cpu)
{
    uint16_t base = (bank == 7u) ? 0xC000u : 0x8000u;
    return s_mm1_prg[(size_t)bank * 0x4000u + (uint16_t)(cpu - base)];
}
static uint16_t m1word(uint8_t bank, uint16_t cpu)
{
    return (uint16_t)(m1rd(bank, cpu) | (m1rd(bank, (uint16_t)(cpu + 1u)) << 8));
}

/* The MM1 stage being played (0-9), or -1. */
static int m1_stage(const MM2FrameState *frame)
{
    uint8_t s = mm2_zone_mm1_stage(frame);
    return (s != 0u && s_mm1_prg != NULL) ? (int)s - 1 : -1;
}

/* Push an MM1 sound id: as-is while the sound domain is MM1's (an MM1
 * stage); in an MM2 stage -- only Mega Man's MM1 weapons run there -- as the
 * nearest MM2 sound (a tuning choice), or nothing. */
static void mm1_track_push(MM2FrameState *frame, uint8_t id)
{
    if (frame->port_audio_mm1 == 0u) {
        switch (id) {
        case 0x25u: id = 0x23u; break;   /* rolling cutter -> metal blade   */
        case 0x2Au: id = 0x24u; break;   /* ice slasher    -> mega buster   */
        case 0x12u: id = 0x2Eu; break;   /* explosion      -> crash bomber  */
        case 0x2Eu: id = 0x38u; break;   /* fire storm     -> atomic fire   */
        case 0x1Eu: id = 0x3Fu; break;   /* thunder beam   -> air shooter   */
        case 0x13u: id = 0x24u; break;   /* magnet beam    -> mega buster   */
        case 0x1Bu: id = 0x2Bu; break;   /* enemy hit                       */
        case 0x1Du: id = 0x2Du; break;   /* enemy immune                    */
        case 0x17u: id = 0x2Eu; break;   /* boulder break  -> crash bomber  */
        default: return;
        }
    }
    if (frame->z66_audio_idx < 0x10u) {
        frame->audio_queue_0580[frame->z66_audio_idx++] = id;
    }
}

/* ── Mega Man's MM1 weapons (M4 Cutter, M5 the rest) ─────────────────────────
 * Port weapon ids 12-18 ($A9) are MM1's weapons 1-7 (zcurrent_weapon), run
 * by mm1_weapons.inc in MM1 stages and, weapons only, in MM2 stages. */

/* The MM1 weapon Mega Man has equipped (MM1's zcurrent_weapon), or 0. */
static uint8_t m1_player_weapon(const MM2FrameState *frame)
{
    uint8_t a9 = frame->za9_sub_weapon_slot;
    return (a9 >= 12u && a9 <= 18u && s_mm1_prg != NULL) ? (uint8_t)(a9 - 11u) : 0u;
}

/* MM2's weapons against MM1's objects (M5): the MM1 weapon whose damage
 * each borrows (a tuning choice, docs/MM1_PORT_PLAN.md D3) and its box
 * (half-extent).  MM1 columns: 0 buster, 1 cutter, 2 ice, 3 bomb, 4 fire,
 * 5 thunder.  Time Stopper and the Items do not hit. */
static const uint8_t k_mm2_wpn_mm1_col[12] = { 0u, 4u, 5u, 1u, 2u, 1u, 0u, 1u, 3u, 0u, 0u, 0u };
static const uint8_t k_mm2_wpn_box[12]     = { 4u, 8u, 8u, 12u, 8u, 4u, 4u, 8u, 8u, 4u, 4u, 4u };

/* The MM1 damage column in use: Mega Man's MM1 weapon, or the one his MM2
 * weapon borrows. */
static uint8_t m1_damage_column(const MM2FrameState *frame)
{
    uint8_t a9 = frame->za9_sub_weapon_slot;
    if (a9 >= 12u) { return m1_player_weapon(frame); }
    return (a9 < 12u) ? k_mm2_wpn_mm1_col[a9] : 0u;
}

/* The MM1 weapon won by beating the MM1 boss standing in for zone `zone`
 * (MM1's weapon number is its stage number + 1), or 0. */
static uint8_t mm1_stage_boss_weapon(const MM2FrameState *frame, uint8_t zone)
{
    uint8_t st;
    if (zone >= 8u || s_mm1_prg == NULL) { return 0u; }
    st = frame->port_zone_mm1[zone];
    return (st >= 1u && st <= 6u) ? st : 0u;
}

/* ── Object helpers ────────────────────────────────────────────────────────── */
static uint8_t m1_colx(const Mm1ObjState *o, uint8_t s)
{
    uint8_t v = 0u;
    if (o->ptr[s] == 0xFFu) { v = m1rd(7u, (uint16_t)(M1_B7_COLX + o->id[s])); if (v != 0u) { return v; } }
    return m1rd(7u, (uint16_t)(M1_B7_COLX_NON_ENEMY + ((o->ptr[s] == 0xFFu) ? o->id[s] : o->ptr[s])));
}
static uint8_t m1_coly(const Mm1ObjState *o, uint8_t s)
{
    uint8_t v = 0u;
    if (o->ptr[s] == 0xFFu) { v = m1rd(7u, (uint16_t)(M1_B7_COLY + o->id[s])); if (v != 0u) { return v; } }
    return m1rd(7u, (uint16_t)(M1_B7_COLY_NON_ENEMY + ((o->ptr[s] == 0xFFu) ? o->id[s] : o->ptr[s])));
}

/* _object_speed_init 7:F533 */
static void m1_speed_init(Mm1ObjState *o, uint8_t s, uint8_t y)
{
    o->ysf[s] = m1rd(7u, (uint16_t)(M1_B7_SPEED_TABLE + y));
    o->ys[s]  = m1rd(7u, (uint16_t)(M1_B7_SPEED_TABLE + y + 1u));
    o->xsf[s] = m1rd(7u, (uint16_t)(M1_B7_SPEED_TABLE + y + 2u));
    o->xs[s]  = m1rd(7u, (uint16_t)(M1_B7_SPEED_TABLE + y + 3u));
}

/* _delete_objects 5:BEB1 */
static void m1_delete(Mm1ObjState *o, uint8_t s)
{
    o->y[s] = 0xF8u;
    if (s >= 0x10u) { o->registry[s - 0x10u] = 0xFFu; }
}

/* _check_object 7:C576: first slot from `from` with y == $F8, or $FF. */
static uint8_t m1_free_slot(const Mm1ObjState *o, uint8_t from)
{
    uint8_t s;
    for (s = from; s < MM1_OBJ_SLOTS; ++s) { if (o->y[s] == 0xF8u) { return s; } }
    return 0xFFu;
}

/* _generate_object 7:F663: a child of the current object; $FF if no slot. */
static uint8_t m1_generate(MM2FrameState *frame, uint8_t id)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t p = o->cur, s;
    if (id == 0x1Au || id == 0x2Du) { mm1_track_push(frame, M1S_ENEMY_BULLET); }
    s = m1_free_slot(o, 0x10u);
    if (s == 0xFFu) { return 0xFFu; }
    o->id[s] = id;  o->ptr[s] = 0xFFu;
    o->y[s] = o->y[p];  o->x[s] = o->x[p];  o->screen[s] = o->screen[p];
    o->flag[s] = (uint8_t)((o->flag[p] & M1F_RIGHT) | M1F_MEGAMAN);
    o->hp[s] = 0x14u;  o->fst[s] = 0u;  o->t[s] = 0u;  o->frozen[s] = 0u;
    o->thread[s - 0x10u] = 0u;
    return s;
}

/* _enemies_face_to_megaman 7:F63B: face Mega Man; returns the 8-bit |dx|. */
static uint8_t m1_face(Mm1ObjState *o, uint8_t s)
{
    uint16_t me  = (uint16_t)((o->screen[0] << 8) | o->x[0]);
    uint16_t obj = (uint16_t)((o->screen[s] << 8) | o->x[s]);
    uint16_t d   = (uint16_t)(me - obj);
    o->flag[s] &= (uint8_t)~M1F_RIGHT;
    if (me >= obj) { o->flag[s] |= M1F_RIGHT; return (uint8_t)d; }
    return (uint8_t)(0u - (uint8_t)d);
}

/* _255fraction_div_to_constants 7:C5AC: (n * 256) / div as 8.8. */
static uint16_t m1_div(uint8_t n, uint8_t divisor)
{
    return (divisor == 0u) ? 0u : (uint16_t)(((uint32_t)n << 8) / divisor);
}

/* _random_integer 7:C5A0: zrandom mod n. */
static uint8_t m1_rnd(const Mm1ObjState *o, uint8_t n) { return (uint8_t)(o->zrandom % n); }

static void m1_neg_ys(Mm1ObjState *o, uint8_t s)            /* _xor_ycoord_speed */
{
    uint16_t v = (uint16_t)(0u - (uint16_t)((o->ys[s] << 8) | o->ysf[s]));
    o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
}
static void m1_clean_speed(Mm1ObjState *o, uint8_t s)       /* _clean_objects_speed */
{
    o->xs[s] = o->xsf[s] = o->ys[s] = o->ysf[s] = 0u;
}
static void m1_add_xs(Mm1ObjState *o, uint8_t s, uint16_t add)
{
    uint16_t v = (uint16_t)(((o->xs[s] << 8) | o->xsf[s]) + add);
    o->xs[s] = (uint8_t)(v >> 8);  o->xsf[s] = (uint8_t)v;
}

/* ── Special blocks (home/special_blockset.asm; M6) ─────────────────────────
 * MM1's rectangles over the map -- solid blocks, Guts blocks (type 2), doors,
 * removed blocks (4) -- as the converted bank carries them at $B100: count,
 * then 6-byte records {type, screen, x1, y1, x2, y2} sorted by screen.  A
 * record is addressed by its byte offset Y (MM1's own index into $0721). */
#define M1_B7_SROOM_BLOCK   0xCE31u  /* [stage] block drawn for a removed one, */
#define M1_B7_NSROOM_BLOCK  0xCE3Du  /*   in the special room / elsewhere      */
#define M1_B7_SROOM_ID      0xCE49u  /* [stage] the special room's screen      */

static uint8_t *m1_sbt(const MM2FrameState *frame)
{
    if (m1_stage(frame) < 0 || frame->collision_bank_16k == NULL) { return NULL; }
    return (uint8_t *)&frame->collision_bank_16k[MM1_SPECIAL_BLOCKS_OFFSET];
}

/* _special_blockset_index 7:? (each stage-loop pass): the first record whose
 * screen is the camera's or later. */
static uint8_t m1_sblk_index(const MM2FrameState *frame, const uint8_t *t)
{
    uint8_t y = 0u;
    do {
        if (t[1u + y + 1u] >= frame->z20_scroll_x_hi) { return y; }
        y = (uint8_t)(y + 6u);
    } while (y != 0u);
    return 0u;
}

/* _special_blockset_collision: the record over (screen:x, y).  For Mega Man
 * (megaman) its type | $80; for an object 1 = a block (any type but 4), else
 * 0.  *rec gets the record's offset.  Nothing while the boss intro holds the
 * pad (zjoy1_force_pressed_flag: phases 1-4). */
static uint8_t m1_sblk_collision(const MM2FrameState *frame, uint8_t screen, uint8_t x,
                                 uint8_t y, uint8_t megaman, uint8_t *rec)
{
    const uint8_t *t = m1_sbt(frame);
    uint8_t k;
    if (t == NULL) { return 0u; }
    if (frame->mm1obj.bp >= 1u && frame->mm1obj.bp < 5u) { return 0u; }
    k = m1_sblk_index(frame, t);
    do {
        const uint8_t *r = &t[1u + k];
        if (r[0] != 0u) {
            if (r[1] > screen) { return 0u; }
            if (r[1] == screen && r[2] <= x && (r[4] == 0u || x < r[4]) &&
                r[3] <= y && (r[5] == 0u || y < r[5])) {
                if (rec != NULL) { *rec = k; }
                if (megaman) { return (uint8_t)(r[0] | 0x80u); }
                return (uint8_t)(r[0] != 4u);
            }
        }
        k = (uint8_t)(k + 6u);
    } while (k != 0u);
    return 0u;
}

/* An edit of the stage bank, logged for the next (re)start. */
static void m1_sb_poke(MM2FrameState *frame, uint16_t off, uint8_t v)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k;
    if (frame->port_mm1_bank_rw == NULL) { return; }
    /* Only the first edit of a byte is logged: its value as loaded.  (Blocks
     * that toggle forever -- Ice's and Elec's appearing blocks -- would
     * otherwise fill the log.) */
    for (k = 0u; k < o->sb_undo_n; ++k) {
        if (o->sb_undo_off[k] == off) { frame->port_mm1_bank_rw[off] = v; return; }
    }
    if (o->sb_undo_n < (uint8_t)(sizeof o->sb_undo_off / sizeof o->sb_undo_off[0])) {
        o->sb_undo_off[o->sb_undo_n] = off;
        o->sb_undo_val[o->sb_undo_n] = frame->port_mm1_bank_rw[off];
        o->sb_undo_n++;
    }
    frame->port_mm1_bank_rw[off] = v;
}

/* Whether a (re)start reloads the special blocks: MM1's
 * _init_palette_special_blockset runs on a checkpoint-0 respawn, and on a
 * checkpoint-2 one in Wily 2 and 4 (home/megaman_death.asm:73-93); elsewhere
 * a removed Guts block, or an opened refight plug, stays so. */
static uint8_t m1_sb_reloads(const MM2FrameState *frame)
{
    int st = m1_stage(frame);
    uint8_t ck = (uint8_t)(frame->zb0_room_index % 3u);
    return (uint8_t)(ck == 0u || (ck == 2u && (st == 7 || st == 9)));
}

/* Put every edited byte back, when the (re)start reloads them. */
static void m1_sb_restore(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (!m1_sb_reloads(frame)) { return; }
    while (o->sb_undo_n != 0u) {
        o->sb_undo_n--;
        if (frame->port_mm1_bank_rw != NULL) {
            frame->port_mm1_bank_rw[o->sb_undo_off[o->sb_undo_n]] = o->sb_undo_val[o->sb_undo_n];
        }
    }
}

static void mm1_block_redraw(MM2ResetNmiState *nmi, const uint8_t *bank,
                             uint8_t page, uint8_t idx, uint8_t b);
static void mm1_door_step(MM2ResetNmiState *nmi, const uint8_t *pb,
                          uint8_t script, uint8_t k, uint8_t page);

/* Remove the block at record Y: type 4, and _find_replace_special_blockset +
 * _update_stage_screen -- its 32x32 cell becomes the stage's background
 * block, in the map (so MM2's collision and column streaming see it) and on
 * screen now. */
static void m1_sblk_remove(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t y)
{
    const uint8_t *t = m1_sbt(frame);
    int stage = m1_stage(frame);
    uint8_t screen, idx, b;
    if (t == NULL || frame->port_mm1_bank_rw == NULL) { return; }
    m1_sb_poke(frame, (uint16_t)(MM1_SPECIAL_BLOCKS_OFFSET + 1u + y), 0x04u);
    screen = t[1u + y + 1u];
    idx = (uint8_t)(((uint8_t)(t[1u + y + 3u] >> 3) | t[1u + y + 2u]) >> 2);
    b = (screen == m1rd(7u, (uint16_t)(M1_B7_SROOM_ID + stage)))
      ? m1rd(7u, (uint16_t)(M1_B7_SROOM_BLOCK + stage))
      : m1rd(7u, (uint16_t)(M1_B7_NSROOM_BLOCK + stage));
    m1_sb_poke(frame, (uint16_t)(0x0500u + screen * 64u + idx), b);
    if (nmi != NULL) { mm1_block_redraw(nmi, frame->collision_bank_16k, screen, idx, b); }
}

/* ── Map probes ───────────────────────────────────────────────────────────── */
/* The MM1 tile type at (screen:x, y): MM2's LCBC3 on the converted bank, its
 * collision code mapped back to MM1's type.  The y clamp is MM1's
 * _check_special_blockset_or_tsa_collision (7:CCB7). */
static uint8_t m1_tile(const MM2FrameState *frame, uint8_t s, uint8_t screen,
                       uint8_t x, uint8_t y)
{
    uint8_t code;
    /* _special_blockset_collision (home/special_blockset.asm) first: for any
     * object but Mega Man,
     * a special block of any type but 4 (removed) is a block. */
    if (m1_sblk_collision(frame, screen, x, y, 0u, NULL)) { return M1T_BLOCK; }
    if (y >= 0xF0u) {
        uint8_t oy = frame->mm1obj.y[s];
        if (oy >= 0xF1u || oy < 0x80u) { y = 0u; }
    }
    code = mm2_wall_collision_lcbc3(frame, x, screen, y, 0u, frame->collision_bank_16k);
    switch (code) {
    case 1u: return M1T_BLOCK;
    case 2u: return M1T_LADDER;
    case 3u: return M1T_SPIKE;
    case 4u: return M1T_WATER;
    case 7u: return M1T_ICE;
    default: return M1T_BACKGROUND;
    }
}

/* _check_object_ycoord_collision_with_background 7:CB6F, enemy branch: probe
 * (screen:x) at y - coly and y + coly - 1; only `block` stops.  Sets ztsa[0]. */
static uint8_t m1_probe_side(MM2FrameState *frame, uint8_t s, uint8_t screen,
                             uint8_t x, uint8_t y)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t coly = m1_coly(o, s);
    uint8_t hit  = (m1_tile(frame, s, screen, x, (uint8_t)(y - coly)) == M1T_BLOCK) ||
                   (m1_tile(frame, s, screen, x, (uint8_t)(y + coly - 1u)) == M1T_BLOCK);
    o->ztsa[0] = hit ? M1T_BLOCK : M1T_BACKGROUND;
    return hit;
}

/* _check_object_xcoord_collision_with_background 7:CBDF, enemy branch: probe
 * y at x + (colx-1) and x - (colx-1); block and ice stop.  Sets ztsa[1]. */
static uint8_t m1_probe_floor_at(MM2FrameState *frame, uint8_t s, uint8_t screen,
                                 uint8_t x, uint8_t y)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t  d  = (uint8_t)(m1_colx(o, s) - 1u);
    uint16_t xr = (uint16_t)(((screen << 8) | x) + d);
    uint16_t xl = (uint16_t)(((screen << 8) | x) - d);
    uint8_t  t1 = m1_tile(frame, s, (uint8_t)(xr >> 8), (uint8_t)xr, y);
    uint8_t  t2 = m1_tile(frame, s, (uint8_t)(xl >> 8), (uint8_t)xl, y);
    uint8_t  hit = (t1 == M1T_BLOCK || t1 == M1T_ICE || t2 == M1T_BLOCK || t2 == M1T_ICE);
    o->ztsa[1] = hit ? M1T_BLOCK : M1T_BACKGROUND;
    return hit;
}
static uint8_t m1_probe_floor(MM2FrameState *frame, uint8_t s, uint8_t y)
{
    return m1_probe_floor_at(frame, s, frame->mm1obj.screen[s], frame->mm1obj.x[s], y);
}

/* ── Movement (engine/objects_toward.asm, objects_vertical.asm) ──────────── */
static uint8_t s_ip_screen, s_ip_x, s_ip_xf, s_ip_y, s_ip_yf;   /* zobject_in_process_* */

static void m1_rightward(MM2FrameState *frame, uint8_t s)    /* _objects_rightward 5:9DEF */
{
    Mm1ObjState *o = &frame->mm1obj;
    uint32_t v = ((uint32_t)o->screen[s] << 16 | (uint32_t)o->x[s] << 8 | o->xf[s]) +
                 ((uint32_t)o->xs[s] << 8 | o->xsf[s]);
    s_ip_xf = (uint8_t)v;  s_ip_x = (uint8_t)(v >> 8);  s_ip_screen = (uint8_t)(v >> 16);
    if (o->flag[s] & M1F_MAP) {
        uint8_t  colx = m1_colx(o, s);
        uint16_t px   = (uint16_t)(((s_ip_screen << 8) | s_ip_x) + colx);
        if (m1_probe_side(frame, s, (uint8_t)(px >> 8), (uint8_t)px, o->y[s])) {
            uint16_t nx = (uint16_t)((px & 0xFFF0u) - colx);
            s_ip_x = (uint8_t)nx;  s_ip_screen = (uint8_t)(nx >> 8);
        }
    }
}

static void m1_leftward(MM2FrameState *frame, uint8_t s)     /* _objects_leftward 5:9E6D */
{
    Mm1ObjState *o = &frame->mm1obj;
    uint32_t v = ((uint32_t)o->screen[s] << 16 | (uint32_t)o->x[s] << 8 | o->xf[s]) -
                 ((uint32_t)o->xs[s] << 8 | o->xsf[s]);
    s_ip_xf = (uint8_t)v;  s_ip_x = (uint8_t)(v >> 8);  s_ip_screen = (uint8_t)(v >> 16);
    if (o->flag[s] & M1F_MAP) {
        uint8_t  colx = m1_colx(o, s);
        uint16_t px   = (uint16_t)(((s_ip_screen << 8) | s_ip_x) - colx);
        if (m1_probe_side(frame, s, (uint8_t)(px >> 8), (uint8_t)px, o->y[s])) {
            uint16_t nx = (uint16_t)((px & 0xFFF0u) + colx + 0x10u);
            s_ip_x = (uint8_t)nx;  s_ip_screen = (uint8_t)(nx >> 8);
        }
    }
}

/* _objects_run_ycoord 5:9CA1 (enemy slots): new y into s_ip_*, 1 = out of
 * range.  In range is [$04,$E8) or [$FC,$FF]. */
static uint8_t m1_run_ycoord(Mm1ObjState *o, uint8_t s)
{
    uint16_t v = (uint16_t)(((o->y[s] << 8) | o->yf[s]) - ((o->ys[s] << 8) | o->ysf[s]));
    s_ip_yf = (uint8_t)v;  s_ip_y = (uint8_t)(v >> 8);
    if (s_ip_y >= 0xE8u) { return (uint8_t)(s_ip_y < 0xFCu); }
    return (uint8_t)(s_ip_y < 0x04u);
}

/* _objects_vertical_moving 5:9BC4 (enemy slots). */
static void m1_vertical(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (m1_run_ycoord(o, s)) { o->ztsa[1] = 0xFFu; return; }
    if (o->flag[s] & M1F_MAP) {
        uint8_t coly = m1_coly(o, s);
        if ((o->ys[s] & 0x80u) == 0u) {                  /* moving up */
            uint8_t py = (uint8_t)(s_ip_y - coly);
            if (m1_probe_floor(frame, s, py)) {
                o->y[s] = (uint8_t)((py & 0xF0u) + 0x10u + coly);
                o->yf[s] = 0u;
                o->ys[s] = 0xFFu;  o->ysf[s] = 0x40u;
                return;
            }
        } else {                                          /* moving down */
            uint8_t py = (uint8_t)(s_ip_y + coly);
            if (m1_probe_floor(frame, s, py)) {
                o->y[s] = (uint8_t)((py & 0xF0u) - coly);
                o->yf[s] = 0u;
                o->ys[s] = 0xFFu;  o->ysf[s] = 0x40u;
                return;
            }
        }
    }
    if (o->flag[s] & M1F_TEMPORARY) {                     /* gravity, clamp -12 */
        uint16_t v = (uint16_t)(((o->ys[s] << 8) | o->ysf[s]) - 0x0040u);
        if ((v & 0x8000u) && (uint8_t)(v >> 8) < 0xF4u) { v = 0xF400u; }
        o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
    }
    o->y[s] = s_ip_y;  o->yf[s] = s_ip_yf;
}

/* Damage from a pending weapon hit: _weapon_hitting_enemies 5:BEC2 (kill:
 * _enemies_killed).  Returns the value stored in the hit thread. */
static void m1_killed(MM2FrameState *frame, uint8_t s);
static uint8_t m1_weapon_hit(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t dmg;
    if (o->thread[s - 0x10u] != 0u) { return o->thread[s - 0x10u]; }
    /* MM1's zcurrent_weapon: the MM1 weapon Mega Man has out, or the MM1
     * column an MM2 weapon borrows (m1_damage_column). */
    dmg = m1rd(7u, (uint16_t)(m1word(5u, (uint16_t)(M1_B5_WEAPON_DMG_PTRS +
                                                    m1_damage_column(frame) * 2u)) + o->id[s]));
    if (o->hp[s] > dmg) { o->hp[s] = (uint8_t)(o->hp[s] - dmg); return 1u; }
    m1_killed(frame, s);
    return 0u;
}

/* _enemies_killed 7:? (engine/kill_drops.asm): slot s explodes ($1B); maybe
 * an item drops, from the object being run (o->cur). */
static void m1_killed(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t orig = o->id[s];
    o->id[s] = 0x1Bu;
    o->registry[s - 0x10u] = 0xFFu;
    m1_clean_speed(o, s);
    o->fst[s] = o->t[s] = o->flag[s] = o->frozen[s] = 0u;
    /* (score: MM2 keeps none) */
    if (orig != 0x3Au) {
        uint8_t r = m1_rnd(o, 100u), item = 0x3Bu;
        int k;
        for (k = 5; k >= 0; --k) {
            if (r < m1rd(5u, (uint16_t)(M1_B5_DROP_ODDS + k))) { break; }
            item++;
        }
        if (item != 0x3Bu) {
            uint8_t c = m1_generate(frame, item);
            if (c != 0xFFu) {
                o->flag[c] = M1F_MAP | M1F_MEGAMAN | M1F_TEMPORARY;
                m1_speed_init(o, c, 0x1Cu);
            }
        }
    }
}

/* _check_enemies_collision 5:BE49 -- the helper every MM1 AI calls: pending
 * damage, horizontal move with wall probe, off-screen delete, vertical move
 * with landing or gravity, y-range delete.  Returns 1 if deleted (MM1's C). */
static uint8_t m1_cec(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t s = o->cur;
    uint8_t a = 0u;
    o->ztsa[0] = o->ztsa[1] = 0u;
    if (o->flag[s] & M1F_HIT) { a = m1_weapon_hit(frame, s); }
    o->thread[s - 0x10u] = a;
    if (o->frozen[s] == 0u) {
        if (o->flag[s] & M1F_RIGHT) { m1_rightward(frame, s); } else { m1_leftward(frame, s); }
        o->screen[s] = s_ip_screen;  o->x[s] = s_ip_x;  o->xf[s] = s_ip_xf;
    }
    {   /* on the camera's screen span? (x - scroll_x, screen - zscreen) */
        uint16_t rel = (uint16_t)(((o->screen[s] << 8) | o->x[s]) -
                                  ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
        if ((rel >> 8) != 0u) { m1_delete(o, s); return 1u; }
    }
    if (o->frozen[s] != 0u) { return 0u; }
    if (o->flag[s] & (M1F_MAP | M1F_TEMPORARY)) {
        m1_vertical(frame, s);
        if (o->ztsa[1] == 0xFFu) { m1_delete(o, s); return 1u; }
    } else {
        if (m1_run_ycoord(o, s)) { m1_delete(o, s); return 1u; }
        o->yf[s] = s_ip_yf;  o->y[s] = s_ip_y;
    }
    return 0u;
}

/* _enemies_immnue_hit 5:BF52: the hit does nothing -- "tink": a queued
 * enemy_hit becomes enemy_immune, else one is appended. */
static void m1_immune_hit(MM2FrameState *frame, uint8_t s)
{
    uint8_t k;
    frame->mm1obj.flag[s] &= (uint8_t)~M1F_HIT;
    for (k = 0u; k < frame->z66_audio_idx; ++k) {
        if (frame->audio_queue_0580[k] == M1S_ENEMY_HIT) {
            frame->audio_queue_0580[k] = M1S_ENEMY_IMMUNE;
            return;
        }
    }
    mm1_track_push(frame, M1S_ENEMY_IMMUNE);
}

/* _check_enemies 7:F516: the first live enemy-type slot in [from, $20) with
 * this id, or $FF. */
static uint8_t m1_check_enemies(const Mm1ObjState *o, uint8_t from, uint8_t id)
{
    uint8_t x;
    for (x = from; x < MM1_OBJ_SLOTS; ++x) {
        if (o->ptr[x] == 0xFFu && o->id[x] == id && o->y[x] != 0xF8u) { return x; }
    }
    return 0xFFu;
}

/* _check_immnue_hit 5:AFA3: closed (frame 0) and hit -> no damage, "tink". */
static void m1_immune_check(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if ((o->fst[s] & 0xF0u) == 0u && (o->flag[s] & M1F_HIT)) { m1_immune_hit(frame, s); }
}

/* ── Enemy AIs (engine/enemies.asm, bank 5) ──────────────────────────────── */

/* Bunby Heli / Blader, id $00: 5:AAD1 */
static void m1_ai_bunby(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->t[s] == 0u) {
        uint8_t d = m1_face(o, s), dy, below;
        uint16_t v;
        if (d >= 0x28u) { m1_cec(frame); return; }
        below = (uint8_t)(o->y[0] >= o->y[s]);
        dy = (uint8_t)(o->y[0] - o->y[s]);
        if (!below) { dy = (uint8_t)(0u - dy); }
        v = m1_div(dy, 0x18u);
        o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
        if (below) { m1_neg_ys(o, s); }
        o->t[s] = 0x33u;
        o->xs[s] = o->xsf[s] = 0u;
    }
    if (o->t[s] >= 0x1Bu) {
        m1_add_xs(o, s, 0x0018u);
    } else {
        if (o->t[s] == 0x1Au) { m1_neg_ys(o, s); }
        m1_add_xs(o, s, 0x0004u);
    }
    o->t[s]--;
    if (o->t[s] == 0u) { o->ys[s] = o->ysf[s] = 0u; o->xs[s] = 0x01u; o->xsf[s] = 0x20u; }
    m1_cec(frame);
}

/* Kamadoma $02 (5:ABF6) / Big Eye $09 (5:ABF2): 5:ABF8 */
static void m1_ai_hopper(MM2FrameState *frame, uint8_t s, uint8_t base, uint8_t nmi_frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->fst[s] >= 0x10u) {                             /* airborne */
        uint8_t falling;
        if ((nmi_frame & 3u) == 0u) { return; }
        falling = (uint8_t)(o->ys[s] & 0x80u);
        m1_cec(frame);
        if (falling && o->ztsa[1] != 0u) {                /* landed */
            if (o->id[s] == 0x09u) { mm1_track_push(frame, M1S_BIG_EYE); }
            o->t[s] = 0x0Fu;
            o->xs[s] = o->xsf[s] = 0u;
            o->fst[s] = 0u;
        } else {
            if (o->id[s] == 0x1Bu) { return; }
            o->fst[s] = 0x10u;
        }
        return;
    }
    {
        uint8_t a = 0u;
        o->t[s]--;
        if (o->t[s] == 0u) {
            m1_face(o, s);
            m1_speed_init(o, s, (uint8_t)(((o->zrandom & 1u) << 2) + base));
            a = 0x10u;
        }
        o->fst[s] = a;
        m1_cec(frame);
    }
}

/* Adhering Suzy $04 / $21: 5:ACCA */
static void m1_ai_suzy(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t save = o->ys[s];
    if (m1_cec(frame)) { return; }
    if (o->id[s] == 0x1Bu) { return; }
    o->ys[s] = save;  o->ysf[s] = 0u;
    if (o->t[s] != 0u) {
        o->t[s]--;
        if (o->t[s] == 0u) {
            o->fst[s] = 0x30u;
            o->flag[s] ^= M1F_RIGHT;
            m1_neg_ys(o, s);
            return;
        }
    } else if ((o->ztsa[0] | o->ztsa[1]) != 0u) {
        o->fst[s] = 0x10u;
        o->t[s] = m1rd(5u, (uint16_t)(M1_B5_SUZY_WAIT + (o->zrandom & 1u)));
    }
    if ((o->fst[s] & 0x10u) == 0u) { o->fst[s] &= 0xF0u; }
}

/* _enemies_killing_loop 5:ADD4 on slot x.  Returns 1 if it ends the whole AI
 * (MM1 pops the caller's return address). */
static uint8_t m1_killing_loop(MM2FrameState *frame, uint8_t x)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->flag[x] & M1F_MISC) { o->y[x] = 0xF8u; return 1u; }
    o->t[x]--;
    if (o->t[x] != 0u) {             /* invisible: ride along with Mega Man */
        o->y[x] = 0xD8u;  o->x[x] = o->x[0];  o->screen[x] = o->screen[0];
        return 1u;
    }
    o->flag[x] = M1F_MEGAMAN | M1F_SHOOTABLE;              /* back, at the right edge */
    {
        uint16_t e = (uint16_t)(((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo) + 0xF8u);
        o->x[x] = (uint8_t)e;  o->screen[x] = (uint8_t)(e >> 8);
    }
    return 0u;
}

/* _enemies_explosion 5:AEFD + _create_explosion_object 7:F841: twelve $28
 * pieces flying out from the current object -- the first in its own slot,
 * the rest in free ones while there are any. */
static void m1_enemies_explosion(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t src = o->cur, x = o->cur;
    int i = 0x0B;
    for (;;) {
        o->y[x] = o->y[src];  o->x[x] = o->x[src];  o->screen[x] = o->screen[src];
        o->ptr[x] = 0xFFu;
        o->xsf[x] = m1rd(7u, (uint16_t)(0xF88Au + i));
        o->xs[x]  = m1rd(7u, (uint16_t)(0xF896u + i));
        o->ysf[x] = m1rd(7u, (uint16_t)(0xF8A2u + i));
        o->ys[x]  = m1rd(7u, (uint16_t)(0xF8AEu + i));
        o->flag[x] = (uint8_t)(m1rd(7u, (uint16_t)(0xF8BAu + i)) | M1F_MEGAMAN);
        o->fst[x] = 0x10u;
        o->frozen[x] = o->t[x] = 0u;
        o->id[x] = 0x28u;
        if (--i < 0) { break; }
        x = m1_free_slot(o, 0x10u);
        if (x == 0xFFu) { break; }
    }
    mm1_track_push(frame, M1S_EXPLOSION);
}

/* _enemies_loop_on_screen 5:AEA6: an enemy that comes back.  0 = it is
 * visible (carry on); 1 = run the invisible path on slot *px -- itself if it
 * left the screen (it comes straight back at the right edge), or an
 * invisible child riding with Mega Man for $48 frames if it was killed (a
 * Killer Bomb bursts first); 2 = no slot for the child (the AI ends). */
static uint8_t m1_loop_on_screen(MM2FrameState *frame, uint8_t s, uint8_t *px)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t reg = o->registry[s - 0x10u], id = o->id[s], deleted, x = s, a;
    deleted = m1_cec(frame);
    if ((o->flag[s] & M1F_MISC) || (!deleted && o->id[s] != 0x1Bu)) { return 0u; }
    if (deleted) {
        a = 0x01u;
    } else {
        if (id == 0x08u) { m1_enemies_explosion(frame); }
        x = m1_generate(frame, 0x00u);
        if (x == 0xFFu) { return 2u; }
        o->flag[x] = M1F_INVISIBLE;
        a = 0x48u;
    }
    o->t[x] = a;  o->frozen[x] = 0u;  o->id[x] = id;
    o->registry[x - 0x10u] = reg;  o->hp[x] = 0x14u;
    *px = x;
    return 1u;
}

/* Mambu $0A: 5:AE11. */
static void m1_ai_mambu(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x = s, t;
    if (o->frozen[s] != 0u) { m1_cec(frame); return; }    /* _check_frozen_collision */
    if ((o->flag[s] & M1F_INVISIBLE) == 0u) {
        uint8_t r;
        o->t[s]++;
        m1_immune_check(frame, s);
        r = m1_loop_on_screen(frame, s, &x);
        if (r == 2u) { return; }
        if (r == 0u) { goto visible; }
    }
    /* @invisible */
    if (m1_killing_loop(frame, x)) { return; }
    o->y[x] = 0x80u;  o->xsf[x] = 0x20u;  o->xs[x] = 0x01u;  o->ysf[x] = o->ys[x] = 0u;
    return;
visible:
    t = o->t[s];
    if (t < 0x38u) { o->fst[s] &= 0xF0u; return; }
    if (t == 0x38u) { o->xs[s] = o->xsf[s] = 0u; o->fst[s] = 0x10u; return; }
    if (t < 0x48u) { o->fst[s] &= 0xF0u; return; }
    if (t == 0x48u) {
        uint8_t y;
        if (o->frozen[s] != 0u) { return; }
        for (y = 0x1Cu; y < 0x3Cu; y = (uint8_t)(y + 4u)) {
            uint8_t c = m1_generate(frame, 0x2Du);
            if (c == 0xFFu) { return; }
            m1_speed_init(o, c, y);
            o->flag[c] ^= (uint8_t)((y + 0x10u) & 0x40u);
        }
        return;
    }
    if (t < 0x58u) { o->fst[s] &= 0xF0u; return; }
    o->xsf[s] = 0x20u;  o->xs[s] = 0x01u;  o->t[s] = 0u;  o->fst[s] = 0u;
}

/* Killer Bomb $08 (Pepe $07 shares the respawn): 5:AD77.  Weaves up and
 * down; killed, it bursts into twelve pieces and comes back. */
static void m1_ai_killer_bomb(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x = s;
    if ((o->flag[s] & M1F_INVISIBLE) == 0u) {
        uint8_t r = m1_loop_on_screen(frame, s, &x), k = 0u;
        uint16_t v;
        if (r == 2u) { return; }
        if (r == 0u) {
            if (o->t[s] >= 0x80u) { o->t[s] = 0u; }
            else if (o->t[s] >= 0x40u) { k = 2u; }
            v = (uint16_t)(((o->ys[s] << 8) | o->ysf[s]) +
                           ((m1rd(5u, (uint16_t)(0xADB1u + k + 1u)) << 8) | m1rd(5u, (uint16_t)(0xADB1u + k))));
            o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
            o->t[s]++;
            return;
        }
    }
    if (m1_killing_loop(frame, x)) { return; }
    o->y[x] = (uint8_t)(o->y[0] - ((o->id[x] == 0x07u) ? 0x10u : 0x16u));
    m1_speed_init(o, x, 0x40u);
}

/* $28, a Killer Bomb's explosion piece: 5:B898 */
static void m1_ai_bomb_piece(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (++o->t[s] == 0x0Eu) { o->y[s] = 0xF8u; return; }
    m1_cec(frame);
}

/* Gabyoall $03: 5:AC5E.  Patrols its floor, fast when Mega Man is on it;
 * turns at walls and floor ends; a hit stuns it. */
static void m1_ai_gabyoall(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k = 0u;
    uint16_t v;
    if (o->flag[s] & M1F_HIT) { o->frozen[s] = 0x7Eu; }
    if ((uint8_t)(o->y[s] - 8u) == o->y[0]) { k = 1u; }
    o->xsf[s] = m1rd(5u, (uint16_t)(0xACC6u + k));
    o->xs[s]  = m1rd(5u, (uint16_t)(0xACC8u + k));
    m1_cec(frame);
    if (o->ztsa[0] != 0u) { o->flag[s] ^= M1F_RIGHT; return; }
    k = (o->flag[s] & M1F_RIGHT) ? 0u : 2u;
    v = (uint16_t)(((o->screen[s] << 8) | o->x[s]) +
                   ((m1rd(5u, (uint16_t)(0xACC2u + k)) << 8) | m1rd(5u, (uint16_t)(0xACC3u + k))));
    m1_probe_floor_at(frame, s, (uint8_t)(v >> 8), (uint8_t)v, (uint8_t)(o->y[s] + 6u));
    if (o->ztsa[1] != M1T_BLOCK) { o->flag[s] ^= M1F_RIGHT; }
}

/* Bombombomb $0D: 5:AFB5.  Leaps up out of the pit and bursts into four
 * shards at the top; waits $BB frames below, and while another is still in
 * the air. */
static void m1_ai_bombombomb(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x, z;
    if (o->t[s] == 0u) {
        m1_cec(frame);
        if ((o->ys[s] & 0x80u) == 0u) { return; }        /* still rising */
        x = m1_generate(frame, 0x1Bu);
        if (x != 0xFFu) { o->fst[x]++; m1_clean_speed(o, x); }
        for (z = 4u; z-- > 0u; ) {
            x = m1_generate(frame, 0x26u);
            if (x == 0xFFu) { continue; }                 /* (MM1 writes past the table) */
            m1_clean_speed(o, x);
            m1_speed_init(o, x, (uint8_t)(((z & 0x0Eu) << 1) + 0x44u));
            o->flag[x] = m1rd(5u, (uint16_t)(0xB043u + (z & 1u)));
        }
        o->t[s] = 0xBBu;
        o->flag[s] = (uint8_t)(M1F_MEGAMAN | M1F_INVISIBLE);
        o->y[s] = 0xD8u;
        return;
    }
    if (--o->t[s] == 0u) {
        x = m1_check_enemies(o, 0x10u, 0x0Du);
        while (x != 0xFFu) {
            if ((o->flag[x] & M1F_INVISIBLE) == 0u) { o->t[s]++; m1_cec(frame); return; }
            x = m1_check_enemies(o, (uint8_t)(x + 1u), 0x0Du);
        }
        o->flag[s] = (uint8_t)(M1F_MAP | M1F_MEGAMAN | M1F_TEMPORARY);
        o->ysf[s] = 0xF1u;  o->ys[s] = 0x08u;
    }
    m1_cec(frame);
}

/* $26, a Bombombomb shard: 5:B876 -- bursts where it lands. */
static void m1_ai_shard(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    m1_cec(frame);
    if ((o->ztsa[0] | o->ztsa[1]) == 0u) { return; }
    o->flag[s] = M1F_MEGAMAN;
    o->id[s] = 0x1Bu;
    m1_clean_speed(o, s);
    o->fst[s] = o->t[s] = 0u;
    mm1_track_push(frame, M1S_EXPLOSION);
}

/* Sniper Joe $12: 5:B054.  Shield up he blocks shots; shoots, jumps, and
 * leaps at Mega Man if he gets behind him. */
static void m1_joe_chase(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t z = (uint8_t)(m1_face(o, s) + 0x38u);
    if (o->flag[s] & M1F_RIGHT) {
        uint16_t v = m1_div(z, 0x2Au);
        o->fst[s] = 0u;
        o->ysf[s] = 0x85u;  o->ys[s] = 0x05u;
        o->xsf[s] = (uint8_t)v;  o->xs[s] = (uint8_t)(v >> 8);
    }
    m1_cec(frame);
}
static void m1_ai_sniper_joe(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t a = (uint8_t)(o->fst[s] & 0xF0u), r, k;
    if (a == 0x30u) {                                     /* shield up */
        if (o->flag[s] & M1F_HIT) { o->t[s] = 0x20u; m1_immune_hit(frame, s); }
        m1_joe_chase(frame, s);
    } else if (a == 0x00u) {                              /* in the air */
        m1_cec(frame);
        if (o->ztsa[1] == 0u) { goto running; }
        o->xs[s] = o->xsf[s] = 0u;
        goto random_ai;
    } else {
        uint8_t eq20 = (uint8_t)(a == 0x20u);
        m1_joe_chase(frame, s);
        if (!eq20) { return; }
        if (o->t[s] == 0x10u) {
            uint8_t c = m1_generate(frame, 0x1Au);
            if (c != 0xFFu) { m1_speed_init(o, c, 0x24u); }
        }
    }
    if (--o->t[s] != 0u) { goto running; }
random_ai:
    r = m1_rnd(o, 6u);
    k = (r & 1u) ? 0u : ((r & 2u) ? 2u : 1u);
    if (k == 2u) { o->ysf[s] = 0xCCu;  o->ys[s] = 0x04u; }
    o->fst[s] = m1rd(5u, (uint16_t)(0xB0DAu + k));
    o->t[s]   = m1rd(5u, (uint16_t)(0xB0DDu + k));
running:
    o->fst[s] &= 0xF0u;
}

/* Blaster $0B/$17/$22/$23: 5:AF26 */
static void m1_ai_blaster(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->frozen[s] != 0u) { m1_cec(frame); return; }
    m1_immune_check(frame, s);
    m1_cec(frame);
    o->t[s]++;
    if (o->fst[s] >= 0x40u) {
        if (o->fst[s] >= 0x60u) { o->fst[s] = 0u; o->t[s] = 0u; }
        return;
    }
    if (o->fst[s] < 0x30u) {
        if (o->t[s] < 0x4Du) { o->fst[s] = 0u; }
        return;
    }
    if (o->fst[s] == 0x30u) { o->t[s] = 0u; }
    if ((o->t[s] & 0x1Fu) == 0u) {
        uint8_t c = m1_generate(frame, 0x2Du);
        if (c != 0xFFu) {
            o->x[c] = (uint8_t)(o->x[c] + ((o->flag[s] & M1F_RIGHT) ? 7u : (uint8_t)-7));
            m1_speed_init(o, c, (uint8_t)((o->t[s] >> 3) + 0x0Cu));
        }
        if (o->t[s] == 0x60u) { o->fst[s] = 0x40u; return; }
    }
    o->fst[s] = 0x31u;
}

/* Screw Bomber $05 (ground, 5:B2CA) / $16 (ceiling, 5:B2D6): 5:B2E2 */
static void m1_ai_screw(MM2FrameState *frame, uint8_t s, uint8_t ceiling)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t z0d = ceiling ? 0xF8u : 0x08u;
    uint8_t z0e = ceiling ? 9u : 8u;
    uint8_t z0f = ceiling ? 0xFCu : 0x04u;
    if (o->frozen[s] != 0u) { m1_cec(frame); return; }
    if (o->fst[s] == 0u || o->fst[s] == 1u) {
        uint8_t d;
        if (o->t[s] != 0u) { o->fst[s] = 0u; goto anim_end; }
        d = m1_face(o, s);
        o->flag[s] &= (uint8_t)~M1F_RIGHT;
        if (d >= 0x50u) { o->fst[s] = 0u; goto done; }
        o->fst[s] = 0x10u;
        o->y[s] = (uint8_t)(o->y[s] - z0d);
        o->t[s] = 0x60u;
        goto anim_end;
    }
    {
        uint8_t was = o->fst[s];
        if (was == 0x50u) { o->fst[s] = 0x20u; }
        if (was >= 0x50u) { goto anim_end; }
    }
    if (o->t[s] == 0u) {
        o->t[s] = m1rd(5u, (uint16_t)(M1_B5_SCREW_COOLDOWN + m1_rnd(o, 3u)));
        o->fst[s] = 0x50u;
        goto anim_end;
    }
    if ((o->t[s] & 0x1Fu) == 0u) {
        int k;
        for (k = (int)z0e; k >= 0; k -= 2) {
            uint8_t c = m1_generate(frame, 0x2Du);
            if (c == 0xFFu) { break; }
            o->y[c] = (uint8_t)(o->y[c] - z0f);
            o->flag[c] = m1rd(5u, (uint16_t)(M1_B5_SCREW_FLAG + k));
            m1_speed_init(o, c, m1rd(5u, (uint16_t)(M1_B5_SCREW_SPEED + k)));
        }
    }
    goto run;
anim_end:
    if (o->fst[s] == 0x60u) { o->y[s] = (uint8_t)(o->y[s] + z0d); }
run:
    o->t[s]--;
done:
    m1_cec(frame);
}

/* Super Cutter standby $1C: 5:B6CF */
static void m1_ai_cutter_standby(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->t[s] == 0u) {
        uint8_t d = m1_face(o, s);
        uint16_t v;
        uint8_t c;
        if (d >= 0x50u) { m1_cec(frame); return; }
        v = m1_div(d, 0x33u);
        c = m1_generate(frame, 0x11u);
        if (c != 0xFFu) {
            o->flag[c] |= (uint8_t)(M1F_SHOOTABLE | M1F_TEMPORARY);
            m1_speed_init(o, c, 0x70u);
            o->xs[c] = (uint8_t)(v >> 8);  o->xsf[c] = (uint8_t)v;
        }
        o->t[s] = 0x20u;
    }
    o->t[s]--;
    m1_cec(frame);
}

/* Watcher $06: 5:AD28.  Drifts toward Mega Man's height; the eye opens
 * (-> $2A) once he is within $28 px of it, unless it has fired (MISC). */
static void m1_ai_watcher(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if ((o->fst[s] & 0xF0u) == 0u) {
        uint8_t close = 0u;
        if ((o->flag[s] & M1F_MISC) == 0u) {
            uint8_t y = 0u, d = (uint8_t)(o->y[0] - o->y[s]);
            if (o->y[0] < o->y[s]) { d = (uint8_t)(0u - d);  y = 2u; }
            o->ysf[s] = m1rd(5u, (uint16_t)(M1_B5_WATCHER_YS + y));
            o->ys[s]  = m1rd(5u, (uint16_t)(M1_B5_WATCHER_YS + y + 1u));
            close = (uint8_t)(d < 0x28u);
        }
        if (!close) { o->fst[s] = 0u; }          /* @run_close_anim */
    }
    m1_cec(frame);
    if (o->fst[s] == 0x20u) { o->id[s] = 0x2Au;  o->fst[s] = 0u; }
}

/* Watcher, eye open ($2A): 5:B8AF.  After $10 frames in range, two bolts
 * ($2B) sideways; then it turns away at double speed, closed for good. */
static void m1_ai_watcher_move(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t d;
    (void)m1_face(o, s);
    d = (uint8_t)(o->y[0] - o->y[s]);
    if (o->y[0] < o->y[s]) { d = (uint8_t)(0u - d); }
    if (d < 0x28u) {
        if (o->t[s] != 0x10u) { o->t[s]++;  m1_cec(frame);  return; }
        if (d >= 0x1Cu) { m1_cec(frame);  return; }
        {
            int z;
            for (z = 1; z >= 0; --z) {
                uint8_t c = m1_generate(frame, 0x2Bu);
                if (c == 0xFFu) { break; }
                m1_clean_speed(o, c);
                o->y[c] = (uint8_t)(o->y[c] + m1rd(5u, (uint16_t)(M1_B5_WATCHER_BOLT_DY + z)));
                o->xs[c] = 0x04u;
            }
        }
        m1_neg_ys(o, s);
        o->ys[s] = (uint8_t)((o->ys[s] << 1) | (o->ysf[s] >> 7));
        o->ysf[s] = (uint8_t)(o->ysf[s] << 1);
        o->flag[s] |= M1F_MISC;
    }
    o->fst[s] = 0x30u;                             /* @run */
    o->id[s] = 0x06u;
}

/* Elec's beam throwers $0C/$24 (long) and $19/$25 (short): 5:B3B0.  On for
 * $3F frames (touch only), off for $50. */
static void m1_ai_thrower(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->flag[s] & M1F_INVISIBLE) {
        if (--o->t[s] != 0u) { m1_cec(frame); return; }
        o->flag[s] = (uint8_t)((o->flag[s] & (M1F_MAP | M1F_MEGAMAN | M1F_SHOOTABLE | M1F_MISC)) | M1F_MEGAMAN);
        o->t[s] = 0x3Fu;
        m1_cec(frame);
        if ((o->id[s] & 1u) == 0u && m1_stage(frame) == 4) { mm1_track_push(frame, M1S_MAGNET_BEAM); }
        return;
    }
    if (--o->t[s] == 0u) {
        o->flag[s] = (uint8_t)((o->flag[s] | M1F_INVISIBLE) &
                               (M1F_TEMPORARY | M1F_INVISIBLE | M1F_RIGHT | M1F_HIT));
        o->t[s] = 0x50u;
    }
    m1_cec(frame);
}

/* _replace_special_blockset 7:? : record rec's type; returns its block
 * sprite's place (x1|8, y1|$0B). */
static void m1_sblk_set_type(MM2FrameState *frame, uint8_t rec, uint8_t type,
                             uint8_t *cx, uint8_t *cy)
{
    const uint8_t *t = m1_sbt(frame);
    if (t == NULL) { *cx = *cy = 0u; return; }
    m1_sb_poke(frame, (uint16_t)(MM1_SPECIAL_BLOCKS_OFFSET + 1u + rec), type);
    *cx = (uint8_t)(t[1u + rec + 2u] | 0x08u);
    *cy = (uint8_t)(t[1u + rec + 3u] | 0x0Bu);
}

/* Appearing-block generator $10: 5:B3F9 (Ice screens $0A/$0B, Elec $05/$06,
 * by the camera's screen).  Each step makes one special block solid and
 * puts a block ($27) over it. */
static void m1_ai_block_gen(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t y, e, nt, rec, cx, cy, c;
    uint16_t tab;
    if (o->t[s] == 0xBBu) { o->hp[s] = 0u; }
    if (--o->t[s] != 0u) { m1_cec(frame); return; }
    if (m1_stage(frame) == 1) { y = (frame->z20_scroll_x_hi == 0x0Au) ? 0u : 2u; }
    else                      { y = (frame->z20_scroll_x_hi == 0x05u) ? 4u : 6u; }
    tab = m1word(5u, (uint16_t)(M1_B5_APPEAR_PTRS + y));
    e = (uint8_t)(o->hp[s] << 1);
    o->hp[s]++;
    nt = m1rd(5u, (uint16_t)(tab + e));
    if (nt == 0xFFu) { o->hp[s] = 0u;  nt = 0x3Fu; }
    o->t[s] = nt;
    rec = m1rd(5u, (uint16_t)(tab + (uint8_t)(e + 1u)));
    m1_sblk_set_type(frame, rec, 0x01u, &cx, &cy);
    c = m1_generate(frame, 0x27u);
    if (c != 0xFFu) {
        m1_clean_speed(o, c);
        o->flag[c] = 0u;
        o->t[c] = 0x70u;
        o->x[c] = cx;  o->y[c] = cy;
        o->hp[c] = rec;
        mm1_track_push(frame, M1S_APPEARING_BLOCK);
    }
    m1_cec(frame);
}

/* Appearing block $27: 5:B4C2.  Holds its last frame; after $70 frames (or
 * off the screen) the special block goes again. */
static void m1_ai_block(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t cx, cy;
    if ((o->fst[s] & 0xF0u) == 0x50u) { o->fst[s] = 0x50u; }
    if (--o->t[s] != 0u && !m1_cec(frame)) { return; }
    m1_sblk_set_type(frame, o->hp[s], 0x00u, &cx, &cy);
    m1_delete(o, s);
}

/* Fireball $0E: 5:B4E6 (Fire screens $0A/$0B, from the wave records).  Down,
 * across, down, across and into the lava, then again from the top; on
 * screen $0A just a drip. */
static void m1_ai_fireball(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t c;
    if (o->screen[s] == 0x0Au) { o->t[s] = 0x06u; }
    c = m1rd(5u, (uint16_t)(M1_B5_FIREBALL_COORD + o->t[s]));
    if (o->t[s] & 1u) {                               /* across */
        uint8_t turn;
        if (o->fst[s] == 0u) { o->fst[s] = 0x30u; }
        turn = (o->flag[s] & M1F_RIGHT) ? (uint8_t)(c < o->x[s]) : (uint8_t)(c >= o->x[s]);
        if (turn) {
            o->x[s] = c;
            o->fst[s] = 0u;
            o->flag[s] |= M1F_TEMPORARY;
            m1_speed_init(o, s, 0x68u);
            o->t[s]++;
        }
    } else {                                          /* down */
        if (o->fst[s] == 0x30u) { o->fst[s] = 0u; }
        if (c < o->y[s]) {
            o->y[s] = c;
            o->fst[s] = 0x30u;
            o->flag[s] = (uint8_t)((o->flag[s] ^ M1F_RIGHT) & (uint8_t)~M1F_TEMPORARY);
            m1_speed_init(o, s, 0x60u);
            o->t[s]++;
        }
    }
    if (o->y[s] >= 0xD8u) {                           /* in the lava: from the top */
        o->x[s] = m1rd(5u, (uint16_t)(M1_B5_FIREBALL_START + (uint8_t)(o->screen[s] - 0x0Au)));
        o->y[s] = 0x04u;
        o->t[s] = 0u;
        m1_speed_init(o, s, 0x2Cu);
    }
    m1_cec(frame);
}

/* The flame pillar's special block (@find_flame_pillar_index): its record,
 * keyed by (x & $F0) | screen. */
static uint8_t m1_pillar_record(const MM2FrameState *frame, uint8_t s)
{
    const Mm1ObjState *o = &frame->mm1obj;
    uint8_t key = (uint8_t)((o->x[s] & 0xF0u) | o->screen[s]), y = 0u;
    /* Wily 1's own table (its screens are past $0F: the key's bits overlap,
     * as in MM1). */
    uint16_t tab = (m1_stage(frame) == 6) ? M1_B5_PILLAR_KEYS_W1 : M1_B5_PILLAR_KEYS;
    do {
        if (m1rd(5u, (uint16_t)(tab + y)) == key) { break; }
    } while (++y != 0u);
    return (uint8_t)(y * 6u);
}

/* _fire_block_frozen / _fire_block_restored 7:C63F/C64A: a pillar's block
 * spans [y1, y2): y1 = v makes it solid; y1 = y2 empties it. */
static void m1_fire_block(MM2FrameState *frame, uint8_t rec, int v)
{
    const uint8_t *t = m1_sbt(frame);
    if (t == NULL) { return; }
    m1_sb_poke(frame, (uint16_t)(MM1_SPECIAL_BLOCKS_OFFSET + 1u + rec + 3u),
               (v < 0) ? t[1u + rec + 5u] : (uint8_t)v);
}

/* Flame Pillar $0F: 5:B59B.  Rises 64 px, holds, sinks, hides; the Ice
 * Slasher freezes it into a solid block for as long as it stays frozen. */
static void m1_ai_flame_pillar(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->flag[s] & M1F_INVISIBLE) {
        if (--o->t[s] == 0u) {
            o->flag[s] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
            o->ys[s] = 0x02u;
            o->t[s] = 0x20u;
        }
        goto nz;
    }
    if (o->flag[s] & M1F_HIT) {
        o->flag[s] = 0u;                          /* never damaged */
        if (m1_player_weapon(frame) == 2u) {       /* the Ice Slasher */
            uint8_t y0 = o->y[s], lo;
            o->y[s] = (uint8_t)(y0 & 0xF0u);
            lo = (uint8_t)(y0 & 0x0Fu);
            if (o->ys[s] & 0x80u) {               /* sinking: round down */
                if (lo == 0u) { goto skip; }
                lo = (uint8_t)((lo ^ 0x0Fu) + 1u);
                o->y[s] = (uint8_t)(o->y[s] + 0x10u);
            }
            o->t[s] = (uint8_t)(o->t[s] - (uint8_t)((lo & 0x0Fu) >> 1));
        skip:
            m1_fire_block(frame, m1_pillar_record(frame, s), (uint8_t)(o->y[s] - 0x20u));
            goto check_frozen;
        }
    }
    if (o->frozen[s] != 0u) { goto check_frozen; }
    o->flag[s] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
    if (o->fst[s] == 0x30u) { o->fst[s] = 0u; }
    if (--o->t[s] == 0u) {
        if (o->ys[s] == 0u)          { o->ys[s] = 0xFEu;  o->t[s] = 0x20u; }
        else if (!(o->ys[s] & 0x80u)) { o->ys[s] = 0u;    o->t[s] = 0x20u; }
        else { o->ys[s] = 0u;  o->flag[s] = M1F_INVISIBLE;  o->t[s] = 0x18u; }
    }
    goto nz;
check_frozen:
    if (o->frozen[s] == 1u) { m1_fire_block(frame, m1_pillar_record(frame, s), -1); }
    o->fst[s] = 0x30u;
nz:
    if (m1_cec(frame)) { m1_fire_block(frame, m1_pillar_record(frame, s), -1); }
}

/* Changkey (Tackle Fire) $31: 5:BB3F.  Rises from the lava with two embers,
 * waits at the top, rains three embers across the screen, sinks back. */
static void m1_ai_changkey(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t t = o->t[s], c;
    if (t == 0u) { m1_cec(frame); return; }
    if (o->ys[s] & 0x80u) {                           /* @dropping */
        if (o->y[s] >= 0xDCu) {
            o->y[s] = 0xE0u;
            m1_clean_speed(o, s);
            o->t[s] = 0x1Bu;
        }
        m1_cec(frame);
        return;
    }
    if (t == 0xFFu) {                                 /* @had_last */
        if (o->y[s] < 0x07u) {
            m1_clean_speed(o, s);
            o->y[s] = 0x04u;
            o->flag[s] = M1F_INVISIBLE;
            o->t[s] = 0x83u;
        }
        m1_cec(frame);
        return;
    }
    if (t >= 0x83u) {                                 /* @on_top */
        uint8_t r;
        int k;
        if (t != 0xFEu) { o->t[s]++;  m1_cec(frame);  return; }
        o->ys[s] = 0xFFu;  o->ysf[s] = 0x10u;
        r = o->zrandom;
        for (k = 2; k >= 0; --k) {
            uint16_t v;
            c = m1_generate(frame, 0x31u);
            if (c == 0xFFu) { return; }
            m1_speed_init(o, c, 0x74u);
            v = (uint16_t)(frame->z1f_scroll_x_lo + m1rd(5u, (uint16_t)(M1_B5_CHANGKEY_X + k)));
            o->x[c] = (uint8_t)v;
            o->screen[c] = (uint8_t)(frame->z20_scroll_x_hi + (v >> 8));
            o->flag[c] = (uint8_t)(((r & 1u) ? M1F_RIGHT : 0u) | M1F_MEGAMAN | M1F_SHOOTABLE);
            r >>= 1;
        }
        return;
    }
    if (t == 0x08u) {                                 /* the launcher rises */
        o->t[s] = 0u;
        o->flag[s] = M1F_MEGAMAN;
        m1_speed_init(o, s, 0x1Cu);
    } else if ((t & 7u) == 0u) {                      /* a rising ember */
        c = m1_generate(frame, 0x31u);
        if (c != 0xFFu) { m1_speed_init(o, c, 0x1Cu); }
    }
    o->t[s]--;
    m1_cec(frame);
}

/* Fire's lava palette cycler $32: 7:F3BD (never moves, never deleted). */
static void m1_ai_palette_cycler(MM2FrameState *frame, uint8_t s, uint8_t nmi_frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t a, base, i;
    if ((nmi_frame & 7u) != 0u) { return; }
    a = (uint8_t)(o->t[s] - 1u);
    if (a >= 3u) { a = 2u; }
    o->t[s] = a;
    base = (m1_stage(frame) == 3) ? a : (uint8_t)(a + 5u);
    if (s_m1_nmi == NULL) { return; }
    for (i = 0u; i < 3u; ++i) {
        uint8_t v = m1rd(7u, (uint16_t)(M1_B7_LAVA_PALETTE + base + i)), k = (uint8_t)(13u + i);
        s_m1_nmi->pal_out_0356[k]         = v;
        s_m1_nmi->nmi_palette_stream[k]   = v;
        s_m1_nmi->pal_table_0376[k]       = v;
        s_m1_nmi->pal_table_0376[16u + k] = v;
        s_m1_nmi->pal_table_0376[32u + k] = v;
        s_m1_nmi->pal_table_0376[48u + k] = v;
    }
}

/* Metall $01: 5:AB79.  Hides under its helmet (a hit tinks); Mega Man
 * within $58 px opens it, and it fires three bullets ($2D). */
static void m1_ai_metall(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t y;
    if (o->frozen[s] != 0u) { m1_cec(frame); return; }    /* _check_frozen_collision */
    if ((o->fst[s] & 0xF0u) == 0u) {                        /* @closed */
        uint8_t d = m1_face(o, s);
        y = 0u;
        if (o->t[s] == 0u) {
            if (d >= 0x58u) { goto dont_shoot; }
            o->t[s] = 0x20u;
            y = 0x10u;
        }
    } else {
        y = 0x10u;
        if (o->t[s] == 0u) {                                /* @next_random */
            o->t[s] = m1rd(5u, (uint16_t)(M1_B5_METALL_WAIT + m1_rnd(o, 3u)));
            y = 0u;
        } else if (o->t[s] == 0x10u) {                      /* shoot three */
            int z;
            for (z = 2; z >= 0; --z) {
                uint8_t c = m1_generate(frame, 0x2Du);
                if (c == 0xFFu) { break; }
                o->y[c] = (uint8_t)(o->y[c] - 0x04u);
                m1_speed_init(o, c, (uint8_t)(z * 4 + 0x4C));
            }
        }
    }
    o->t[s]--;
dont_shoot:
    o->fst[s] = y;
    m1_immune_check(frame, s);
    m1_cec(frame);
}

/* Picket Man $15: 5:B23C.  Guards, then throws 5 or 10 pickaxes ($2E) in
 * arcs that land on Mega Man. */
static void m1_ai_picket(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t d = m1_face(o, s), a;
    if ((o->fst[s] & 0xF0u) == 0u) { a = 0u; goto reset_anim; }
    a = o->fst[s];
    if (a == 0x20u) {                                  /* the throw frame */
        uint8_t c = m1_generate(frame, 0x2Eu);
        if (c != 0xFFu) {
            uint16_t v;
            o->flag[c] |= M1F_TEMPORARY;
            m1_speed_init(o, c, 0x70u);
            v = m1_div(d, 0x27u);
            o->xsf[c] = (uint8_t)v;  o->xs[c] = (uint8_t)(v >> 8);
        }
        o->t[s]--;
        goto nz;
    }
    if (a != 0x30u) { goto nz; }
    if (o->t[s] != 0u) { o->fst[s] = 0x10u; goto nz; }   /* throw again */
    o->t[s] = m1rd(5u, (uint16_t)(M1_B5_PICKET_TIMES + 2u + (o->zrandom & 1u)));   /* cooldown */
    a = 0u;
reset_anim:
    o->fst[s] = a;
    if (--o->t[s] == 0u) {
        o->fst[s] = 0x10u;
        o->t[s] = m1rd(5u, (uint16_t)(M1_B5_PICKET_TIMES + (o->zrandom & 1u)));
    }
nz:
    m1_immune_check(frame, s);
    m1_cec(frame);
    if (o->ztsa[1] != 0u) { m1_clean_speed(o, s); }
}

/* _foot_holder_collision 5:B1AE: something Mega Man can stand on this
 * frame, for the MM2 player (mm2_boss_hitscan_l8cf4). */
static void m1_foot_holder(Mm1ObjState *o, uint8_t s, uint8_t dir)
{
    uint8_t n = o->fh_n;
    if (n >= (uint8_t)(sizeof o->fh_x / sizeof o->fh_x[0])) { return; }
    o->fh_screen[n] = o->screen[s];
    o->fh_x[n] = o->x[s];
    o->fh_y[n] = (uint8_t)(o->y[s] - 0x08u);
    o->fh_dir[n] = (uint8_t)(dir & M1F_RIGHT);
    o->fh_xs = o->xs[s];  o->fh_xsf = o->xsf[s];
    o->fh_n = (uint8_t)(n + 1u);
}

/* Track platform $2C: 5:B921 (Guts screens 2-4).  Runs its rail (t bit 6 =
 * direction, hp = which platform, ysf = the drop-list cursor), tilting at
 * the gaps; flat and on the screen, Mega Man can ride it.  Never deleted
 * off the screen. */
static uint8_t m1_track_ge(const Mm1ObjState *o, uint8_t s, uint8_t x, uint8_t screen)
{
    return (uint8_t)(((screen << 8) | x) >= ((o->screen[s] << 8) | o->x[s]));
}

static void m1_ai_track_platform(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t right = (uint8_t)(o->t[s] & M1F_RIGHT), k = right ? 3u : 0u, turn, old;
    uint16_t drops, rl, rel;
    uint32_t v = ((uint32_t)o->screen[s] << 16 | (uint32_t)o->x[s] << 8 | o->xf[s]) +
                 ((uint32_t)m1rd(5u, (uint16_t)(M1_B5_TRACK_STEP + k + 2u)) << 16 |
                  (uint32_t)m1rd(5u, (uint16_t)(M1_B5_TRACK_STEP + k + 1u)) << 8 |
                  m1rd(5u, (uint16_t)(M1_B5_TRACK_STEP + k)));
    o->xf[s] = (uint8_t)v;  o->x[s] = (uint8_t)(v >> 8);  o->screen[s] = (uint8_t)(v >> 16);
    rel = (uint16_t)(((o->screen[s] << 8) | o->x[s]) -
                     ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
    o->flag[s] = ((rel >> 8) == 0u && (uint8_t)rel < 0xF8u && (uint8_t)rel >= 0x10u) ? 0u : M1F_INVISIBLE;
    drops = m1word(5u, (uint16_t)(M1_B5_TRACK_DROPS + (uint8_t)(o->hp[s] << 1)));
    rl = (uint16_t)(M1_B5_TRACK_RUN + (uint8_t)(o->hp[s] << 2));
    if (!right) {
        if (o->ysf[s] != 0u) {
            uint8_t y = (uint8_t)((uint8_t)(o->ysf[s] - 1u) << 1);
            if (m1_track_ge(o, s, m1rd(5u, (uint16_t)(drops + (uint8_t)(y + 1u))),
                            m1rd(5u, (uint16_t)(drops + y)))) {
                old = o->ysf[s]--;
                o->fst[s] = (old & 1u) ? 0x30u : 0x10u;
            }
        }
        turn = m1_track_ge(o, s, m1rd(5u, rl), m1rd(5u, (uint16_t)(rl + 1u)));
    } else {
        uint8_t y = (uint8_t)(o->ysf[s] << 1);
        if (!m1_track_ge(o, s, m1rd(5u, (uint16_t)(drops + (uint8_t)(y + 1u))),
                         m1rd(5u, (uint16_t)(drops + y)))) {
            old = o->ysf[s]++;
            o->fst[s] = (old & 1u) ? 0x30u : 0x10u;
        }
        turn = (uint8_t)!m1_track_ge(o, s, m1rd(5u, (uint16_t)(rl + 2u)), m1rd(5u, (uint16_t)(rl + 3u)));
    }
    if (turn) { o->t[s] ^= M1F_RIGHT; }
    if ((o->fst[s] & 0x10u) == 0u) { o->fst[s] &= 0xF0u; }
    if ((o->fst[s] & 0xF0u) == 0u && (o->flag[s] & M1F_INVISIBLE) == 0u) {
        m1_foot_holder(o, s, o->t[s]);
    }
}

/* $2F / $30: 5:BA6E / 5:BAD0.  In Guts Man's stage the track platforms'
 * rumble on and off, then gone (so crossing the record again fires again).
 * In Wily 3 (M8) the flood: $2F recolours the tunnel's attribute bytes one a
 * frame, throws four sprays, then pushes Mega Man right for as long as it
 * lives; $30 recolours palette 1 and, on a checkpoint respawn, becomes the
 * flood with the current already on. */
static void m1_flood_attr(uint8_t t)
{
    uint16_t a = (uint16_t)(((0x23u | ((t & 0xF0u) >> 2)) << 8) |
                            ((uint8_t)((t & 0x0Fu) >> 1) | ((t & 1u) ? 0xD8u : 0xE0u)));
    if (s_m1_nmi == NULL || s_m1_nmi->z47_stream_upload_count != 0u) { return; }
    s_m1_nmi->nmi_ld1df_addr_03b6 = (uint8_t)(a >> 8);
    s_m1_nmi->nmi_ld1df_addr_03b7 = (uint8_t)a;
    s_m1_nmi->nmi_ld1df_stream_03b8[0] = 0xAAu;       /* palette 2, all quadrants */
    s_m1_nmi->z47_stream_upload_count = 0x01u;
}

static void m1_ai_track_sound(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t t;
    if (m1_stage(frame) == 5) {
        mm1_track_push(frame, (o->id[s] == 0x2Fu) ? M1S_TRACK_PLATFORM : M1S_MUTE_SFX);
        m1_delete(o, s);
        return;
    }
    if (o->id[s] == 0x30u) {                          /* palette 1 <- the boss room's */
        uint8_t k;
        for (k = 0u; k < 3u; ++k) {
            uint8_t v = m1rd(5u, (uint16_t)(M1_B5_FLOOD_PALETTE + k));
            if (s_m1_nmi != NULL) {
                s_m1_nmi->pal_out_0356[5u + k] = v;
                s_m1_nmi->nmi_palette_stream[5u + k] = v;
                s_m1_nmi->pal_table_0376[5u + k] = v;
            }
        }
        if (frame->zb0_room_index == 0u) { m1_delete(o, s); return; }
        o->id[s]--;                                   /* the flood, running */
        o->t[s] = 0x20u;
        return;
    }
    t = o->t[s];
    if (t == 0u) { mm1_track_push(frame, M1S_FLOOD); }
    else if (t == 0x20u) { goto accelerate; }
    m1_flood_attr(t);                                 /* @start_flood */
    t = ++o->t[s];
    if (t == 0x0Au) {                                 /* _generate_object_flood */
        int n;
        o->screen[s]--;
        o->x[s] = 0x88u;  o->y[s] = 0x68u;
        for (n = 4; n > 0; --n) {
            uint16_t v;
            uint8_t c = m1_generate(frame, 0x00u);
            if (c == 0xFFu) { break; }
            o->ptr[c] = 0x7Bu;
            o->flag[c] = M1F_RIGHT;
            m1_clean_speed(o, c);
            o->xs[c] = 0x10u;
            v = (uint16_t)(o->x[s] + 0x08u);
            o->x[s] = (uint8_t)v;
            o->y[s] = (uint8_t)(o->y[s] + 0x10u + (v >> 8));
        }
        return;
    }
    if (t < 0x10u) { return; }
accelerate:
    /* zalternative_xcoord_speed $01.80, zcurrent_foot_holder_flag right:
     * MM2's L889E adds it to Mega Man's next frame. */
    frame->port_mm1_push = 1u;
    frame->port_mm1_push_dir = M1F_RIGHT;
    frame->port_mm1_push_lo = 0x80u;
    frame->port_mm1_push_hi = 0x01u;
}

/* Foot Holder $13: 5:B117.  Drifts up, down or stays, turns every $80
 * frames with two shots ($2D) either way; Mega Man rides it. */
static void m1_ai_foot_holder(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if ((o->t[s] & 0x3Fu) == 0u) {
        uint8_t k = m1_rnd(o, 3u);
        if (o->y[s] < 0x58u) { if (k != 2u) { k = (uint8_t)(k << 1); } }      /* high: not up */
        else if (o->y[s] >= 0xC0u) { if (k != 1u) { k = (uint8_t)(k >> 1); } } /* low: not down */
        o->ys[s]  = m1rd(5u, (uint16_t)(M1_B5_FOOT_HOLDER + k));
        o->ysf[s] = m1rd(5u, (uint16_t)(M1_B5_FOOT_HOLDER + 3u + k));
        if (o->t[s] == 0u) {
            int z;
            o->t[s] = 0x80u;
            o->flag[s] ^= M1F_RIGHT;
            for (z = 1; z >= 0; --z) {
                uint8_t c = m1_generate(frame, 0x2Du);
                uint16_t v;
                if (c == 0xFFu) { break; }
                o->flag[c] = m1rd(5u, (uint16_t)(M1_B5_FOOT_HOLDER + 6u + (uint8_t)z));
                v = (uint16_t)(((o->screen[c] << 8) | o->x[c]) +
                               ((m1rd(5u, (uint16_t)(M1_B5_FOOT_HOLDER + 10u + (uint8_t)z)) << 8) |
                                m1rd(5u, (uint16_t)(M1_B5_FOOT_HOLDER + 8u + (uint8_t)z))));
                o->x[c] = (uint8_t)v;  o->screen[c] = (uint8_t)(v >> 8);
                m1_speed_init(o, c, 0xD0u);
            }
        }
    }
    o->t[s]--;
    if (!m1_cec(frame)) { m1_foot_holder(o, s, o->flag[s]); }
}

/* Crazy Razy $14: 5:B1DA.  Splits itself into a foot ($1E) and a head
 * ($1D) above it, once. */
static void m1_ai_crazy_razy(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t c;
    (void)m1_face(o, s);
    o->id[s] = 0x1Eu;
    o->y[s] = (uint8_t)(o->y[s] + 0x04u);
    c = m1_generate(frame, 0x1Du);
    if (c == 0xFFu) { o->y[s] = 0xF8u;  o->registry[s - 0x10u] = 0xFFu;  return; }
    o->registry[c - 0x10u] = o->registry[s - 0x10u];
    o->flag[c] |= M1F_SHOOTABLE;
    o->y[c] = (uint8_t)(o->y[c] - 0x10u);
    m1_clean_speed(o, c);
    if (o->flag[s] & M1F_RIGHT) {                  /* Mega Man behind it */
        o->id[s] = 0x29u;  o->t[s] = 0x1Fu;
        o->id[c] = 0x1Du;  o->t[c] = 0x09u;  o->ys[c] = 0x04u;
    }
}

/* The first live slot from `from` whose id and registry match (the Crazy
 * Razy halves find each other by their record). */
static uint8_t m1_find_pair(const Mm1ObjState *o, uint8_t id, uint8_t reg)
{
    uint8_t x;
    for (x = m1_check_enemies(o, 0x10u, id); x != 0xFFu;
         x = (x + 1u < MM1_OBJ_SLOTS) ? m1_check_enemies(o, (uint8_t)(x + 1u), id) : 0xFFu) {
        if (o->registry[x - 0x10u] == reg) { return x; }
    }
    return 0xFFu;
}

/* Crazy Razy's head $1D: 5:B70F.  Rides the foot; flies off ($1F) when they
 * split; shot down, the foot goes too. */
static void m1_ai_razy_head(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t reg = o->registry[s - 0x10u], x;
    m1_cec(frame);
    if (o->t[s] != 0u) {                                    /* @split */
        if (--o->t[s] == 0u) {
            o->ys[s] = 0u;  o->xs[s] = 0x01u;  o->xsf[s] = 0x20u;
            o->id[s] = 0x1Fu;
        }
        return;
    }
    if (o->id[s] != 0x1Bu) { return; }
    x = m1_find_pair(o, 0x1Eu, reg);
    if (x != 0xFFu) { m1_killed(frame, x); }
}

/* Crazy Razy's foot $1E: 5:B756.  Walks, carries the head, fires ($1A);
 * turned around (Mega Man behind), killed or split, the head flies. */
static void m1_ai_razy_foot(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t reg, x;
    (void)m1_face(o, s);
    if (o->flag[s] & M1F_RIGHT) {
        o->id[s] = 0x29u;  o->t[s] = 0x1Fu;
        o->flag[s] = (uint8_t)(M1F_MAP | M1F_MEGAMAN | M1F_SHOOTABLE | M1F_TEMPORARY);
    }
    reg = o->registry[s - 0x10u];
    m1_cec(frame);
    x = m1_find_pair(o, 0x1Du, reg);
    if (x != 0xFFu) {
        o->y[x] = (uint8_t)(o->y[s] - 0x10u);
        o->x[x] = o->x[s];  o->screen[x] = o->screen[s];
        if (o->frozen[x] != 0u) { o->frozen[s] = o->frozen[x]; }
        if (o->frozen[s] != 0u) { o->frozen[x] = o->frozen[s]; }
        if (o->id[s] == 0x1Bu || o->id[s] == 0x29u) {
            o->id[x] = 0x1Du;  o->t[x] = 0x09u;  o->fst[x] = 0u;
            o->xsf[x] = o->xs[x] = o->ysf[x] = 0u;  o->ys[x] = 0x04u;
        }
    }
    if (++o->t[s] == 0x3Fu) {
        o->t[s] = 0u;
        if (o->frozen[s] == 0u) {
            uint8_t c = m1_generate(frame, 0x1Au);
            if (c != 0xFFu) { o->y[c] = (uint8_t)(o->y[c] - 0x0Cu);  m1_speed_init(o, c, 0x24u); }
        }
    }
}

/* Crazy Razy's flying head $1F: 5:B80A.  Bunby Heli's dive; while the
 * mouth is open it drops one-frame hit boxes ($20). */
static void m1_ai_razy_head2(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t a, c;
    uint16_t v;
    if (o->flag[s] & M1F_MISC) { m1_cec(frame);  o->fst[s] = 0u;  return; }
    m1_ai_bunby(frame, s);
    if (o->t[s] == 0x32u) { o->fst[s] = 0x10u; }
    a = (uint8_t)(o->fst[s] & 0xF0u);
    if (a == 0u) { o->fst[s] = 0u; return; }
    if (a != 0x20u) { return; }
    c = m1_generate(frame, 0x20u);
    if (c == 0xFFu) { return; }
    o->y[c] = (uint8_t)(o->y[c] + 0x10u);
    v = (uint16_t)(((o->screen[c] << 8) | o->x[c]) + ((o->flag[s] & M1F_RIGHT) ? 0x000Bu : 0xFFF5u));
    o->x[c] = (uint8_t)v;  o->screen[c] = (uint8_t)(v >> 8);
}

/* $29, the foot left behind (5:B8A8): bursts after $1F frames. */
static void m1_ai_razy_foot2(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (--o->t[s] != 0u) { m1_cec(frame); return; }
    o->flag[s] = M1F_MEGAMAN;
    o->id[s] = 0x1Bu;
    m1_clean_speed(o, s);
    o->fst[s] = o->t[s] = 0u;
    mm1_track_push(frame, M1S_EXPLOSION);
}

static void m1_refight_start(MM2FrameState *frame, uint8_t b);
static void m1_wily_clear(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t keep);
static void m1_cwu_ai(MM2FrameState *frame, MM2ResetNmiState *nmi);
static void m1_yd_ai(MM2FrameState *frame);
static void m1_ai_cr_cutter(MM2FrameState *frame, uint8_t s);
static void m1_ai_cr_bomb(MM2FrameState *frame, uint8_t s);
static void m1_ai_cr_shield(MM2FrameState *frame, uint8_t s);
static void m1_advance_fst(Mm1ObjState *o, uint8_t s);
static void m1_ai_wm_ball(MM2FrameState *frame, uint8_t s);
static void m1_ai_wily(MM2FrameState *frame, uint8_t s);
static void m1_ai_yd_part(MM2FrameState *frame, uint8_t s);
static void m1_ai_cwu_bubble(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t s);

/* $3B: 5:BD8A.  In Wily 1 it becomes a Foot Holder and makes a second
 * (x $4C); in Wily 2 and 4 it starts a Robot Master refight in the room (the
 * boss by the screen), MM1's zboss_ai_pointer = 2 with the pad forced. */
static void m1_ai_3b(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame);
    uint8_t b, c;
    if (stage == 6) {
        o->flag[s] = (uint8_t)(M1F_MEGAMAN | M1F_RIGHT);
        m1_speed_init(o, s, 0xCCu);
        o->id[s] = 0x13u;
        c = m1_generate(frame, 0x13u);
        if (c == 0xFFu) { return; }
        o->flag[c] = M1F_MEGAMAN;
        m1_speed_init(o, c, 0xCCu);
        o->x[c] = 0x4Cu;
        return;
    }
    if (stage == 7) { b = (frame->z20_scroll_x_hi == 0x1Cu) ? 0u : 4u; }
    else { b = m1rd(5u, (uint16_t)(M1_B5_REFIGHT_BOSSES + (uint8_t)(frame->z20_scroll_x_hi - 0x1Du))); }
    m1_refight_start(frame, b);
    m1_delete(o, s);
}

/* _run_enemies_ai 5:AA29: one enemy slot's AI. */
static void m1_run_ai(MM2FrameState *frame, uint8_t s, uint8_t nmi_frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->cur = s;
    switch (o->id[s]) {
    case 0x00u: m1_ai_bunby(frame, s); break;
    case 0x02u: m1_ai_hopper(frame, s, 0x00u, nmi_frame); break;
    case 0x09u: m1_ai_hopper(frame, s, 0x6Cu, nmi_frame); break;
    case 0x04u: case 0x21u: m1_ai_suzy(frame, s); break;
    case 0x05u: m1_ai_screw(frame, s, 0u); break;
    case 0x16u: m1_ai_screw(frame, s, 1u); break;
    case 0x0Au: m1_ai_mambu(frame, s); break;
    case 0x03u: m1_ai_gabyoall(frame, s); break;
    case 0x07u: case 0x08u: m1_ai_killer_bomb(frame, s); break;
    case 0x13u: m1_ai_foot_holder(frame, s); break;
    case 0x14u: m1_ai_crazy_razy(frame, s); break;
    case 0x1Du: m1_ai_razy_head(frame, s); break;
    case 0x1Eu: m1_ai_razy_foot(frame, s); break;
    case 0x1Fu: m1_ai_razy_head2(frame, s); break;
    case 0x20u:                                   /* 5:B868: a one-frame hit box */
        if (o->fst[s] != 0u) { o->y[s] = 0xF8u; }
        m1_cec(frame);
        break;
    case 0x29u: m1_ai_razy_foot2(frame, s); break;
    case 0x3Bu: m1_ai_3b(frame, s); break;
    case 0x3Au: m1_ai_cwu_bubble(frame, s_m1_nmi, s); break;
    case 0x38u: m1_ai_yd_part(frame, s); break;
    case 0x33u: m1_ai_cr_cutter(frame, s); break;
    case 0x35u: m1_ai_cr_bomb(frame, s); break;
    case 0x37u: m1_ai_cr_shield(frame, s); break;
    case 0x48u: m1_ai_wm_ball(frame, s); break;
    case 0x4Au: m1_ai_wily(frame, s); break;
    case 0x39u:                                   /* 5:BD83: a body column */
        if (o->bstage == m1rd(5u, (uint16_t)(M1_B5_YD_COLUMN_END + o->t[s]))) { m1_delete(o, s); }
        break;
    case 0x0Du: m1_ai_bombombomb(frame, s); break;
    case 0x12u: m1_ai_sniper_joe(frame, s); break;
    case 0x26u: m1_ai_shard(frame, s); break;
    case 0x06u: m1_ai_watcher(frame, s); break;
    case 0x2Au: m1_ai_watcher_move(frame, s); break;
    case 0x0Cu: case 0x19u: case 0x24u: case 0x25u: m1_ai_thrower(frame, s); break;
    case 0x10u: m1_ai_block_gen(frame, s); break;
    case 0x27u: m1_ai_block(frame, s); break;
    case 0x0Eu: m1_ai_fireball(frame, s); break;
    case 0x0Fu: m1_ai_flame_pillar(frame, s); break;
    case 0x31u: m1_ai_changkey(frame, s); break;
    case 0x32u: m1_ai_palette_cycler(frame, s, nmi_frame); break;
    case 0x01u: m1_ai_metall(frame, s); break;
    case 0x15u: m1_ai_picket(frame, s); break;
    case 0x2Cu: m1_ai_track_platform(frame, s); break;
    case 0x2Fu: case 0x30u: m1_ai_track_sound(frame, s); break;
    case 0x28u: m1_ai_bomb_piece(frame, s); break;
    case 0x0Bu: case 0x17u: case 0x22u: case 0x23u: m1_ai_blaster(frame, s); break;
    case 0x1Cu: m1_ai_cutter_standby(frame, s); break;
    case 0x1Bu:                                   /* killed: explosion, 5:B6C7 */
        if (o->fst[s] != 0u) { m1_cec(frame); } else { m1_delete(o, s); }
        break;
    case 0x3Cu: case 0x3Du: case 0x3Eu: case 0x3Fu: case 0x40u: case 0x41u:
        if (o->flag[s] & M1F_TEMPORARY) {         /* items, 5:B6AF */
            o->t[s]++;
            if (o->t[s] == 0xF0u) { m1_delete(o, s); break; }
        }
        m1_cec(frame);
        break;
    default:                                      /* $11 cutter, $2D bullet, ... */
        m1_cec(frame);
        break;
    }
}

/* ── Spawning: _find_enemies 7:D896 ────────────────────────────────────────── */
static uint16_t m1_record(int stage, uint8_t i)
{
    return (uint16_t)(m1word(6u, (uint16_t)(M1_B6_OBJECT_SETS + stage * 2)) + (uint16_t)i * 4u);
}

/* _update_special_enemies 7:D9E0 from its $FF-pointer store on: an object
 * of `id` at (screen, x, y) in slot s.  y == $FF (a wave record) starts the
 * wave instead: _run_special_enemies 7:DA5F, the slot left free. */
static void m1_run_special(MM2FrameState *frame, int stage, uint8_t id);
static void m1_update_special(MM2FrameState *frame, int stage, uint8_t s, uint8_t id,
                              uint8_t screen, uint8_t x, uint8_t y)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->ptr[s] = 0xFFu;  o->id[s] = id;  o->screen[s] = screen;  o->x[s] = x;
    if (y == 0xFFu) { m1_run_special(frame, stage, id); return; }
    o->y[s] = y;
    o->flag[s] = m1rd(6u, (uint16_t)(M1_B6_DEFAULT_FLAGS + id));
    m1_speed_init(o, s, m1rd(6u, (uint16_t)(M1_B6_SPEED_INDEX + id)));
    o->t[s] = m1rd(6u, (uint16_t)(M1_B6_MOVE_DELAY + id));
    o->hp[s] = 0x14u;
    o->fst[s] = o->frozen[s] = o->yf[s] = o->xf[s] = 0u;
    o->thread[s - 0x10u] = 0u;
}

/* _check_special_enemies 7:DAFA: the wave's next member when its timer runs
 * out, at a camera-relative x.  A timer of 0 ends the wave; no free slot
 * leaves the timer at 0, so the next try is 256 frames on (MM1's own). */
static void m1_check_special(MM2FrameState *frame, int stage)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t s, y, k;
    uint16_t tab, x;
    if (--o->spec_timer != 0u) { return; }
    s = m1_free_slot(o, 0x10u);
    if (s == 0xFFu) { return; }
    for (y = 3u; y != 0xFFu; --y) {
        if (m1rd(7u, (uint16_t)(M1_B7_SPECIAL_IDS + y)) == o->spec_id) { break; }
    }
    tab = m1word(7u, (uint16_t)(M1_B7_SPECIAL_PTRS + (uint8_t)(y << 1)));
    k = o->spec_index;
    o->spec_timer = m1rd(7u, (uint16_t)(tab + k));
    x = (uint16_t)(frame->z1f_scroll_x_lo + m1rd(7u, (uint16_t)(tab + (uint8_t)(k + 1u))));
    y = m1rd(7u, (uint16_t)(tab + (uint8_t)(k + 2u)));
    o->spec_index = (uint8_t)(k + 3u);
    m1_update_special(frame, stage, s, o->spec_id,
                      (uint8_t)(frame->z20_scroll_x_hi + (x >> 8)), (uint8_t)x, y);
    if (o->spec_timer == 0u) { o->spec_index = 0u; }
}

static void m1_run_special(MM2FrameState *frame, int stage, uint8_t id)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t n, c, k, s;
    o->spec_index = 0u;
    if (id != 0x2Cu) {
        o->spec_id = id;
        o->spec_timer = 0x01u;
        if (id == 0x06u) { o->spec_timer = 0x7Eu;  o->spec_index = 0x04u; }   /* Watcher */
        m1_check_special(frame, stage);
        return;
    }
    /* The track platforms: Guts Man's three, or Wily 4's one. */
    if (stage == 5) { k = 0u;  n = 3u; } else { k = 0x15u;  n = 1u; }
    for (c = 0u; c < n; ++c, k = (uint8_t)(k + 7u)) {
        uint16_t t = (uint16_t)(M1_B7_TRACK_PLATFORMS + k);
        s = m1_generate(frame, 0x2Cu);
        if (s == 0xFFu) { continue; }     /* no slot: MM1 writes past the table */
        o->registry[s - 0x10u] = m1rd(7u, (uint16_t)(t + 6u));
        o->flag[s]   = M1F_INVISIBLE;
        o->x[s]      = m1rd(7u, t);
        o->screen[s] = m1rd(7u, (uint16_t)(t + 1u));
        o->y[s]      = m1rd(7u, (uint16_t)(t + 2u));
        o->t[s]      = m1rd(7u, (uint16_t)(t + 3u));
        o->ysf[s]    = m1rd(7u, (uint16_t)(t + 4u));
        o->hp[s]     = m1rd(7u, (uint16_t)(t + 5u));
        o->xsf[s] = 0u;  o->xs[s] = 0x01u;
    }
}

/* _spawn_tiles 7:C666: a record with id $FF re-loads one sprite CHR page
 * (Guts's Picket Man pages; Ice's), a tile a frame, top tile first; while
 * one is loading, a newly crossed record only carries it on.  Through the
 * NMI's CHR stream (LD1DF), MM1 tile t at MM2 tile t + $20. */
static void m1_spawn_tiles(MM2FrameState *frame, uint8_t index)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x, hi, a, k;
    const uint8_t *src;
    uint16_t dst;
    if (o->st_size == 0u) { o->st_index = index;  o->st_size = 0x10u; }
    o->st_size--;
    x = o->st_index;
    hi = m1rd(7u, (uint16_t)(M1_B7_SPAWN_TILES + x));
    a  = m1rd(7u, (uint16_t)(M1_B7_SPAWN_TILES + (uint8_t)(x + 1u)));
    if (s_mm1_prg == NULL || s_m1_nmi == NULL || s_m1_nmi->z47_stream_upload_count != 0u) { return; }
    src = &s_mm1_prg[(size_t)(a & 3u) * 0x4000u + (size_t)(a >> 2) * 0x100u + (size_t)o->st_size * 16u];
    dst = (uint16_t)(((hi << 8) | (o->st_size << 4)) + 0x200u);
    s_m1_nmi->nmi_ld1df_addr_03b6 = (uint8_t)(dst >> 8);
    s_m1_nmi->nmi_ld1df_addr_03b7 = (uint8_t)dst;
    for (k = 0u; k < 16u; ++k) { s_m1_nmi->nmi_ld1df_stream_03b8[k] = src[k]; }
    s_m1_nmi->z47_stream_upload_count = 0x10u;
}

/* _check_spawn_tiles 7:D9AD for record i. */
static void m1_spawn_record(MM2FrameState *frame, int stage, uint8_t i, uint8_t screen)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint16_t r = m1_record(stage, i);
    uint8_t x = m1rd(6u, (uint16_t)(r + 1u)), y = m1rd(6u, (uint16_t)(r + 2u));
    uint8_t id = m1rd(6u, (uint16_t)(r + 3u)), k, s;
    if (id == 0xFFu) { m1_spawn_tiles(frame, y); return; }
    if (y == 0xFEu) {
        /* _tiles_spawning 7:DA32: every live enemy of this id stops coming
         * back (MISC); Crazy Razy's second head and Big Eye also rise. */
        for (k = m1_check_enemies(o, 0x10u, id); k != 0xFFu; k = m1_check_enemies(o, (uint8_t)(k + 1u), id)) {
            o->flag[k] |= M1F_MISC;
            if (id == 0x09u) { o->t[k] = 0x40u; }
            if (id == 0x1Fu || id == 0x09u) { o->ys[k] = 0x04u;  o->ysf[k] = 0u; }
            if (k == MM1_OBJ_SLOTS - 1u) { break; }
        }
        return;
    }
    for (k = 0u; k < 16u; ++k) { if (o->registry[k] == i) { return; } }
    s = m1_free_slot(o, 0x10u);
    if (s == 0xFFu) { return; }
    o->registry[s - 0x10u] = i;
    m1_update_special(frame, stage, s, id, screen, x, y);
}

static int m1_rec_cmp(int stage, uint8_t i, uint8_t screen, uint8_t x)
{
    uint16_t r = m1_record(stage, i);
    uint16_t a = (uint16_t)((m1rd(6u, r) << 8) | m1rd(6u, (uint16_t)(r + 1u)));
    uint16_t b = (uint16_t)((screen << 8) | x);
    return (a < b) ? -1 : (a > b) ? 1 : 0;
}

static uint8_t m1_in_boss_segment(const MM2FrameState *frame)
{
    const uint8_t *pb;
    if (frame->collision_bank_16k == NULL) { return 0u; }
    pb = &frame->collision_bank_16k[MM1_PB_OFFSET];
    return (uint8_t)(pb[MM1_PB_MAGIC] == MM1_PB_MAGIC_VALUE &&
                     frame->z20_scroll_x_hi >= pb[MM1_PB_BOSS_PAGE]);
}

static void m1_find_enemies(MM2FrameState *frame, MM2ResetNmiState *nmi, int stage)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t zs = frame->z20_scroll_x_hi, zx = frame->z1f_scroll_x_lo;
    uint16_t edge = (uint16_t)(((zs << 8) | zx) + 0xFFu);
    uint8_t es = (uint8_t)(edge >> 8), ex = (uint8_t)edge;

    /* A boss is active: MM1 sets zboss_ai_pointer on entering the boss
     * segment (_run_screen_right), before MM2's boss flow starts. */
    if (nmi->zb1_stage != 0u || m1_in_boss_segment(frame) || o->bp != 0u) { return; }
    if (o->spec_index != 0u) { m1_check_special(frame, stage); }
    if (o->st_size != 0u) { m1_spawn_tiles(frame, 0u); }
    if ((o->scroll_dir & 1u) == 0u) { return; }
    if (o->scroll_dir & 0xFEu) {                      /* right */
        while (m1_rec_cmp(stage, o->right, es, ex) <= 0) {
            m1_spawn_record(frame, stage, o->right, es);
            if (++o->right == 0u) { break; }
        }
        while (m1_rec_cmp(stage, (uint8_t)(o->left + 1u), zs, zx) <= 0) {
            if (++o->left == 0xFFu) { break; }
        }
    } else {                                          /* left */
        while (o->left != 0xFFu && m1_rec_cmp(stage, o->left, zs, zx) >= 0) {
            m1_spawn_record(frame, stage, o->left, zs);
            o->left--;
        }
        while (o->right != 0u && m1_rec_cmp(stage, (uint8_t)(o->right - 1u), es, ex) > 0) {
            o->right--;
        }
    }
}

/* ── Mega Man contact and weapon hits (engine/check_megaman_damaged.asm,
 *    engine/weapons_collision.asm), on the MM2 player and weapons ──────── */

/* MM1's overlap test (_check_collide_megaman 7:C99B / _bullet 7:C9C2):
 * the object box against [l, l+w] x [t, t+h] in screen coordinates. */
static uint8_t m1_overlaps(const MM2FrameState *frame, uint8_t s,
                           int l, int w, int t, int h)
{
    const Mm1ObjState *o = &frame->mm1obj;
    int ex = (int)(((o->screen[s] << 8) | o->x[s]) -
                   ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
    int ey = o->y[s], cx = m1_colx(o, s), cy = m1_coly(o, s);
    if (ex < 0 || ex > 255) { return 0u; }
    return (uint8_t)(ey - cy < t + h && ey + cy >= t &&
                     ex - cx >= 0 && ex - cx <= l + w && ex + cx >= l);
}

static void m1_recoil_elec_beam(Mm1ObjState *o);

/* MM1 capsule id -> the MM2 pickup type MM2's L82D5 applies (0 = none). */
static uint8_t m1_item_to_mm2(uint8_t id)
{
    switch (id) {
    case 0x3Du: return 0x79u;   /* small weapon capsule */
    case 0x3Eu: return 0x77u;   /* small life capsule   */
    case 0x3Fu: return 0x78u;   /* large weapon capsule */
    case 0x40u: return 0x76u;   /* large life capsule   */
    case 0x41u: return 0x7Bu;   /* 1-up                 */
    default:    return 0u;      /* score ball: MM2 keeps no score */
    }
}

/* Mega Man takes dmg from something moving along `dir` (bit 6): the same
 * steps as MM2's LE55A.  Returns 1 if he died (the stage restarted). */
static uint8_t m1_hurt(MM2FrameState *frame, MM2ResetNmiState *nmi,
                       const MM2GameFrameCallbacks *cbs, uint8_t dmg, uint8_t dir)
{
    uint8_t old_hp = frame->obj_spawn_06c0[0];
    frame->obj_spawn_06c0[0] = (uint8_t)(old_hp - dmg);
    if (old_hp <= dmg) {                              /* as LE5A8 */
        frame->z2c_stage_clear = 0u;
        frame->obj_spawn_06c0[0] = 0u;
        if (cbs != NULL && cbs->nmi_io != NULL) {
            mm2_stage_restart_lc10b(frame, nmi, cbs->nmi_io, cbs);
        }
        return 1u;
    }
    /* Knock back away from the object, as LE5B2. */
    frame->obj_flags_0420[0] = (uint8_t)((frame->obj_flags_0420[0] & 0xBFu) |
                                         ((dir & M1F_RIGHT) ^ M1F_RIGHT));
    frame->zle5ec_geom_slot = mm2_hazard_respawn_init_ld332(frame, nmi);
    return 0u;
}

/* _check_megaman_damaged 5:A18B: one hit per frame, half the slots a frame.
 * Returns 1 if Mega Man died (the stage restarted underneath us). */
static uint8_t m1_contact(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2GameFrameCallbacks *cbs)
{
    Mm1ObjState *o = &frame->mm1obj;
    int l = (int)(uint8_t)(frame->obj_x_hi_0460[0] - frame->z1f_scroll_x_lo) - 7;
    int t = (int)frame->obj_y_hi_04a0[0] - 11;
    uint8_t s;
    /* MM2's own gates on player contact (LE55A): alive, not mid-transition,
     * not blinking in. */
    if (frame->z2c_stage_clear == 0u || frame->zbd_transition != 0u ||
        frame->zf9_player_blink != 0u) {
        return 0u;
    }
    /* The boss's body first: 4 damage, and no other object this frame. */
    if (o->bp >= 5u && frame->z4b_blink_ctr == 0u && frame->port_mm1_nohit == 0u && o->y[1] != 0xF8u &&
        (o->flag[1] & M1F_MEGAMAN) && m1_overlaps(frame, 1u, l, 14, t, 22)) {
        return m1_hurt(frame, nmi, cbs, 0x04u, o->bflag);
    }
    for (s = (uint8_t)(0x10u + (nmi->znmi_frame & 1u)); s < MM1_OBJ_SLOTS; s = (uint8_t)(s + 2u)) {
        uint8_t dmg;
        if (o->y[s] == 0xF8u || !(o->flag[s] & M1F_MEGAMAN)) { continue; }
        if (!m1_overlaps(frame, s, l, 14, t, 22)) { continue; }
        if (o->ptr[s] == 0xFFu && o->id[s] >= 0x3Cu && o->id[s] < 0x48u) {
            uint8_t m2 = m1_item_to_mm2(o->id[s]);        /* _get_items 7:C833 */
            if (m2 != 0u && frame->zad_pickup_latch != 0u) { continue; }
            o->y[s] = 0xF8u;
            if (s >= 0x10u) { o->registry[s - 0x10u] = 0xFFu; }
            if (m2 != 0u) { frame->zad_pickup_latch = m2; }
            if (o->id[s] == 0x43u) {                      /* @teleport 7:C883 */
                frame->port_mm1_teleport = 1u;
                mm1_track_push(frame, M1S_PICKUP_BALL);
            }
            if (o->id[s] == 0x45u) {                      /* @yashichi 7:C88B */
                uint8_t k;
                frame->obj_spawn_06c0[0] = 0x1Cu;
                for (k = 0u; k < 7u; ++k) { frame->port_wpn_energy[k] = 0x1Cu; }
                mm1_track_push(frame, M1S_PICKUP_BALL);
            }
            if (o->id[s] == 0x42u) {                      /* @magnet_beam 7:C873 */
                frame->port_wpn_owned |= (uint8_t)(1u << 6);
                frame->port_wpn_energy[6] = 0x1Cu;
                mm1_track_push(frame, M1S_PICKUP_BALL);
            }
            return 0u;
        }
        if (frame->z4b_blink_ctr != 0u) { continue; }     /* invincible */
        if (frame->port_mm1_nohit != 0u) { continue; }    /* (debug: MM2_MM1_NOHIT, as MM1's
                                                             invincibility: items still taken) */
        /* A boss's objects, and anything during a boss fight, deal the
         * boss's damage (7:FEBB); enemies their own. */
        if (o->ptr[s] >= 0x4Cu && o->ptr[s] < 0x54u && m1_player_weapon(frame) == 1u) {
            m1_recoil_elec_beam(o);                   /* the cutter turns the bolt */
            return m1_hurt(frame, nmi, cbs, 0x0Au, (uint8_t)(o->flag[s] ^ M1F_RIGHT));
        }
        dmg = (o->ptr[s] != 0xFFu || o->bp != 0u)
            ? m1rd(7u, (uint16_t)(M1_B7_BOSS_HIT_DMG + o->bcur))
            : m1rd(7u, (uint16_t)(M1_B7_CONTACT_DMG + o->id[s]));
        return m1_hurt(frame, nmi, cbs, dmg, o->flag[s]);
    }
    return 0u;
}

static void m1_boss_hit(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t w);
static void m1_mm1_weapon_collision(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* _check_weapons_collision 5:A261, with MM2's weapons: each active MM2
 * weapon slot (2-9) marks the first shootable MM1 enemy of this frame's
 * parity it overlaps.  The buster does not pierce. */
static void m1_weapon_hits(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t s, w;
    for (s = (uint8_t)(0x10u + (nmi->znmi_frame & 1u)); s < MM1_OBJ_SLOTS; s = (uint8_t)(s + 2u)) {
        o->flag[s] &= (uint8_t)~M1F_HIT;
    }
    if (m1_player_weapon(frame) != 0u) {         /* Mega Man's MM1 weapon */
        m1_mm1_weapon_collision(frame, nmi);
        return;
    }
    for (w = 2u; w <= 9u; ++w) {
        int l, t;
        uint8_t a9, box, consume;
        uint8_t fl = frame->obj_flags_0420[w];
        if ((fl & 0x80u) == 0u || (fl & 0x01u) == 0u) { continue; }
        /* MM2 weapon box: the weapon's half-extent (k_mm2_wpn_box). */
        a9 = frame->za9_sub_weapon_slot;
        box = (a9 < 12u) ? k_mm2_wpn_box[a9] : 4u;
        /* Consumed by a hit, as MM2's weapons are by an enemy that survives
         * it -- but Leaf Shield orbits on and Crash Bomber sticks and bursts. */
        consume = (uint8_t)(a9 != 3u && a9 != 8u);
        l = (int)(((frame->obj_x_page_0440[w] << 8) | frame->obj_x_hi_0460[w]) -
                  ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo)) - box;
        t = (int)frame->obj_y_hi_04a0[w] - box;
        /* The boss first (not while blinking: shots pass through). */
        if (o->bp >= 5u && o->binv == 0u && o->y[1] != 0xF8u &&
            (o->flag[1] & M1F_SHOOTABLE) && m1_overlaps(frame, 1u, l, box * 2, t, box * 2)) {
            m1_boss_hit(frame, nmi, m1_damage_column(frame));
            if (consume) {
                frame->obj_flags_0420[w] = (uint8_t)(frame->obj_flags_0420[w] >> 1);
            }
            continue;
        }
        for (s = (uint8_t)(0x10u + (nmi->znmi_frame & 1u)); s < MM1_OBJ_SLOTS; s = (uint8_t)(s + 2u)) {
            if (o->y[s] == 0xF8u || !(o->flag[s] & M1F_SHOOTABLE) || (o->flag[s] & M1F_HIT)) { continue; }
            if (!m1_overlaps(frame, s, l, box * 2, t, box * 2)) { continue; }
            o->flag[s] |= M1F_HIT;
            mm1_track_push(frame, M1S_ENEMY_HIT);
            if (consume) {
                frame->obj_flags_0420[w] = (uint8_t)(frame->obj_flags_0420[w] >> 1);
            }
            break;
        }
    }
}

/* Mega Man's palette colours 1-2 with MM1 weapon w out (7:D485), MM2's order:
 * 0F c1 c2.  For MM2's LD2ED and the weapon-get flash. */
static void mm1_weapon_palette(uint8_t w, uint8_t out[3])
{
    out[0] = 0x0Fu;
    out[1] = m1rd(7u, (uint16_t)(M1_B7_WEAPON_PALETTE + w * 2u));
    out[2] = m1rd(7u, (uint16_t)(M1_B7_WEAPON_PALETTE + w * 2u + 1u));
}

/* Mega Man's palette row ($0366[1..3], LD2ED's) for weapon a9: MM1's for the
 * MM1 weapons (12-18), MM2's LD2ED otherwise. */
void mm2_weapon_palette_row(uint8_t a9, uint8_t out[4])
{
    if (a9 >= 12u && a9 <= 18u && s_mm1_prg != NULL) {
        mm1_weapon_palette((uint8_t)(a9 - 11u), &out[1]);
        return;
    }
    mm2_ld2ed((a9 < 12u) ? a9 : 0u, out);
}

/* ── Non-enemy objects: _run_objects 5:98EA, the generic mover ────────────
 * Every slot whose pointer is not $FF: Mega Man's MM1 weapons, the boss's
 * projectiles, the hit spark.  A mover event (code 0 misc end, 1 off camera,
 * 3 wall, 4 floor/ceiling or out of range, 5 hit flag) goes to the object's
 * handler, by pointer (hit_objects_id_and_jumptable 5:99BB). */
static uint8_t m1_hit_objects(MM2FrameState *frame, uint8_t s, uint8_t code);
static void m1_bomb_boss_bomb(MM2FrameState *frame, uint8_t s);
static void m1_elec_beam(MM2FrameState *frame, uint8_t s, uint8_t code);
static void m1_write_special_xs(Mm1ObjState *o, uint8_t x);
static void m1_boss_spawn(MM2FrameState *frame, uint8_t b);
static void m1_wily_load(MM2FrameState *frame, uint8_t b);
static void m1_mirror_mega(MM2FrameState *frame);
static void m1_refight_ring(MM2FrameState *frame);
static void m1_wm_phase2(MM2FrameState *frame);
static void m1_wm_defeated(MM2FrameState *frame);
static void m1_wm1_ai(MM2FrameState *frame);
static void m1_wm2_ai(MM2FrameState *frame);
static void m1_guts_block(MM2FrameState *frame, uint8_t s);

/* _run_objects_ycoord 5:9937: the mover's vertical step. */
static void m1_run_objects_ycoord(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->flag[s] & (M1F_MAP | M1F_TEMPORARY)) {
        m1_vertical(frame, s);
        if (o->ztsa[1] != 0u) { (void)m1_hit_objects(frame, s, 4u); }
    } else if (m1_run_ycoord(o, s)) {
        (void)m1_hit_objects(frame, s, 4u);
    } else {
        o->yf[s] = s_ip_yf;  o->y[s] = s_ip_y;
    }
}

#include "mm1_weapons.inc"

/* The handler for a mover event; 1 = the mover carries on (only the default
 * handler's code 5: the hit flag cleared). */
static uint8_t m1_hit_objects(MM2FrameState *frame, uint8_t s, uint8_t code)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->ptr[s] == 0x5Du) { m1_bomb_hit_handler(frame, s, code); return 0u; }
    if (o->ptr[s] == 0x6Cu || (o->ptr[s] == 0x32u && s == 5u)) {   /* Super Arm's block */
        m1_block_hit_handler(frame, s, code);
        return 0u;
    }
    if (o->ptr[s] == 0x32u) { m1_guts_block(frame, s); return 0u; }   /* Guts Man's */
    if (o->ptr[s] == 0x27u) { m1_bomb_boss_bomb(frame, s); return 0u; }
    if (o->ptr[s] == 0x36u) {                 /* 5:9A49: the storm takes off */
        if (code == 5u) { o->flag[s] &= (uint8_t)~M1F_HIT; return 1u; }
        o->ptr[s]++;
        o->flag[s] &= (uint8_t)~M1F_MISC;
        m1_write_special_xs(o, s);
        mm1_track_push(frame, M1S_FIREMAN_MOVE);
        return 0u;
    }
    if (o->ptr[s] >= 0x4Cu && o->ptr[s] < 0x54u) {
        if (code == 5u) { o->flag[s] &= (uint8_t)~M1F_HIT; return 1u; }
        m1_elec_beam(frame, s, code);
        return 0u;
    }
    if (o->ptr[s] == 0x39u) {                 /* 5:9B0C: the blast's first frames */
        if (code == 0u) { o->ptr[s] = 0x54u; } else { o->y[s] = 0xF8u; }
        return 0u;
    }
    /* ($32/$36/$4C-$53/$5A: other bosses', M7-M8.)  The default,
     * _run_objects_invincibility 5:99EB: */
    if (code == 5u) { o->flag[s] &= (uint8_t)~M1F_HIT; return 1u; }
    o->y[s] = 0xF8u;
    return 0u;
}

static void m1_run_nonenemy(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->cur = s;
    if (o->frozen[s] == 0u) {
        if ((o->flag[s] & M1F_HIT) && !m1_hit_objects(frame, s, 5u)) { return; }
        if ((o->flag[s] & M1F_MISC) && o->fst[s] == 0u) {
            (void)m1_hit_objects(frame, s, 0u);
            return;
        }
        o->ztsa[0] = o->ztsa[1] = 0u;
        if (o->flag[s] & M1F_RIGHT) { m1_rightward(frame, s); } else { m1_leftward(frame, s); }
        o->screen[s] = s_ip_screen;  o->x[s] = s_ip_x;  o->xf[s] = s_ip_xf;
    }
    {
        uint16_t rel = (uint16_t)(((o->screen[s] << 8) | o->x[s]) -
                                  ((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
        if ((rel >> 8) != 0u) { (void)m1_hit_objects(frame, s, 1u); return; }
    }
    if (o->frozen[s] != 0u) { return; }
    if (o->ztsa[0] != 0u) { (void)m1_hit_objects(frame, s, 3u); return; }
    m1_run_objects_ycoord(frame, s);
}

/* ── The boss (home/bosses_ai.asm) ─────────────────────────────────────────
 * Slot 1.  Only Cut Man's AI is here so far (M4); the spawn, the HP fill,
 * contact and weapon hits are MM1's shared framework.  The port runs MM1's
 * boss inside MM2's boss flow: MM2's LC808 still holds the room (its joypad
 * hold is MM1's intro lock), mm1_boss_proxy stands in for MM2's boss AI and
 * mirrors HP and phase into $06C1/$B1, and MM2's death, explosion and weapon
 * get run when the HP reaches 0 (m1_boss_hit). */

/* $4F: the divisor's low byte _constants_div_to_255fraction subtracts.  MM1
 * never writes it (the fraction goes to $11 instead), so it is 0. */
static uint8_t s_mm1_div_lo = 0u;

/* _constants_div_to_255fraction 7:C5D5, literally: n:0 divided by
 * dhi:$4F, 8.8.  The speed's fraction the caller passes is never used. */
static uint16_t m1_cdiv(uint8_t n, uint8_t dhi)
{
    uint8_t a4a = 0u, a4b = n, a4c = 0u, a4d = 0u;
    int i;
    for (i = 0; i < 16; ++i) {
        uint8_t c = (uint8_t)(a4d >> 7), c2;
        a4d = (uint8_t)(a4d << 1);
        c2 = (uint8_t)(a4c >> 7);  a4c = (uint8_t)((a4c << 1) | c);  c = c2;
        c2 = (uint8_t)(a4b >> 7);  a4b = (uint8_t)((a4b << 1) | c);  c = c2;
        a4a = (uint8_t)((a4a << 1) | c);
        {
            int lo = (int)a4b - (int)s_mm1_div_lo;
            int hi = (int)a4a - (int)dhi - (lo < 0 ? 1 : 0);
            if (hi >= 0) { a4b = (uint8_t)lo;  a4a = (uint8_t)hi;  a4d++; }
        }
    }
    return (uint16_t)((a4c << 8) | a4d);
}

/* _bosses_shoot_object_with_255fraction_speed 7:F8C6: aim slot x at speed
 * z01:z00 over |dx| z02 and dy z03 (c = dy is not negative).  Returns z03 as
 * the routine leaves it: ones'-complemented when c is clear (a ROM quirk). */
static uint8_t m1_aim(Mm1ObjState *o, uint8_t x, uint8_t z00, uint8_t z01,
                      uint8_t z02, uint8_t z03, uint8_t c)
{
    uint16_t t, v;
    if (!c) { z03 = (uint8_t)~z03; }
    if (z02 >= z03) {
        o->xs[x] = z01;  o->xsf[x] = z00;
        t = m1_cdiv(z02, z01);
        v = m1_cdiv(z03, (uint8_t)(t >> 8));
        o->ys[x] = (uint8_t)(v >> 8);  o->ysf[x] = (uint8_t)v;
    } else {
        o->ys[x] = z01;  o->ysf[x] = z00;
        t = m1_cdiv(z03, z01);
        v = m1_cdiv(z02, (uint8_t)(t >> 8));
        o->xs[x] = (uint8_t)(v >> 8);  o->xsf[x] = (uint8_t)v;
    }
    if (!c) { m1_neg_ys(o, x); }
    return z03;
}

/* _compare_megaman_xcoord_with_bosses_xcoord 7:EDD5: the boss faces Mega Man
 * (x only, no screen); returns |dx|. */
static uint8_t m1_bcompare(Mm1ObjState *o)
{
    uint8_t d = (uint8_t)(o->x[0] - o->x[1]);
    if (o->x[0] >= o->x[1]) { o->flag[1] |= M1F_RIGHT; return d; }
    o->flag[1] &= (uint8_t)~M1F_RIGHT;
    return (uint8_t)(0u - d);
}

/* _update_boss_object_flag 7:EDC2: move toward Mega Man. */
static void m1_bupdate_flag(Mm1ObjState *o)
{
    o->bflag &= (uint8_t)~M1F_RIGHT;
    (void)m1_bcompare(o);
    o->bflag |= (uint8_t)(o->flag[1] & M1F_RIGHT);
}

/* _update_bosses_xcoord_speed 7:EDF8: face Mega Man, move along bflag with
 * the wall probe, then vertically with the floor probe and gravity.  Returns
 * ztsa[1]: non-zero = landed (or hit a ceiling) this frame. */
static uint8_t m1_bupd_nc(MM2FrameState *frame)       /* ..._without_compare 7:EDFB */
{
    Mm1ObjState *o = &frame->mm1obj;
    o->cur = 1u;
    if (o->bflag & M1F_RIGHT) { m1_rightward(frame, 1u); } else { m1_leftward(frame, 1u); }
    o->screen[1] = s_ip_screen;  o->x[1] = s_ip_x;  o->xf[1] = s_ip_xf;
    m1_vertical(frame, 1u);
    return o->ztsa[1];
}

static uint8_t m1_bupd(MM2FrameState *frame)
{
    (void)m1_bcompare(&frame->mm1obj);
    return m1_bupd_nc(frame);
}

/* _write_special_object_xcoord_speed 7:C53D: a projectile's x speed by its
 * pointer (6:8644 ids, searched from index 6 -- one past the list, which
 * reads the index table's first byte, 0 -- down; not listed: entry 0). */
static void m1_write_special_xs(Mm1ObjState *o, uint8_t x)
{
    int y;
    uint8_t v, k = 0u;
    for (y = 6; y >= 0; --y) {
        if (m1rd(6u, (uint16_t)(M1_B6_SPECIAL_XS_IDS + y)) == o->ptr[x]) {
            k = m1rd(6u, (uint16_t)(M1_B6_SPECIAL_XS_IDX + y));
            break;
        }
    }
    v = m1rd(6u, (uint16_t)(M1_B6_SPECIAL_XS + k));
    o->xsf[x] = (uint8_t)(v & 0xF0u);
    o->xs[x]  = (uint8_t)(v & 0x0Fu);
}

/* _bosses_shoot_object_common 7:EE27: entry n of the table at 7:EE98,
 * launched from the boss into slot x. */
static void m1_bshoot_at(Mm1ObjState *o, uint8_t n, uint8_t x)
{
    uint16_t e = (uint16_t)(M1_B7_BOSS_SHOOT + n * 7u), bx;
    uint8_t right;
    o->frozen[x] = o->yf[x] = o->xf[x] = o->t[x] = 0u;
    o->ptr[x] = m1rd(7u, e);
    right = (uint8_t)(o->flag[1] & M1F_RIGHT);
    o->flag[x] = (uint8_t)(right | m1rd(7u, (uint16_t)(e + 1u)));
    o->fst[x] = m1rd(7u, (uint16_t)(e + 2u));
    o->ysf[x] = m1rd(7u, (uint16_t)(e + 3u));
    o->ys[x]  = m1rd(7u, (uint16_t)(e + 4u));
    o->y[x]   = (uint8_t)(o->y[1] + m1rd(7u, (uint16_t)(e + 5u)));
    bx = (uint16_t)((o->screen[1] << 8) | o->x[1]);
    bx = right ? (uint16_t)(bx + m1rd(7u, (uint16_t)(e + 6u)))
               : (uint16_t)(bx - m1rd(7u, (uint16_t)(e + 6u)));
    o->x[x] = (uint8_t)bx;  o->screen[x] = (uint8_t)(bx >> 8);
    m1_write_special_xs(o, x);
    if (n == 3u) { o->screen[x] = o->screen[1]; }
}

/* _bosses_shoot_object 7:EE17: into the first free slot from $10.  Returns
 * the slot, or $FF if none is free. */
static uint8_t m1_bshoot(Mm1ObjState *o, uint8_t n)
{
    uint8_t x = m1_free_slot(o, 0x10u);
    if (x != 0xFFu) { m1_bshoot_at(o, n, x); }
    return x;
}

/* _check_object_type 7:C5?? : the first live slot from `from` with this
 * pointer, or $FF. */
static uint8_t m1_object_type(const Mm1ObjState *o, uint8_t from, uint8_t ptr)
{
    uint8_t x;
    for (x = from; x < MM1_OBJ_SLOTS; ++x) {
        if (o->ptr[x] == ptr && o->y[x] != 0xF8u) { return x; }
    }
    return 0xFFu;
}

/* Cut Man's throw, 7:DF8F: the cutter flies at Mega Man. */
static void m1_cut_throw(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x = m1_bshoot(o, 6u), z02, from;
    if (x == 0xFFu) { return; }
    z02  = m1_bcompare(o);
    from = (uint8_t)(o->y[1] - 0x0Au);
    (void)m1_aim(o, x, 0x60u, 0x02u, z02, (uint8_t)(from - o->y[0]),
                 (uint8_t)(from >= o->y[0]));
    o->btimer++;
    mm1_track_push(frame, M1S_ROLLING_CUTTER);
}

/* Mega Man on the boss's level: same y, or airborne (MM1's pointer $09). */
static uint8_t m1_same_level(const Mm1ObjState *o)
{
    return (uint8_t)(o->y[1] == o->y[0] || o->ptr[0] == 0x09u);
}

/* @compare_megaman_xcoord: far -> run, near and level -> jump, else wait. */
static void m1_cut_compare(Mm1ObjState *o)
{
    uint8_t p = 0x06u;
    if (m1_bcompare(o) < 0x40u) { p = m1_same_level(o) ? 0x07u : 0x18u; }
    o->bp = p;
}

/* @init_jump_parameter: the throw pose. */
static void m1_cut_throw_pose(Mm1ObjState *o)
{
    o->ptr[1] = 0x43u;
    o->xsf[1] = o->xs[1] = 0u;
    o->t[1] = 0u;
    o->bp++;
}

/* _bosses_knock_back 7:EF16 */
static void m1_bknock(MM2FrameState *frame, uint8_t ptr)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->ptr[1] != ptr) {
        o->ptr[1] = ptr;
        m1_bupdate_flag(o);
        o->bflag ^= M1F_RIGHT;                 /* away from Mega Man */
        o->ysf[1] = 0x40u;  o->ys[1] = 0x01u;
        o->xs[1] = 0x01u;   o->xsf[1] = 0x20u;
        o->fst[1] = 0u;
        if (o->bcur == 0u) { o->bp = 0x0Eu; } else { o->t[1] = 0u; o->bp = 0x05u; }
    }
    (void)m1_bupd(frame);
}

/* _cutman_boss_ai 7:DC8B */
static void m1_cut_ai(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t h = (uint8_t)(o->bp - 5u), r;
    if (o->binv != 0u && o->binv >= 0x1Fu) { h = 0x14u; }   /* knocked back */

    if (o->btimer != 0u) {                     /* the cutter is out */
        uint8_t x;
        o->t[1] = 0x12u;                       /* the framesets without scissors */
        for (x = 4u; x < MM1_OBJ_SLOTS; ++x) {           /* _check_object_type */
            if (o->ptr[x] == 0x45u && o->y[x] != 0xF8u) { break; }
        }
        /* Not found, MM1 reads past the object table (X = $20); it cannot
         * happen while the cutter turns inside the screen.  Skip the steer. */
        if (x >= MM1_OBJ_SLOTS) {
            /* nothing */
        } else if (o->btimer != 2u) {          /* outbound: turn at the box */
            if (o->y[x] < 0x18u || o->y[x] >= 0xD8u || o->x[x] < 0x18u || o->x[x] >= 0xE8u) {
                o->btimer++;
                o->flag[x] ^= M1F_RIGHT;
                o->ys[x]  = (uint8_t)~o->ys[x];            /* no carry: a ROM quirk */
                o->ysf[x] = (uint8_t)(~o->ysf[x] + 1u);
                o->bspdf = 0x60u;  o->bspd = 0x02u;
            }
        } else if ((nmi->znmi_frame & 3u) == 0u) {         /* back: re-aim */
            uint8_t z02, z03;
            uint16_t v;
            o->flag[x] &= (uint8_t)~M1F_RIGHT;
            if (o->x[1] >= o->x[x]) {
                z02 = (uint8_t)(o->x[1] - o->x[x]);
                o->flag[x] |= M1F_RIGHT;
            } else {
                z02 = (uint8_t)(o->x[x] - o->x[1]);
            }
            v = (uint16_t)(((o->bspd << 8) | o->bspdf) + 4u);
            o->bspd = (uint8_t)(v >> 8);  o->bspdf = (uint8_t)v;
            z03 = m1_aim(o, x, o->bspdf, o->bspd, z02, (uint8_t)(o->y[x] - o->y[1]),
                         (uint8_t)(o->y[x] >= o->y[1]));
            if (z03 < 8u && z02 < 8u) {                    /* caught */
                o->y[x] = 0xF8u;
                o->btimer = 0u;
                o->t[1] = 0u;
            }
        }
    }
    if (o->frozen[1] != 0u) { return; }

    switch (h) {
    case 0x00u:                                            /* 5 compare */
        m1_cut_compare(o);
        break;
    case 0x01u:                                            /* 6 run */
        m1_bupdate_flag(o);
        if (o->ptr[1] != 0x3Fu) {
            o->ptr[1] = 0x3Fu;
            o->fst[1] = o->t[1] = 0u;
            o->xsf[1] = 0x20u;  o->xs[1] = 0x01u;
            if (o->btimer != 0u) { o->t[1] = 0x11u; }
        }
        (void)m1_bupd(frame);
        if (o->ztsa[0] == 0u) { m1_cut_compare(o); } else { o->bp = 0x07u; }
        break;
    case 0x02u: {                                          /* 7 random_ai */
        uint8_t y, a;
        uint16_t v;
        m1_bupdate_flag(o);
        o->ptr[1] = 0x41u;
        o->t[1] = o->fst[1] = 0u;
        if (o->btimer != 0u) { o->t[1] = 0x1Fu; }
        r = m1_rnd(o, 6u);
        y = (r & 1u) ? 2u : ((r & 2u) ? 0u : 1u);
        o->bp = m1rd(7u, (uint16_t)(M1_B7_CUT_RANDOM_AI + y));
        o->ys[1] = 0x06u;  o->ysf[1] = 0x40u;
        a = (uint8_t)(m1_bcompare(o) + m1rd(7u, (uint16_t)(M1_B7_CUT_XCOORD + y)));
        if (a & 0x80u) { a = (uint8_t)(0u - a); }
        v = m1_div(a, 0x32u);
        o->xsf[1] = (uint8_t)v;  o->xs[1] = (uint8_t)(v >> 8);
        break;
    }
    case 0x03u:                                            /* 8 stand_jump */
        (void)m1_bupd(frame);
        r = m1_rnd(o, 3u);
        o->bp = 0x0Eu;
        if ((r & 1u) == 0u && o->btimer == 0u) { o->bp = 0x10u; o->bstage = 0x08u; }
        break;
    case 0x04u:                                            /* 9 near_jump */
        (void)m1_bupd(frame);
        r = m1_rnd(o, 3u);
        o->bp++;
        if ((r & 1u) == 0u && o->btimer == 0u) { o->bp = 0x12u; o->bstage = 0x12u; }
        break;
    case 0x05u:                                            /* A near_jump_collision */
        if (m1_bupd(frame) == 0u) { break; }
        o->bp++;
        if (m1_bcompare(o) >= 0x0Eu) { o->bp = 0x05u; break; }
        r = m1_rnd(o, 3u);
        if ((r & 1u) != 0u && o->btimer == 0u) { o->bp = 0x14u; o->bstage = 0x12u; }
        o->ysf[1] = 0xE0u;  o->ys[1] = 0x04u;          /* a small hop */
        o->xsf[1] = 0xC0u;  o->xs[1] = 0x00u;
        break;
    case 0x06u:                                            /* B low_jump */
        if (m1_bupd(frame) != 0u) { o->bp = 0x05u; }
        break;
    case 0x07u:                                            /* C far_jump */
        (void)m1_bupd(frame);
        r = m1_rnd(o, 3u);
        o->bp = 0x0Du;
        if ((r & 1u) == 0u && o->btimer == 0u) { o->bp = 0x16u; o->bstage = 0x15u; }
        break;
    case 0x08u:                                            /* D far_jump_collision */
        if (m1_bupd(frame) == 0u) { break; }
        if (o->zrandom & 1u) { o->bp = 0x05u; } else { o->bp++; }
        break;
    case 0x09u:                                            /* E stand_jump_collision */
        if (m1_bupd(frame) == 0u) { break; }
        if (o->btimer != 0u) { o->bp = 0x05u; break; }
        if (m1_same_level(o)) { m1_cut_throw_pose(o); } else { o->bp = 0x18u; }
        break;
    case 0x0Au:                                            /* F stand_shoot */
        (void)m1_bupd(frame);
        if (o->fst[1] == 0u) { o->bp = 0x05u; break; }
        if (o->fst[1] == 0x10u) { m1_cut_throw(frame); }
        break;
    case 0x0Bu: case 0x0Du: case 0x0Fu: case 0x11u:        /* ready_to_shoot_on_jump */
        (void)m1_bupd(frame);
        if (--o->bstage == 0u) {
            o->ptr[1] = 0x43u;
            o->fst[1] = o->t[1] = 0u;
            o->bp++;
        }
        break;
    case 0x0Cu: case 0x0Eu: case 0x10u: case 0x12u:        /* shoot_on_jump */
        if (o->fst[1] == 0u) { o->ptr[1] = 0x41u; }
        else if (o->fst[1] == 0x10u) { m1_cut_throw(frame); }
        if (m1_bupd(frame) == 0u) { break; }
        if (!m1_same_level(o)) { o->bp = 0x18u; break; }
        o->bp = m1rd(7u, (uint16_t)(M1_B7_CUT_SHOOT_JUMP + ((o->bp & 7u) >> 1)));
        break;
    case 0x13u:                                            /* 18 not_same_level */
        if (o->ptr[1] != 0x46u) {
            o->ptr[1] = 0x46u;
            o->bstage = 0x3Fu;
            o->fst[1] = o->xsf[1] = o->xs[1] = 0u;
            mm1_track_push(frame, M1S_CUTMAN_MOVE);
        }
        (void)m1_bupd(frame);
        if (o->y[1] != o->y[0] || o->ptr[0] == 0x09u) {
            if (o->bstage != 0u && --o->bstage != 0u) { break; }
        }
        if (o->btimer != 0u) { break; }
        o->bp = 0x0Eu;
        m1_cut_throw_pose(o);
        break;
    case 0x14u:                                            /* 19 knock_back */
        m1_bknock(frame, 0x57u);
        break;
    default:
        break;
    }
}

/* _bombman_boss_ai 7:DFF0. */
static void m1_bomb_jump(Mm1ObjState *o, uint8_t k)          /* @even */
{
    o->bp     = m1rd(7u, (uint16_t)(M1_B7_BOMB_AI + k));
    o->ptr[1] = m1rd(7u, (uint16_t)(M1_B7_BOMB_AI + 3u + k));
    o->xsf[1] = m1rd(7u, (uint16_t)(M1_B7_BOMB_AI + 6u + k));
    o->xs[1]  = m1rd(7u, (uint16_t)(M1_B7_BOMB_AI + 9u + k));
    o->ysf[1] = m1rd(7u, (uint16_t)(M1_B7_BOMB_AI + 12u + k));
    o->ys[1]  = m1rd(7u, (uint16_t)(M1_B7_BOMB_AI + 15u + k));
}

static void m1_bomb_done(Mm1ObjState *o)                     /* @done */
{
    o->bp--;
    o->ptr[1] = 0x2Bu;
    o->fst[1] = 0u;
    o->t[1] = 0x1Fu;
}

static void m1_bomb_ai(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t p = o->bp, d = 0u, r, x;
    uint16_t v;
    if (o->frozen[1] != 0u) { return; }
    /* @calc_xcoord_distance: Mega Man within $30 px ends any throw state
     * (it pops the handler: back to 5, nothing else this frame). */
    if (p == 0x07u || p == 0x08u || p == 0x09u || p == 0x0Au || p == 0x0Bu || p == 0x0Cu ||
        p == 0x10u || p == 0x11u || p == 0x12u || p == 0x13u || p == 0x14u || p == 0x15u) {
        d = m1_bcompare(o);
        if (d < 0x30u) { o->bp = 0x05u; return; }
    }
    switch (p) {
    case 0x05u:                                   /* compare_megaman_xcoord */
        m1_bupdate_flag(o);
        o->fst[1] = o->t[1] = 0u;
        m1_bomb_jump(o, (uint8_t)(o->zrandom & 1u));
        break;
    case 0x06u: case 0x0Fu:                       /* shoot_then_jump */
        if (o->btimer == 0u) { o->bp--; }
        break;
    case 0x07u: case 0x09u: case 0x0Bu: case 0x10u: case 0x12u: case 0x14u:   /* shoot */
        if (o->t[1] != 0u) { break; }
        o->bp--;
        v = m1_div((d >= 0x18u) ? (uint8_t)(d - 0x18u) : d, 0x33u);
        x = m1_bshoot(o, 0u);
        if (x != 0xFFu) {
            o->xsf[x] = (uint8_t)v;  o->xs[x] = (uint8_t)(v >> 8);
            o->btimer++;
        }
        break;
    case 0x08u: case 0x0Au: case 0x11u: case 0x13u:   /* shoot_then_stand */
        if (o->btimer == 0u) { m1_bomb_done(o); }
        break;
    case 0x0Cu: case 0x15u:                       /* run_random_ai */
        r = m1_rnd(o, 6u);
        if ((r & 1u) == 0u) {
            o->bp = (uint8_t)(o->bp - 2u);
            if (r & 2u) { o->bp = (uint8_t)(o->bp - 2u); }
        }
        m1_bomb_done(o);
        break;
    case 0x0Du: case 0x16u:                       /* jump_forward */
        if (m1_bupd(frame)) {
            o->ptr[1] = 0x1Du;
            o->xsf[1] = o->xs[1] = 0u;
            o->bp--;
        }
        break;
    case 0x0Eu:                                   /* jump_backward */
        m1_bupdate_flag(o);
        o->bflag ^= M1F_RIGHT;
        o->fst[1] = o->t[1] = 0u;
        m1_bomb_jump(o, 2u);
        break;
    default:
        break;
    }
}

/* _run_objects_bombman_hyper_bomb 5:9A6A, on any mover event: the intro's
 * juggled bomb just goes; in the fight it bursts into 12 pieces ($39, hurt
 * Mega Man), the bomb itself the first. */
static void m1_bomb_boss_bomb(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x = s;
    int i;
    o->btimer--;
    if (o->bp < 5u) { o->y[s] = 0xF8u; return; }
    for (i = 0x0B; i >= 0; --i) {           /* _create_explosion_object(_common) */
        if (x != s) {
            x = m1_free_slot(o, 0x10u);
            if (x == 0xFFu) { break; }      /* MM1 writes past the table */
            o->y[x] = o->y[s];  o->x[x] = o->x[s];  o->screen[x] = o->screen[s];
        }
        o->ptr[x] = 0x39u;
        o->xsf[x] = m1rd(7u, (uint16_t)(0xF88Au + i));
        o->xs[x]  = m1rd(7u, (uint16_t)(0xF896u + i));
        o->ysf[x] = m1rd(7u, (uint16_t)(0xF8A2u + i));
        o->ys[x]  = m1rd(7u, (uint16_t)(0xF8AEu + i));
        o->flag[x] = (uint8_t)(m1rd(7u, (uint16_t)(0xF8BAu + i)) | 0x0Au);
        o->fst[x] = 0x10u;
        o->frozen[x] = o->t[x] = 0u;
        if (x == s) { x = 0xFEu; }
    }
    mm1_track_push(frame, M1S_EXPLOSION);
}

/* _iceman_boss_ai 7:E111. */
static uint8_t m1_ice_tier(const Mm1ObjState *o)             /* mt / 3: 0..3 */
{
    return (uint8_t)(m1_div(o->btimer, 0x03u) >> 8);
}

static void m1_ice_ai(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t p = o->bp, mx, d, x, k;
    if (o->frozen[1] != 0u) { return; }
    switch (p) {
    case 0x05u:                                   /* generate_fake_xcoord */
        o->fst[1] = o->t[1] = 0u;
        o->ptr[1] = 0x3Bu;
        o->xsf[1] = 0x20u;  o->xs[1] = 0x01u;
        mx = o->x[0];
        o->x[0] = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + (o->bflag & 0x0Fu)));
        m1_bupdate_flag(o);
        o->x[0] = mx;
        o->bp++;
        break;
    case 0x06u:                                   /* run_to_fake_xcoord */
        mx = o->x[0];
        o->x[0] = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + (o->bflag & 0x0Fu)));
        d = m1_bcompare(o);
        o->x[0] = mx;
        if (d >= 0x02u) { (void)m1_bupd_nc(frame); break; }
        o->ptr[1]++;                              /* arrived: the skid */
        o->t[1] = 0x1Fu;
        o->fst[1] = 0u;
        o->xsf[1] = 0x10u;  o->xs[1] = 0u;
        o->bp++;
        break;
    case 0x07u:                                   /* backward */
        if (o->t[1] != 0u) { (void)m1_bupd_nc(frame); } else { o->bp++; }
        break;
    case 0x08u:                                   /* jump */
        (void)m1_bcompare(o);
        o->xsf[1] = o->xs[1] = 0u;
        o->ysf[1] = 0xDFu;  o->ys[1] = 0x04u;
        o->bp++;
        break;
    case 0x09u: case 0x0Bu: case 0x0Du:           /* down_shoot */
        (void)m1_bupd(frame);
        if ((o->ys[1] & 0x80u) &&
            o->y[1] >= m1rd(7u, (uint16_t)(M1_B7_ICE_DOWN_Y + ((p & 7u) >> 1)))) {
            k = (uint8_t)(m1_ice_tier(o) << 1);
            o->ys[1]  = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + 20u + k));
            o->ysf[1] = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + 21u + k));
            o->flag[1] &= (uint8_t)~M1F_TEMPORARY;   /* a steady fall */
            o->bp++;
        }
        break;
    case 0x0Au: case 0x0Cu: case 0x0Eu: case 0x11u: case 0x13u: case 0x15u:   /* shoot */
        (void)m1_bcompare(o);
        x = m1_bshoot(o, 5u);
        if (x != 0xFFu) {
            k = (uint8_t)(m1_ice_tier(o) << 1);
            o->xs[x]  = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + 4u + k));
            o->xsf[x] = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + 5u + k));
            o->t[1] = 0x26u;
            mm1_track_push(frame, M1S_ICE_SLASHER);
        }
        o->bp++;
        break;
    case 0x0Fu:                                   /* set_second_shoot_delay */
        o->bp++;
        o->bstage = m1rd(7u, (uint16_t)(M1_B7_ICE_TABLES + 16u + m1_ice_tier(o)));
        break;
    case 0x10u:                                   /* prepare_second_shoot */
        m1_bupdate_flag(o);
        if (--o->bstage == 0u) {
            o->ys[1]  = (uint8_t)~o->ys[1];              /* no carry into ys (ROM) */
            o->ysf[1] = (uint8_t)((uint8_t)~o->ysf[1] + 1u);
            o->bp++;
        }
        break;
    case 0x12u: case 0x14u:                       /* up_shoot */
        (void)m1_bupd(frame);
        if (o->y[1] < m1rd(7u, (uint16_t)(M1_B7_ICE_UP_Y + ((p & 7u) >> 2)))) { o->bp++; }
        break;
    case 0x16u:                                   /* shoot_done */
        o->flag[1] |= M1F_TEMPORARY;
        o->ysf[1] = 0xC0u;  o->ys[1] = 0x02u;
        o->bp++;
        break;
    case 0x17u:                                   /* check_collision */
        if (m1_bupd(frame)) {
            o->bp = 0x05u;
            if (o->btimer != 0x09u) { o->btimer++; }
            o->bflag++;
            if ((o->bflag & 0x0Fu) == 0x04u) { o->bflag &= 0xF0u; }
        }
        break;
    default:
        break;
    }
}

/* _fireman_boss_ai 7:E2E4. */
static uint8_t m1_fire_band(uint8_t d) { return (uint8_t)(d >= 0x5Fu && d < 0x61u); }

static void m1_fire_ai(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t sx = o->x[1], sf = o->flag[1], x, d, p;
    if (o->binv == 0x10u) { o->bp = 0x07u; }         /* 14 frames after a hit: shoot */
    p = o->bp;                                       /* the handler, fixed here */
    /* A storm passing Mega Man leaves a pillar of fire under him. */
    for (x = m1_object_type(o, 0x10u, 0x37u); x != 0xFFu;
         x = (x + 1u < MM1_OBJ_SLOTS) ? m1_object_type(o, (uint8_t)(x + 1u), 0x37u) : 0xFFu) {
        o->x[1] = o->x[x];
        if (m1_bcompare(o) < 0x08u) {
            uint8_t c = m1_object_type(o, 0x10u, 0x38u);
            if (c == 0xFFu) { (void)m1_bshoot(o, 4u); } else { m1_bshoot_at(o, 4u, c); }
            break;
        }
    }
    o->flag[1] = sf;  o->x[1] = sx;
    if (o->frozen[1] != 0u) { return; }
    switch (p) {
    case 0x05u:                                      /* run_to_megaman */
        d = m1_bcompare(o);
        if (d < 0x61u) {
            if (d >= 0x5Fu) { o->bp = 0x07u; break; }
            o->flag[1] ^= M1F_RIGHT;                 /* too close: away */
        }
        o->bflag = (uint8_t)(o->flag[1] & M1F_RIGHT);
        if (o->ptr[1] != 0x34u) {
            o->ptr[1] = 0x34u;
            o->fst[1] = o->t[1] = 0u;
            o->xsf[1] = 0x20u;  o->xs[1] = 0x01u;
        }
        (void)m1_bupd_nc(frame);
        if (o->ztsa[0] != 0u) { m1_bupdate_flag(o); o->bp++; }
        break;
    case 0x06u:                                      /* run_but_hit_not_background */
        sf = o->flag[1];
        if (m1_bcompare(o) >= 0x61u) { o->bp--; break; }
        o->flag[1] = sf;
        (void)m1_bupd_nc(frame);
        if (o->ztsa[0] != 0u) { m1_bupdate_flag(o); o->bp--; }
        break;
    case 0x07u: case 0x09u: case 0x0Bu: case 0x0Du: case 0x0Fu:   /* prepare_shoot */
        if (p == 0x07u) { o->ptr[1] = 0x35u;  o->fst[1] = o->t[1] = 0u; }
        (void)m1_bcompare(o);
        if (m1_bshoot(o, 1u) == 0xFFu) { break; }
        o->btimer = 0x3Fu;
        x = m1_object_type(o, 0x10u, 0x38u);
        if (x != 0xFFu) { o->y[x] = 0xF8u; }
        o->bp++;
        break;
    case 0x08u: case 0x0Au: case 0x0Cu: case 0x0Eu:              /* shoot */
        if (o->btimer < 0x30u && !m1_fire_band(m1_bcompare(o))) { o->bp = 0x05u; break; }
        if (--o->btimer == 0u) { o->bp++; }
        break;
    case 0x10u:                                      /* idle */
        d = m1_bcompare(o);
        if (--o->btimer == 0u) { o->ptr[1] = 0x33u; }
        if (!m1_fire_band(d) || o->wpad != 0u) { o->bp = 0x05u; }
        break;
    default:
        break;
    }
}

/* _gutsman_boss_ai 7:E56E. */
static void m1_guts_init(Mm1ObjState *o)                     /* @init */
{
    o->t[1] = 0x1Fu;
    o->ptr[1] = 0x30u;
    o->xsf[1] = o->xs[1] = 0u;
    o->fst[1] = 0u;
    o->ysf[1] = 0x30u;  o->ys[1] = 0x04u;
    o->bp = 0x19u;
}

static void m1_guts_turn(Mm1ObjState *o)                     /* @turn: a hop away */
{
    m1_bupdate_flag(o);
    m1_guts_init(o);
    o->bflag ^= M1F_RIGHT;
    o->bp = 0x13u;
}

/* @stomp: on 3 frames of 4, once the crouch is over; 1 = he landed. */
static uint8_t m1_guts_stomp(MM2FrameState *frame, uint8_t nmi_frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->t[1] != 0u || (nmi_frame & 3u) == 0u) { return 0u; }
    (void)m1_bupd(frame);
    if (o->ztsa[1] == 0u) { return 0u; }
    o->bp--;
    o->ptr[1] = 0x25u;
    o->stomp = 0x20u;
    mm1_track_push(frame, M1S_EARTHQUAKE);
    return 1u;
}

static void m1_guts_ai(MM2FrameState *frame, uint8_t nmi_frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t p = o->bp, x, d;
    if (o->frozen[1] != 0u) { return; }
    switch (p) {
    case 0x05u:                                            /* init */
        m1_guts_init(o);
        break;
    case 0x06u: case 0x10u:                                /* prepare_stand_jump */
        if (o->stomp == 0u) { o->bp = 0x05u; }
        break;
    case 0x07u: case 0x09u: case 0x0Bu: case 0x0Du: case 0x0Fu:
    case 0x11u: case 0x13u: case 0x15u:                    /* near_jump */
        o->xsf[1] = 0x09u;  o->xs[1] = 0x01u;
        (void)m1_guts_stomp(frame, nmi_frame);
        break;
    case 0x08u:                                            /* backward_jump_then_throw */
        if (o->stomp == 0u) { m1_guts_turn(o);  o->bp = 0x07u; }
        break;
    case 0x0Au:                                            /* run_even_random_ai */
        if (o->stomp != 0u) { break; }
        if (o->zrandom & 1u) { m1_guts_turn(o);  o->bp = 0x09u; }
        else { o->bp = 0x05u; }
        break;
    case 0x0Cu: case 0x0Eu: case 0x12u:                    /* stomping */
        if (o->stomp == 0u) {
            m1_bupdate_flag(o);
            m1_guts_init(o);
            o->bp = (uint8_t)(p - 1u);
        }
        break;
    case 0x14u:                                            /* run_odd_random_ai */
        if (o->stomp != 0u) { break; }
        if (o->zrandom & 1u) { o->bp = 0x05u; } else { m1_guts_turn(o); }
        break;
    case 0x16u:                                            /* hit */
        if (o->btimer != 0u) { break; }
        m1_bupdate_flag(o);
        d = m1_rnd(o, 3u);
        if (d == 0u) { o->bp = 0x05u; break; }
        m1_guts_init(o);
        if (d == 1u) { o->bp = 0x0Fu; }
        else { o->bp = 0x15u;  o->bflag ^= M1F_RIGHT; }
        break;
    case 0x17u:                                            /* throw */
        if (o->t[1] != 0u) { break; }
        d = m1_bcompare(o);
        o->bp--;
        x = m1_bshoot(o, 2u);
        if (x != 0xFFu) {
            uint8_t z0c = (uint8_t)(o->y[0] + 0x0Cu);
            uint8_t t1 = (uint8_t)(o->y[1] - 0x18u), c1 = (uint8_t)(o->y[1] >= 0x18u);
            int r = (int)t1 - (int)z0c - (c1 ? 0 : 1);
            (void)m1_aim(o, x, 0x00u, 0x04u, d, (uint8_t)r, (uint8_t)(r >= 0));
            o->btimer++;
        }
        break;
    case 0x18u:                                            /* hold */
        if (o->btimer != 0u) { break; }
        o->ptr[1] = 0x2Eu;
        o->t[1] = 0x1Fu;
        if (o->stomp == 0u) { o->bp--; }
        break;
    case 0x19u:                                            /* prepare_jump */
        if (!m1_guts_stomp(frame, nmi_frame)) { break; }
        o->ptr[1] = 0x2Du;
        o->fst[1] = 0u;
        x = m1_bshoot(o, 3u);
        if (x != 0xFFu) {
            if (o->y[1] != 0xC0u) { o->fst[x] = 0x19u; }
            o->y[x] = 0x20u;
            o->btimer++;
        }
        break;
    default:
        break;
    }
}

/* _run_objects_gutsman_guts_block 5:9A06 (slots other than 5): the falling
 * block just goes; the thrown one breaks into four fragments that hurt. */
static void m1_guts_block(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t z00 = o->x[s], z01 = o->screen[s], z03 = o->y[s], z02, k, x;
    int stage = m1_stage(frame);
    o->btimer--;
    if (o->flag[s] & M1F_MISC) { o->y[s] = 0xF8u; return; }
    z02 = (uint8_t)((o->flag[s] & M1F_RIGHT) | M1F_MEGAMAN);
    o->y[s] = 0xF8u;
    for (k = 0u; k < 4u; ++k) {                    /* _special_blockset_fragment */
        uint16_t v;
        x = m1_free_slot(o, 0x10u);
        if (x == 0xFFu) { break; }                  /* MM1 writes past the table */
        v = (uint16_t)(z00 + m1rd(7u, (uint16_t)(M1_B7_FRAG_X + k)));
        o->x[x] = (uint8_t)v;
        o->screen[x] = (uint8_t)(z01 + (v >> 8));
        o->y[x] = (uint8_t)(z03 + m1rd(7u, (uint16_t)(M1_B7_FRAG_Y + k)));
        o->xs[x] = m1rd(7u, (uint16_t)(M1_B7_FRAG_XS + k));
        o->ys[x] = m1rd(7u, (uint16_t)(M1_B7_FRAG_YS + k));
        o->flag[x] = z02;
        o->ptr[x] = m1rd(7u, (uint16_t)(M1_B7_FRAG_PTR + (stage < 0 ? 0 : stage)));
        o->xsf[x] = o->ysf[x] = o->fst[x] = o->t[x] = o->frozen[x] = 0u;
    }
}

/* _elecman_boss_ai 7:E434. */

/* _enemies_shoot_thunder_beam 7:EBED: the five segments (entries 7-$0B);
 * 1 if a slot ran out (the rest of the volley is lost). */
static uint8_t m1_shoot_thunder_beam(Mm1ObjState *o)
{
    uint8_t n, x;
    for (n = 0x07u; n < 0x0Cu; ++n) {
        x = m1_bshoot(o, n);
        if (x == 0xFFu) { return 1u; }
        o->xsf[x] = 0x50u;  o->xs[x] = 0x01u;
        o->btimer++;
    }
    if (o->bcur == 7u) {                          /* the Copy Robot's: up and down too */
        for (n = 0x0Eu; n < 0x10u; ++n) {
            x = m1_bshoot(o, n);
            if (x == 0xFFu) { return 1u; }
            o->xsf[x] = o->xs[x] = 0u;
        }
    }
    return 0u;
}

/* _bosses_delay_common 7:E4A4: the charge pose, then a step. */
static uint8_t m1_bdelay(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->fst[1] = 0u;
    o->ptr[1] = 0x49u;
    o->t[1] = 0x1Fu;
    o->bp++;
    return m1_bupd(frame);
}

static uint8_t m1_elec_prepare_shoot(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->t[1] == 0u && !m1_shoot_thunder_beam(o)) {
        o->bp++;
        mm1_track_push(frame, M1S_THUNDER_BEAM);
    }
    return m1_bupd(frame);
}

/* _bosses_shoot_object_collide_megaman_common 7:E4D3: the next fake x. */
static void m1_bnext_fake(Mm1ObjState *o)
{
    o->bflag++;
    if ((o->bflag & 0x0Fu) == 0x04u) { o->bflag &= 0xF0u; }
    o->bp = 0x05u;
}

static void m1_elec_ai(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t p = o->bp, mx;
    if (o->binv != 0u && o->binv >= 0x1Fu) {
        if (o->frozen[1] != 0u) { return; }
        m1_bknock(frame, 0x59u);
        return;
    }
    switch (p) {
    case 0x05u:                                   /* run_to_fake_xcoord */
        if (o->ptr[1] != 0x48u) {
            o->ptr[1] = 0x48u;
            o->fst[1] = o->t[1] = 0u;
            o->xsf[1] = 0u;  o->xs[1] = 0x02u;
        }
        mx = o->x[0];
        o->x[0] = m1rd(7u, (uint16_t)(M1_B7_ELEC_FAKE_X + (o->bflag & 0x0Fu)));
        if (m1_bcompare(o) < 0x03u) { o->bp++; }
        m1_bupdate_flag(o);
        o->x[0] = mx;
        (void)m1_bupd_nc(frame);
        if (o->ztsa[0] != 0u || (o->wpress & 0x02u)) { o->bp = 0x09u; }
        break;
    case 0x06u:                                   /* stop_running */
        o->xsf[1] = o->xs[1] = 0u;
        (void)m1_bdelay(frame);
        break;
    case 0x07u:                                   /* prepare_shoot */
        (void)m1_elec_prepare_shoot(frame);
        break;
    case 0x08u:                                   /* shoot */
        (void)m1_bupd(frame);
        if (o->btimer == 0u) { m1_bnext_fake(o); }
        break;
    case 0x09u:                                   /* random_jump */
        o->ptr[1] = 0x4Bu;
        o->fst[1] = o->t[1] = o->ysf[1] = 0u;
        o->xsf[1] = 0xE0u;  o->xs[1] = 0x01u;
        o->ys[1] = 0x04u;
        m1_bupdate_flag(o);
        if ((o->zrandom & 3u) == 0u) { o->bflag ^= M1F_RIGHT; }
        o->bp++;
        break;
    case 0x0Au:                                   /* floating */
        if (m1_bupd(frame)) { o->bp = 0x05u; }
        else if (o->wpress & 0x02u) { o->bp++; }
        break;
    case 0x0Bu:                                   /* delay_on_jump */
        if (m1_bdelay(frame)) { o->xsf[1] = o->xs[1] = 0u; }
        break;
    case 0x0Cu:                                   /* prepare_shoot_on_jump */
        if (m1_elec_prepare_shoot(frame)) { o->xsf[1] = o->xs[1] = 0u; }
        break;
    case 0x0Du:                                   /* shoot_on_jump */
        if (o->btimer == 0u) { o->bp = 0x05u; }
        if (m1_bupd(frame)) { o->xsf[1] = o->xs[1] = 0u; }
        break;
    case 0x0Eu:                                   /* knock_back */
        m1_bknock(frame, 0x59u);
        break;
    default:
        break;
    }
}

/* ── The Copy Robot (boss 7, Wily 2; M8): bosses_ai.asm 2287-2596.  Elec
 * Man's moves with Mega Man's frames, firing Mega Man's current MM1 weapon
 * (an MM2 weapon counts as the buster). */
static uint8_t m1_cr_can_shoot(const Mm1ObjState *o, uint8_t w)   /* 7:EB4D */
{
    if (w >= 6u) { return 0u; }
    if (w == 1u) { return (uint8_t)(m1_check_enemies(o, 0x0Eu, 0x33u) == 0xFFu); }
    if (w == 3u) { return (uint8_t)(m1_check_enemies(o, 0x0Eu, 0x35u) == 0xFFu); }
    return 1u;
}

static void m1_cr_pose(Mm1ObjState *o, uint8_t w, uint8_t throw_ptr, uint8_t shoot_ptr)
{
    o->ptr[1] = (w == 1u || w == 3u) ? throw_ptr : shoot_ptr;
    o->t[1] = 0u;
}

/* _check_megaman_current_weapon_energy 7:EB6B: 1 if it fired. */
static uint8_t m1_cr_use(MM2FrameState *frame, uint8_t w)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t c, e = (w == 0u) ? frame->obj_spawn_06c0[0] : frame->port_wpn_energy[w - 1u];
    o->cur = 1u;
    if (e == 0u) { return 0u; }
    switch (w) {
    case 0u:                                      /* the buster */
        c = m1_bshoot(o, 0x0Du);
        if (c == 0xFFu) { return 0u; }
        o->xsf[c] = 0u;  o->xs[c] = 0x04u;
        return 1u;
    case 1u:                                      /* Rolling Cutter */
        c = m1_generate(frame, 0x33u);
        if (c == 0xFFu) { return 0u; }
        m1_speed_init(o, c, 0x78u);
        return 1u;
    case 2u:                                      /* Ice Slasher */
        c = m1_generate(frame, 0x34u);
        if (c == 0xFFu) { return 0u; }
        m1_speed_init(o, c, 0x24u);
        return 1u;
    case 3u:                                      /* Hyper Bomb */
        c = m1_generate(frame, 0x35u);
        if (c == 0xFFu) { return 0u; }
        o->bspd = 0x03u;
        o->flag[c] = (uint8_t)((o->flag[c] & M1F_RIGHT) | M1F_MAP | M1F_TEMPORARY);
        o->t[c] = 0x90u;
        m1_speed_init(o, c, 0x7Cu);
        return 1u;
    case 4u:                                      /* Fire Storm: flame, then shield */
        c = m1_generate(frame, 0x36u);
        if (c == 0xFFu) { return 0u; }
        m1_speed_init(o, c, 0x24u);
        c = m1_generate(frame, 0x37u);
        if (c == 0xFFu) { return 0u; }
        o->t[c] = 0x20u;
        m1_speed_init(o, c, 0x08u);
        return 1u;
    case 5u:                                      /* Thunder Beam */
        return (uint8_t)!m1_shoot_thunder_beam(o);
    default:
        return 0u;
    }
}

/* _copy_robot_shoot_checking 7:EACF: fire; ms = the pose's length. */
static uint8_t m1_cr_fire(MM2FrameState *frame, uint8_t w)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->bstage = m1_cr_use(frame, w) ? 0x08u : 0x00u;
    o->bp++;
    return m1_bupd(frame);
}

static void m1_cr_landed(Mm1ObjState *o, uint8_t w)   /* _copy_robot_collide_not_background */
{
    o->xsf[1] = o->xs[1] = 0u;
    m1_cr_pose(o, w, 0x6Eu, 0x01u);
}

static void m1_cr_ai(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t w = m1_player_weapon(frame), mx;
    if (o->binv != 0u && o->binv >= 0x1Fu) {      /* knocked back */
        if (o->frozen[1] != 0u) { return; }
        m1_bknock(frame, 0x12u);
        return;
    }
    switch (o->bp) {
    case 0x05u:                                   /* running */
        if (o->ptr[1] != 0x06u) {
            o->ptr[1] = 0x06u;
            o->fst[1] = o->t[1] = 0u;
            o->xsf[1] = 0u;  o->xs[1] = 0x02u;
        }
        mx = o->x[0];
        o->x[0] = m1rd(7u, (uint16_t)(M1_B7_ELEC_FAKE_X + (o->bflag & 0x0Fu)));
        if (m1_bcompare(o) < 0x03u) { o->bp++; }
        m1_bupdate_flag(o);
        o->x[0] = mx;
        (void)m1_bupd_nc(frame);
        if (o->ztsa[0] != 0u || (o->wpress & 0x02u)) { o->bp = 0x09u; }
        o->xsf[1] = 0x60u;  o->xs[1] = 0x01u;
        break;
    case 0x06u:                                   /* shoot_object */
        if (!m1_cr_can_shoot(o, w)) { o->bp = 0x08u; break; }
        o->xsf[1] = o->xs[1] = 0u;
        (void)m1_bdelay(frame);
        m1_cr_pose(o, w, 0x6Eu, 0x01u);
        break;
    case 0x07u:                                   /* shoot_checking */
        (void)m1_cr_fire(frame, w);
        break;
    case 0x08u:                                   /* shoot_pose */
        (void)m1_bupd(frame);
        if (o->bstage != 0u) { o->bstage--; } else { m1_bnext_fake(o); }
        break;
    case 0x09u:                                   /* jump */
        o->ptr[1] = 0x09u;
        o->fst[1] = o->t[1] = o->ysf[1] = 0u;
        o->xsf[1] = 0xE0u;  o->xs[1] = 0x01u;
        o->ys[1] = 0x04u;
        m1_bupdate_flag(o);
        if ((o->zrandom & 3u) == 0u) { o->bflag ^= M1F_RIGHT; }
        o->bp++;
        break;
    case 0x0Au:                                   /* floating */
        if (m1_bupd(frame)) { o->bp = 0x05u; }
        else if (o->wpress & 0x02u) { o->bp++; }
        break;
    case 0x0Bu:                                   /* floating_shoot */
        if (!m1_cr_can_shoot(o, w)) { o->bp = 0x0Du; break; }
        if (m1_bdelay(frame)) { m1_cr_landed(o, w); break; }
        m1_cr_pose(o, w, 0x6Fu, 0x09u);
        break;
    case 0x0Cu:                                   /* collision_check */
        if (m1_cr_fire(frame, w)) { m1_cr_landed(o, w); }
        break;
    case 0x0Du:                                   /* landing_check */
        if (!m1_bupd(frame)) { break; }
        m1_cr_landed(o, w);
        if (o->bstage == 0u || --o->bstage == 0u) { o->bp = 0x05u; }
        break;
    default:
        break;
    }
}

/* Its Rolling Cutter, $33: 5:BC01.  Up and over for 42 frames, then home on
 * the Copy Robot, faster and faster; caught within $0C. */
static void m1_ai_cr_cutter(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t mx = o->x[0], my = o->y[0], d, z03;
    uint16_t v;
    if (o->t[s] < 0x2Au) {
        o->t[s]++;
        v = (uint16_t)(((o->ys[s] << 8) | o->ysf[s]) - 0x001Au);
        o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
        m1_cec(frame);
        return;
    }
    if (o->t[s] == 0x2Au) {
        o->bspdf = o->espdf = 0x80u;
        o->bspd = o->espd = 0x02u;
        o->t[s]++;
    }
    o->x[0] = o->x[1];  o->y[0] = o->y[1];          /* home on the Copy Robot */
    d = m1_face(o, s);
    v = (uint16_t)(((o->bspd << 8) | o->bspdf) + 0x0008u);
    o->bspd = (uint8_t)(v >> 8);  o->bspdf = (uint8_t)v;
    z03 = m1_aim(o, s, o->bspdf, o->bspd, d, (uint8_t)(o->y[s] - o->y[0]),
                 (uint8_t)(o->y[s] >= o->y[0]));
    if (z03 < 0x0Cu && d < 0x0Cu) {                 /* caught */
        o->y[s] = 0xF8u;
    } else {
        if (o->espdf | o->espd) {
            v = (uint16_t)(((o->espd << 8) | o->espdf) - 0x0020u);
            o->espd = (uint8_t)(v >> 8);  o->espdf = (uint8_t)v;
            v = (uint16_t)(((o->ys[s] << 8) | o->ysf[s]) - v);
            o->ys[s] = (uint8_t)(v >> 8);  o->ysf[s] = (uint8_t)v;
        }
        m1_cec(frame);
    }
    o->y[0] = my;  o->x[0] = mx;
}

/* Its Hyper Bomb, $35: 5:BCA5.  Bounces lower each landing; bursts after
 * $90 frames. */
static void m1_ai_cr_bomb(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (--o->t[s] == 0u) { m1_enemies_explosion(frame); return; }
    m1_cec(frame);
    if (o->ztsa[1] == 0u) { return; }
    {
        uint8_t a = o->bspd;
        if (a != 0u) { o->bspd--; }
        o->ys[s] = o->ysf[s] = a;
        o->xsf[s] = (uint8_t)((o->xsf[s] >> 1) | (uint8_t)(o->xs[s] << 7));
        o->xs[s] = (uint8_t)(o->xs[s] >> 1);
    }
}

/* Its Fire Storm shield, $37: 5:BCC8, circling the Copy Robot for $20. */
static void m1_ai_cr_shield(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t y;
    uint16_t v;
    if (--o->t[s] == 0u) { m1_delete(o, s); return; }
    y = (uint8_t)(o->t[s] & 7u);
    o->y[s] = (uint8_t)(o->y[1] + m1rd(5u, (uint16_t)(M1_B5_FLIP_TRAJ + y)));
    v = (uint16_t)(o->x[1] + m1rd(5u, (uint16_t)(M1_B5_FLIP_TRAJ + 8u + y)));
    o->x[s] = (uint8_t)v;
    o->screen[s] = (uint8_t)(o->screen[1] + m1rd(5u, (uint16_t)(M1_B5_FLIP_TRAJ + 16u + y)) + (v >> 8));
}

/* _run_objects_elecman_thunder_beam 5:9A9D: each time a segment's frameset
 * wraps (code 0) it hops ahead and turns into the next piece of the bolt;
 * off the screen it is gone. */
static void m1_elec_beam(MM2FrameState *frame, uint8_t s, uint8_t code)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (code == 0u) {
        uint8_t y = (uint8_t)(o->ptr[s] - 0x4Cu);
        uint8_t dx = m1rd(5u, (uint16_t)(M1_B5_ELEC_BEAM_DX + y));
        int nx;
        if (o->flag[s] & M1F_RIGHT) {
            uint16_t f = (uint16_t)(o->xf[s] + 0x50u);
            o->xf[s] = (uint8_t)f;
            nx = o->x[s] + dx + (f >> 8);
        } else {
            nx = o->x[s] - dx;
        }
        if (nx >= 0 && nx <= 0xFF) {
            o->x[s] = (uint8_t)nx;
            o->y[s] = (uint8_t)(o->y[s] + m1rd(5u, (uint16_t)(M1_B5_ELEC_BEAM_DY + y)));
            o->ptr[s] = m1rd(5u, (uint16_t)(M1_B5_ELEC_BEAM_NEXT + y));
            return;
        }
    }
    o->btimer--;
    o->y[s] = 0xF8u;
}

/* _recoil_elecman_thunder_beam 7:C7C5: Elec Man's bolt bounces off Mega Man
 * holding the Rolling Cutter -- the first live segment of each id. */
static void m1_recoil_elec_beam(Mm1ObjState *o)
{
    uint8_t id, x, n = 0u;
    for (id = 0x4Cu; id < 0x54u; ++id) {
        for (x = 2u; x < MM1_OBJ_SLOTS; ++x) {
            if (o->ptr[x] == id && o->y[x] != 0xF8u) { break; }
        }
        if (x >= MM1_OBJ_SLOTS) { continue; }
        o->flag[x] = (uint8_t)((o->flag[x] ^ M1F_RIGHT) & 0xF7u);
        o->ysf[x] = m1rd(7u, (uint16_t)(M1_B7_THUNDER_RECOIL + n));
        o->ys[x]  = m1rd(7u, (uint16_t)(M1_B7_THUNDER_RECOIL + 5u + n));
        {
            uint8_t c = m1rd(7u, (uint16_t)(M1_B7_THUNDER_RECOIL + 10u + n));
            o->xsf[x] = (uint8_t)(c & 0xF0u);
            o->xs[x]  = (uint8_t)(c & 0x0Fu);
        }
        n++;
    }
}

/* _boss_hp_filled 7:F39B */
static void m1_boss_hp_fill(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (nmi->znmi_frame & 1u) { return; }
    if (o->hp[1] == 0x1Cu) { mm1_track_push(frame, M1S_MUTE_SFX); return; }
    o->hp[1]++;
    if ((nmi->znmi_frame & 7u) == 0u) { mm1_track_push(frame, M1S_REFILL); }
}

/* _run_bosses_ai 7:DB8C from the spawn on (the door wait before it is
 * MM2's): the intro frames (3), the HP fill (4), then the boss's own AI. */
static void m1_run_boss(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->bp < 2u) { o->hp[1] = 0u; return; }
    if (o->bp == 2u) {                        /* a refight: it appears */
        if (o->refight) { m1_boss_spawn(frame, o->bcur); }
        else if (o->bcur == 7u) { m1_wily_load(frame, 7u); }   /* the Copy Robot's wait */
        return;
    }
    if (o->bp == 3u) {
        if (o->bcur == 2u) {                  /* Bomb Man juggles a bomb */
            if (o->fst[1] == 0x3Cu) {
                uint8_t x = m1_bshoot(o, 0x0Cu);
                if (x != 0xFFu) { o->ysf[x] = 0x30u;  o->ys[x] = 0x03u; }
                o->btimer++;
            }
            if (o->bstage < 0x3Au) { m1_boss_hp_fill(frame, nmi); }
        }
        o->bstage--;
        if (o->fst[1] == 0u) {
            o->bp = 4u;
            if (o->bcur < 6u) { o->ptr[1]--; }
        }
        return;
    }
    if (o->bp == 4u) {
        m1_boss_hp_fill(frame, nmi);
        if (--o->bstage == 0u) { o->bp = 5u; }
        return;
    }
    switch (o->bcur) {
    case 0u: m1_cut_ai(frame, nmi); break;
    case 1u: m1_ice_ai(frame); break;
    case 2u: m1_bomb_ai(frame); break;
    case 3u: m1_fire_ai(frame); break;
    case 4u: m1_elec_ai(frame); break;
    case 7u: m1_cr_ai(frame); break;
    case 5u: m1_guts_ai(frame, nmi->znmi_frame); break;
    case 6u: m1_yd_ai(frame); break;
    case 8u: m1_cwu_ai(frame, nmi); break;
    case 9u: m1_wm1_ai(frame); break;
    case 10u: m1_wm2_ai(frame); break;
    default: break;
    }
}

/* The MM1 bosses whose AI the port runs (mm1_boss_converted). */
static uint8_t m1_boss_ported(const MM2FrameState *frame)
{
    int st = m1_stage(frame);
    return (uint8_t)(st >= 0 && st <= 9 && mm1_boss_converted((unsigned)st) && frame->mm1obj.live);
}

/* ── CWU-01P (boss 8, Wily 3; M8): home/cwu_01p.asm.  Slot 1 is not used:
 * the boss is seven bubbles ($3A) in turn, the HP bar losing 4 a kill. */
static uint8_t m1_cwu_speed(Mm1ObjState *o, uint8_t s, uint8_t table)
{
    m1_speed_init(o, s, m1rd(7u, (uint16_t)(M1_B7_CWU_SPEEDS + table * 7u + o->btimer)));
    return 1u;
}

/* _cwu_01p_ai 7:F4A6: a bubble at one of three corners; 0 if no slot. */
static uint8_t m1_cwu_spawn(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k = m1_rnd(o, 3u), c = m1_generate(frame, 0x3Au);
    if (c == 0xFFu) { return 0u; }
    o->flag[c] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
    o->x[c] = m1rd(7u, (uint16_t)(M1_B7_CWU_SPEEDS + 21u + k));
    o->y[c] = m1rd(7u, (uint16_t)(M1_B7_CWU_SPEEDS + 24u + k));
    o->t[c] = 0xDEu;
    if (k == 0u) { return m1_cwu_speed(o, c, 2u); }          /* top middle: down */
    if (k == 1u) { o->flag[c] |= M1F_RIGHT; }                 /* bottom left: right */
    return m1_cwu_speed(o, c, 0u);
}

/* _cwu_01p_boss_ai 7:EC4F: the first bubble after $3F frames, the next
 * $7E after a kill; at 0 HP the stage is clear (no _boss_death). */
static void m1_cwu_ai(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->bp < 6u) {
        if (--o->btimer == 0u) {
            o->btimer = 0u;
            o->bp++;
            o->cur = 0u;
            (void)m1_cwu_spawn(frame);
        }
        return;
    }
    if (o->bp == 6u) { return; }
    if (o->hp[1] == 0u) { m1_wily_clear(frame, nmi, 0u); return; }
    if (--o->bstage == 0u) {
        o->cur = 0u;
        if (m1_cwu_spawn(frame)) { o->bp--; }
    }
}

/* The bubble, $3A: 7:F3FC.  Loops the room clockwise, firing three shots
 * ($7C) at Mega Man every $DE frames. */
static void m1_ai_cwu_bubble(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    if ((o->fst[s] & 0xF0u) == 0x30u) { o->fst[s] = 0x30u; }
    if (o->frozen[s] == 0u) {
        o->t[s]--;
        if (o->t[s] < 0x60u && (o->t[s] & 0x1Fu) == 0u) {
            uint8_t sf = o->flag[s], d = m1_face(o, s), c = m1_generate(frame, 0x00u);
            if (c != 0xFFu) {
                o->ptr[c] = 0x7Cu;
                (void)m1_aim(o, c, 0x00u, 0x02u, d, (uint8_t)(o->y[s] - o->y[0]),
                             (uint8_t)(o->y[s] >= o->y[0]));
            }
            o->flag[s] = sf;
            if (o->t[s] == 0u) { o->t[s] = 0xDEu; }
        }
    }
    m1_cec(frame);
    if (o->id[s] == 0x1Bu) {                         /* _cwu_01p_killed */
        uint8_t v;
        o->btimer++;
        o->bp++;
        v = m1rd(7u, (uint16_t)(M1_B7_CWU_SPEEDS + 27u - 1u + o->btimer));
        if (nmi != NULL) { nmi->pal_out_0356[26] = v;  nmi->nmi_palette_stream[26] = v; }
        o->bstage = 0x7Eu;
        o->hp[1] = (uint8_t)(o->hp[1] - 0x04u);
        return;
    }
    if (o->ys[s] == 0u) {                            /* along the top or bottom */
        if (o->flag[s] & M1F_RIGHT) { if (o->x[s] >= 0xD0u) { (void)m1_cwu_speed(o, s, 2u); } }
        else if (o->x[s] < 0x30u) { (void)m1_cwu_speed(o, s, 1u); }
    } else if (!(o->ys[s] & 0x80u)) {                /* up */
        if (o->y[s] < 0x40u) { o->flag[s] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE | M1F_RIGHT);
                               (void)m1_cwu_speed(o, s, 0u); }
    } else if (o->y[s] >= 0xA0u) {                   /* down */
        o->flag[s] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
        (void)m1_cwu_speed(o, s, 0u);
    }
}

/* _stage_clear for a Wily boss (MM1: tally, then the next Wily stage): the
 * port hands over to MM2's boss-death flow, whose LC1F0 goes on to the next
 * stage (port_mm1_next_stage).  Slot `keep` (kneeling Wily; 0 = none) stays
 * on screen, as MM1 leaves him. */
static void m1_wily_clear(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t keep)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t x;
    frame->obj_spawn_06c0[1] = 0u;
    for (x = 1u; x < MM1_OBJ_SLOTS; ++x) { if (x != 0x1Fu && x != keep) { o->y[x] = 0xF8u; } }
    o->bp = 0u;
    o->btimer = 0u;
    o->boss_dead = 1u;
    nmi->z05aa_obj_dead++;
}

/* A Wily boss's CHR load (_tiles_update): pieces of 32 bytes (two tiles) a
 * frame through the NMI's stream, the loads in turn; `rot` loads are
 * palette-rotated (sprite tiles MM1 draws with palette 0/1). */
static void m1_chr_queue(Mm1ObjState *o, uint8_t bank, uint16_t cpu, uint16_t ppu,
                         uint8_t pieces, uint8_t rot)
{
    uint8_t k = o->chr_n;
    if (k >= 3u) { return; }
    o->chr_src[k] = (uint32_t)bank * 0x4000u + (uint16_t)(cpu - 0x8000u);
    o->chr_dst[k] = ppu;
    o->chr_left[k] = pieces;
    o->chr_rot[k] = rot;
    o->chr_n = (uint8_t)(k + 1u);
}

static void m1_rot_tile(uint8_t *t)                /* MM1 palette 0/1 -> MM2's */
{
    static const uint8_t k_rot[4] = { 0u, 2u, 3u, 1u };
    uint8_t r, b;
    for (r = 0u; r < 8u; ++r) {
        uint8_t lo = 0u, hi = 0u;
        for (b = 0u; b < 8u; ++b) {
            uint8_t v = k_rot[((t[r] >> (7u - b)) & 1u) | (((t[r + 8u] >> (7u - b)) & 1u) << 1)];
            lo = (uint8_t)(lo | ((v & 1u) << (7u - b)));
            hi = (uint8_t)(hi | (((v >> 1) & 1u) << (7u - b)));
        }
        t[r] = lo;  t[r + 8u] = hi;
    }
}

static void m1_chr_stream(Mm1ObjState *o)
{
    uint8_t k;
    if (o->chr_n == 0u || s_mm1_prg == NULL || s_m1_nmi == NULL ||
        s_m1_nmi->z47_stream_upload_count != 0u) { return; }
    s_m1_nmi->nmi_ld1df_addr_03b6 = (uint8_t)(o->chr_dst[0] >> 8);
    s_m1_nmi->nmi_ld1df_addr_03b7 = (uint8_t)o->chr_dst[0];
    memcpy(s_m1_nmi->nmi_ld1df_stream_03b8, &s_mm1_prg[o->chr_src[0]], 0x20u);
    if (o->chr_rot[0]) { m1_rot_tile(s_m1_nmi->nmi_ld1df_stream_03b8);
                         m1_rot_tile(&s_m1_nmi->nmi_ld1df_stream_03b8[16]); }
    s_m1_nmi->z47_stream_upload_count = 0x20u;
    o->chr_src[0] += 0x20u;  o->chr_dst[0] = (uint16_t)(o->chr_dst[0] + 0x20u);
    if (--o->chr_left[0] != 0u) { return; }
    for (k = 1u; k < o->chr_n; ++k) {             /* the next load */
        o->chr_src[k - 1u] = o->chr_src[k];  o->chr_dst[k - 1u] = o->chr_dst[k];
        o->chr_left[k - 1u] = o->chr_left[k];  o->chr_rot[k - 1u] = o->chr_rot[k];
    }
    o->chr_n--;
}

/* ── The Yellow Devil (boss 6, Wily 1; M8): bosses_ai.asm 1762-2285.  Its
 * body is background tiles, 2x2-tile cells drawn and erased as the blobs
 * ($38) fly across (the port's nametable queue); slot 1 is the eye. */
static void m1_nt_write(uint16_t addr, const uint8_t d[4])
{
    uint8_t n;
    if (s_m1_nmi == NULL || s_m1_nmi->port_nt_n >= 16u) { return; }
    n = s_m1_nmi->port_nt_n++;
    s_m1_nmi->port_nt_addr[n] = addr;
    s_m1_nmi->port_nt_len[n] = 0u;
    memcpy(s_m1_nmi->port_nt_data[n], d, 4u);
}

/* A nametable row of n <= 12 bytes from MM1's bank/address. */
static void m1_nt_row(uint16_t addr, uint8_t bank, uint16_t src, uint8_t n)
{
    uint8_t k, e;
    if (s_m1_nmi == NULL || s_m1_nmi->port_nt_n >= 16u || n == 0u || n > 12u) { return; }
    e = s_m1_nmi->port_nt_n++;
    s_m1_nmi->port_nt_addr[e] = addr;
    s_m1_nmi->port_nt_len[e] = n;
    for (k = 0u; k < n; ++k) { s_m1_nmi->port_nt_data[e][k] = m1rd(bank, (uint16_t)(src + k)); }
}

/* A string list as MM1's (n, hi, lo, n bytes) x count at bank:src. */
static void m1_nt_strings(uint8_t bank, uint16_t src, uint8_t count)
{
    uint8_t k;
    for (k = 0u; k < count; ++k) {
        uint8_t n = m1rd(bank, src);
        uint16_t a = (uint16_t)((m1rd(bank, (uint16_t)(src + 1u)) << 8) | m1rd(bank, (uint16_t)(src + 2u)));
        m1_nt_row(a, bank, (uint16_t)(src + 3u), n);
        src = (uint16_t)(src + 3u + n);
    }
}

static uint16_t m1_yd_cell(const Mm1ObjState *o, uint8_t s)   /* 7:E944 */
{
    return (uint16_t)(0x2400u + ((o->y[s] & 0xF0u) << 2) + ((uint8_t)(o->x[s] - 0x08u) >> 3));
}

static void m1_yd_tiles(uint16_t tab, uint8_t d[4])
{
    uint8_t k;
    for (k = 0u; k < 4u; ++k) { d[k] = m1rd(7u, (uint16_t)(tab + k)); }
}

/* _draw_yellow_devil_tiles 7:E873: the cell blob s arrived at. */
static void m1_yd_draw(const Mm1ObjState *o, uint8_t s)
{
    uint8_t y = o->t[s], d[4];
    uint16_t e = (uint16_t)(M1_B7_YD_TILES + y);
    if (m1rd(7u, e) == 0xFFu) {                    /* a double cell */
        uint8_t k = m1rd(7u, (uint16_t)(e + 1u));
        m1_yd_tiles((uint16_t)(M1_B7_YD_SPECIAL + k), d);
        m1_nt_write((uint16_t)((m1rd(7u, (uint16_t)(e + 2u)) << 8) | m1rd(7u, (uint16_t)(e + 3u))), d);
        m1_yd_tiles((uint16_t)(M1_B7_YD_SPECIAL + (k | 4u)), d);
        m1_nt_write(m1_yd_cell(o, s), d);
        return;
    }
    m1_yd_tiles(e, d);
    m1_nt_write(m1_yd_cell(o, s), d);
}

/* _yellow_devil_disappear 7:E8C5: blob s leaves its cell (erased, with the
 * room's own tiles back under two of the doubles). */
static void m1_yd_erase(const Mm1ObjState *o, uint8_t s)
{
    static const uint8_t k_zero[4] = { 0u, 0u, 0u, 0u };
    uint8_t y = (o->t[s] >= 0x4Cu) ? (uint8_t)(o->t[s] - 0x4Cu) : (uint8_t)(o->t[s] + 0x4Cu), d[4];
    uint16_t e = (uint16_t)(M1_B7_YD_TILES + y);
    if (m1rd(7u, e) == 0xFFu) {
        uint16_t a = (uint16_t)((m1rd(7u, (uint16_t)(e + 2u)) << 8) | m1rd(7u, (uint16_t)(e + 3u)));
        if (y == 0x08u || y == 0x54u) {           /* written twice, as MM1 does */
            m1_yd_tiles((uint16_t)(M1_B7_YD_SPECIAL + ((y == 0x08u) ? 0x40u : 0x44u)), d);
            m1_nt_write(a, d);
            m1_nt_write(a, d);
        } else {
            m1_nt_write(a, k_zero);
        }
    }
    m1_nt_write(m1_yd_cell(o, s), k_zero);
}

/* _yellow_devil_create_blob 7:E82A: blob ms leaves its side for the same
 * cell on the other. */
static uint8_t m1_yd_blob(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t y = o->bstage, c, a;
    o->cur = 0u;
    c = m1_generate(frame, 0x38u);
    if (c == 0xFFu) { return 0xFFu; }
    if (y < 0x13u) {
        o->flag[c] = (uint8_t)(M1F_MEGAMAN | M1F_RIGHT);
        a = m1rd(7u, (uint16_t)(M1_B7_YD_CELLS + 0x13u + y));      /* left cells */
    } else {
        o->flag[c] = M1F_MEGAMAN;
        a = m1rd(7u, (uint16_t)(M1_B7_YD_CELLS + (uint8_t)(y - 0x13u)));
    }
    o->x[c] = (uint8_t)(a & 0xF0u);
    a = m1rd(7u, (uint16_t)(M1_B7_YD_CELLS + y));                   /* runs on into the left's */
    o->hp[c] = (uint8_t)(a & 0xF0u);
    o->y[c] = (uint8_t)((uint8_t)(a << 4) | 0x08u);
    o->t[c] = (uint8_t)(y << 2);
    m1_speed_init(o, c, 0x08u);
    o->bstage++;
    return c;
}

/* The live BG palette 1, colours 1-3 (and the one the flashes return to). */
static void m1_bg_pal1(Mm1ObjState *o, uint16_t tab)
{
    uint8_t k;
    for (k = 0u; k < 3u; ++k) {
        uint8_t v = m1rd(7u, (uint16_t)(tab + k));
        o->pal_orig[5u + k] = v;
        if (s_m1_nmi != NULL) {
            s_m1_nmi->pal_out_0356[5u + k] = v;
            s_m1_nmi->nmi_palette_stream[5u + k] = v;
            s_m1_nmi->pal_table_0376[5u + k] = v;
        }
    }
}

static void m1_yd_blob_continue(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->btimer != 0x19u) { o->btimer++; return; }
    o->btimer = 0u;
    (void)m1_yd_blob(frame);
}

static void m1_yd_ai(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t c, f;
    if (o->binv != 0u) {                          /* one hit per opening */
        if (o->binv != 0x04u) { o->pal_flash = 0x08u;  o->frozen[1] = 0u; }
        o->binv = 0x05u;
    }
    switch (o->bp) {
    case 0x05u:                                   /* ready */
        if (--o->bstage != 0u) { break; }
        m1_bg_pal1(o, M1_B7_YD_PALETTE);
        o->bp++;
        o->screen[1] = o->screen[0];
        o->ptr[1] = 0x7Au;
        o->t[1] = o->frozen[1] = 0u;
        o->btimer = 0u;
        break;
    case 0x06u:                                   /* right_blob */
        if (o->bstage == 0x13u) { o->bp++;  o->btimer = 0x40u;  break; }
        if (o->btimer != 0x19u) { o->btimer++;  break; }
        o->btimer = 0u;
        c = m1_yd_blob(frame);
        if (c != 0xFFu) { o->x[c] = 0x08u;  o->fst[c] = 0x31u;  m1_speed_init(o, c, 0x24u); }
        break;
    case 0x07u: case 0x0Au:                       /* eye */
        if (--o->btimer != 0u) { break; }
        c = m1_rnd(o, 5u);
        o->x[1] = m1rd(7u, (uint16_t)(M1_B7_YD_EYE + (uint8_t)(c * 2u) + ((o->bp == 0x07u) ? 0u : 1u)));
        o->y[1] = m1rd(7u, (uint16_t)(M1_B7_YD_EYE + 10u + c));
        o->flag[1] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
        o->fst[1] = 0u;
        (void)m1_bcompare(o);
        o->bp++;
        break;
    case 0x08u: case 0x0Bu:                       /* shoot */
        f = o->fst[1];
        if (f == 0u) { o->bp++;  o->y[1] = 0xF8u;  o->binv = 0u;  break; }   /* the eye shuts */
        if (f < 0x20u || f >= 0x30u) { break; }
        if (f == 0x20u) {
            uint8_t d = m1_bcompare(o);
            o->cur = 1u;
            c = m1_generate(frame, 0x2Du);
            if (c != 0xFFu) {
                (void)m1_aim(o, c, 0x00u, 0x07u, d, (uint8_t)(o->y[1] - o->y[0]),
                             (uint8_t)(o->y[1] >= o->y[0]));
            }
            o->btimer = 0x3Fu;
            break;
        }
        o->fst[1] = (--o->btimer == 0u) ? 0x30u : 0x21u;    /* held open */
        break;
    case 0x09u:                                   /* left_blob */
        if (o->bstage == 0x26u) { o->bp++;  o->btimer = 0x30u;  o->bstage = 0u;  break; }
        m1_yd_blob_continue(frame);
        break;
    case 0x0Cu:                                   /* return_right_blob */
        if (o->bstage == 0x13u) { o->btimer = 0x30u;  o->bp = 0x07u;  break; }
        m1_yd_blob_continue(frame);
        break;
    default:
        break;
    }
}

/* The blob, $38: 5:BCF4.  Waits (forming), erases its cell and flies at 4
 * px/frame, lands, splats, draws the cell on the other side (with a
 * contact column, $39, for some) and goes. */
static void m1_ai_yd_part(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t f;
    m1_cec(frame);
    f = o->fst[s];
    if (f < 0x30u) { return; }
    if (f == 0x30u) { o->xs[s] = 0x04u;  m1_yd_erase(o, s);  return; }
    if (f < 0x70u) {
        if (f == 0x64u) { o->fst[s] = 0x30u; }
        if ((o->flag[s] & M1F_RIGHT) ? (o->x[s] < o->hp[s]) : (o->x[s] >= o->hp[s])) { return; }
        o->x[s] = o->hp[s];                       /* @arrived */
        o->fst[s] = 0x70u;
        m1_clean_speed(o, s);
        return;
    }
    if (f == 0x93u) {
        int k;
        for (k = 7; k >= 0; --k) {
            if (m1rd(5u, (uint16_t)(M1_B5_YD_COLUMNS + k)) == o->t[s]) { break; }
        }
        if (k >= 0) {
            uint8_t c = m1_generate(frame, 0x39u);
            if (c != 0xFFu) {
                o->flag[c] = (uint8_t)(M1F_MEGAMAN | M1F_INVISIBLE);
                m1_speed_init(o, c, 0x08u);
                o->y[c] = 0x78u;
                o->t[c] = (uint8_t)k;
            }
        }
        m1_yd_draw(o, s);
        return;
    }
    if (f == 0x94u) { m1_delete(o, s); }
}

/* ── The Wily Machine (boss 9, then 10: Wily 4; M8): bosses_ai.asm 2630-2782,
 * home/load_cwu_01p_wily_machine_1.asm, generate_wily_machine_1_phase_2.asm.
 * Its body is background rows that sway by forced scroll; its parts are
 * slots $10-$15; slot 1 the weak point. */

/* _generate_object_common into slot x from slot src, with id. */
static void m1_gen_common(Mm1ObjState *o, uint8_t x, uint8_t id, uint8_t src)
{
    o->id[x] = id;  o->ptr[x] = 0xFFu;
    o->y[x] = o->y[src];  o->x[x] = o->x[src];  o->screen[x] = o->screen[src];
    o->flag[x] = (uint8_t)((o->flag[src] & M1F_RIGHT) | M1F_MEGAMAN);
    o->hp[x] = 0x14u;
    o->fst[x] = o->t[x] = o->frozen[x] = 0u;
    if (x >= 0x10u) { o->thread[x - 0x10u] = 0u; }
}

/* _run_wily_machine_1_ai 7:ECB8: the sway ($6C..$EC, 0.32 px a frame), the
 * parts with it, and the BG scroll that carries the body. */
static void m1_wm_run(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k = (uint8_t)(o->bp - 5u), s, i;
    uint32_t d = ((uint32_t)m1rd(7u, (uint16_t)(M1_B7_WM_SWAY + 4u + k)) << 16) |
                 ((uint32_t)m1rd(7u, (uint16_t)(M1_B7_WM_SWAY + 2u + k)) << 8) |
                 m1rd(7u, (uint16_t)(M1_B7_WM_SWAY + k));
    uint16_t v;
    o->cur = 1u;
    if (o->binv != 0u && o->binv == 0x04u) { o->pal_flash = 0x08u; }   /* the hit flash */
    for (i = 0u; i < 7u; ++i) {
        uint32_t p;
        s = (i == 0u) ? 1u : (uint8_t)(0x0Fu + i);
        p = (((uint32_t)o->screen[s] << 16) | ((uint32_t)o->x[s] << 8) | o->xf[s]) + d;
        o->xf[s] = (uint8_t)p;  o->x[s] = (uint8_t)(p >> 8);  o->screen[s] = (uint8_t)(p >> 16);
        if (i != 0u) { o->y[s] = m1rd(7u, (uint16_t)(M1_B7_WM_SWAY + 6u + (uint8_t)(i - 1u))); }
    }
    if (o->bp == 5u) { if (o->x[0x10] < 0x6Cu) { o->bp++; } }
    else if (o->x[0x10] >= 0xECu) { o->bp--; }
    v = (uint16_t)(0x00ACu - o->x[0x10]);
    o->force_x = (uint8_t)v;
    o->force_screen = (uint8_t)(frame->z20_scroll_x_hi - ((v >> 8) & 1u));
    o->force_flag = 1u;
}

static void m1_wm1_ai(MM2FrameState *frame)          /* 7:EC7C */
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t z0c = 0u, d, x;
    o->frozen[0x11]++;
    m1_wm_run(frame);
    d = m1_bcompare(o);
    if (d >= 0x08u) { z0c = (uint8_t)(d - 0x08u); }
    if (--o->btimer != 0u) { return; }
    o->btimer = 0x20u;
    {
        uint16_t v = m1_div(z0c, 0x33u);
        x = m1_free_slot(o, 0x16u);
        if (x == 0xFFu) { return; }
        m1_bshoot_at(o, 0x10u, x);                   /* a lob */
        o->xs[x] = (uint8_t)(v >> 8);  o->xsf[x] = (uint8_t)v;
    }
}

static void m1_wm2_ai(MM2FrameState *frame)          /* 7:ED45 */
{
    Mm1ObjState *o = &frame->mm1obj;
    m1_wm_run(frame);
    o->y[0x11] = 0x73u;
    if (--o->btimer == 0u) {
        uint8_t d, x, b;
        o->btimer = 0x7Eu;
        d = m1_bcompare(o);
        o->cur = 1u;
        x = m1_free_slot(o, 0x16u);
        if (x != 0xFFu) {
            m1_bshoot_at(o, 0x11u, x);               /* the invisible carrier */
            o->id[x] = 0x49u;
            o->cur = x;
            (void)m1_aim(o, x, 0x00u, 0x02u, d, (uint8_t)(o->y[x] - o->y[0]),
                         (uint8_t)(o->y[x] >= o->y[0]));
            b = m1_free_slot(o, 0x16u);             /* (MM1 does not check) */
            if (b != 0xFFu) { m1_gen_common(o, b, 0x48u, x);  o->hp[b] = x; }
        }
    }
    o->flag[1] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
}

/* The ball, $48: 5:BDEB, circling its carrier (hp). */
static void m1_ai_wm_ball(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k = o->hp[s], y;
    uint16_t v;
    o->t[s]--;
    y = (uint8_t)((o->t[s] >> 2) & 7u);
    o->y[s] = (uint8_t)(o->y[k] + m1rd(5u, (uint16_t)(M1_B5_FLIP_TRAJ + y)));
    v = (uint16_t)(o->x[k] + m1rd(5u, (uint16_t)(M1_B5_FLIP_TRAJ + 8u + y)));
    o->x[s] = (uint8_t)v;
    o->screen[s] = (uint8_t)(o->screen[k] + m1rd(5u, (uint16_t)(M1_B5_FLIP_TRAJ + 16u + y)) + (v >> 8));
    m1_cec(frame);
}

/* Wily, $4A: 5:BE26.  Falls, lands, bows; then the stage is clear. */
static void m1_ai_wily(MM2FrameState *frame, uint8_t s)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t f = (uint8_t)(o->fst[s] & 0xF0u);
    if (f == 0u) {
        o->fst[s] = 0u;
        m1_cec(frame);
        if (o->ztsa[1] != 0u) { o->fst[s] = 0x10u; }
        return;
    }
    if (f == 0xB0u) {                         /* (_stage_clear: once) */
        o->fst[s] = f;
        if (!o->boss_dead) { m1_wily_clear(frame, s_m1_nmi, s); }
    }
}

/* _run_objects 5:98EA: slots 2-31 in order, enemies by their AI, the rest
 * by the generic mover. */
static void m1_run_objects(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t s;
    o->fh_n = 0u;                          /* zfoot_holder_index */
    for (s = 2u; s < MM1_OBJ_SLOTS; ++s) {
        if (o->y[s] == 0xF8u) { continue; }
        if (o->ptr[s] != 0xFFu) { m1_run_nonenemy(frame, s); }
        else if (s >= 0x10u) { m1_run_ai(frame, s, s_m1_nmi_frame); }
    }
}

/* _explosion @loop_1 (home/explosion.asm): on its timer's 12, 8 and 4, a
 * piece ($5F, id $F8 -- A after _check_object) at 7:C30E's offsets from the
 * boss. */
static void m1_wm_piece(Mm1ObjState *o, uint8_t y)
{
    uint8_t x = m1_free_slot(o, 0x02u);
    uint16_t v;
    if (x == 0xFFu) { return; }
    m1_gen_common(o, x, 0xF8u, 1u);
    o->ptr[x] = 0x5Fu;
    o->flag[x] = M1F_MISC;
    o->fst[x] = 0x10u;
    v = (uint16_t)(o->x[x] + m1rd(7u, (uint16_t)(M1_B7_EXPL_BEFORE + y - 1u)));
    o->x[x] = (uint8_t)v;
    o->screen[x] = (uint8_t)(o->screen[x] + m1rd(7u, (uint16_t)(M1_B7_EXPL_BEFORE + 3u + y - 1u)) +
                             (v >> 8));
    o->y[x] = (uint8_t)(o->y[x] + m1rd(7u, (uint16_t)(M1_B7_EXPL_BEFORE + 6u + y - 1u)));
    m1_speed_init(o, x, 0x08u);
}

/* _generate_wily_machine_1_phase_2 7:F28E @loop_2, row r (ztiles_address
 * 7 - r): a row of the front breaks off, a piece of debris flies. */
static void m1_wm_break_row(Mm1ObjState *o, uint8_t r)
{
    uint16_t src = M1_B7_WM_BREAK;
    uint8_t t = (uint8_t)(7u - r), x;
    while (r-- != 0u) { src = (uint16_t)(src + 3u + m1rd(7u, src)); }
    m1_nt_strings(7u, src, 1u);
    x = m1_free_slot(o, 0x16u);
    if (x == 0xFFu) { return; }
    m1_gen_common(o, x, 0x01u, 1u);
    o->ptr[x] = 0x84u;
    o->x[x] = (uint8_t)(o->x[x] + m1rd(7u, (uint16_t)(M1_B7_WM_DEBRIS + t)));
    o->y[x] = (uint8_t)(o->y[x] - m1rd(7u, (uint16_t)(M1_B7_WM_DEBRIS + 7u + t)));
    m1_speed_init(o, x, m1rd(7u, (uint16_t)(M1_B7_WM_DEBRIS + 14u + t)));
    o->flag[x] = (uint8_t)(M1F_TEMPORARY | M1F_RIGHT);
}

/* The end of _generate_wily_machine_1_phase_2: the weak point moves up into
 * Wily's cockpit, boss 10 fights on. */
static void m1_wm_phase2(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint16_t v;
    (void)frame;
    m1_bg_pal1(o, (uint16_t)(M1_B7_WM_DEBRIS + 21u));
    o->bcur = 10u;
    v = (uint16_t)(o->x[1] + 0x04u);
    o->x[1] = (uint8_t)v;
    o->x[0x11] = (uint8_t)(o->x[1] + 0x1Cu + (v >> 8));
    v = (uint16_t)(o->y[1] - 0x10u);
    o->y[1] = (uint8_t)v;
    o->y[0x11] = (uint8_t)(o->y[1] - 0x04u - ((v >> 8) & 1u));
    o->ptr[1] = 0x85u;
    o->flag[0x11] = 0u;  o->fst[0x11] = 0u;
    o->ptr[0x11] = 0x83u;
    m1_speed_init(o, 0x11u, 0x08u);
    o->btimer = 0x80u;
    o->bp = 5u;
}

/* _boss_death @is_wily_machine_1_phase_2 7:CB03: it bursts, the lights go
 * down, the sprite pages become kneeling Wily's (then 128 frames of
 * explosion before Wily drops out). */
static void m1_wm_defeated(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k;
    o->cur = 0x10u;
    m1_enemies_explosion(frame);
    o->y[0x10] = o->y[1] = 0xF8u;
    for (k = 0u; k < 4u; ++k) { o->y[0x12u + k] = 0xF8u; }
    for (k = 0u; k < 8u; ++k) {
        uint8_t v = (k == 1u || k == 5u) ? 0x00u : 0x0Fu;
        o->pal_orig[4u + k] = v;
        if (s_m1_nmi != NULL) {
            s_m1_nmi->pal_out_0356[4u + k] = v;  s_m1_nmi->nmi_palette_stream[4u + k] = v;
            s_m1_nmi->pal_table_0376[4u + k] = v;
        }
    }
    m1_chr_queue(o, 2u, 0xB900u, 0x0B00u, 0x08u, 1u);   /* MM1 sprite $90-$9F */
    m1_chr_queue(o, 2u, 0xB200u, 0x0C00u, 0x08u, 1u);   /* and $A0-$AF       */
    o->frozen[0x11]++;
    o->bp = 0u;
    frame->obj_spawn_06c0[1] = 0u;
}

/* One frame of the Wily Machine's _boss_death (home/boss_death.asm) and
 * what follows it, blocking loops of MM1's own, a frame at a time: nothing
 * else of the stage loop runs (Mega Man is held).
 *   1  _clear_timer $20: the world frozen, 32 frames (from the hit's own)
 *   2  _explosion: 12 frames of _run_objects, a piece on 12, 8 and 4
 *   3  (the next frame) its ring; then, phase 1, _boss_hp_filled_regular:
 *      the HP bar refills a unit on each even frame, only the draw runs
 *   4  seven rows of the front and their debris, a frame each, with
 *      _run_objects; then boss 10 (the frame after, the stage loop's own)
 *   5  phase 2: the burst (a draw), 15 more frames of CHR loads, 128 of
 *      _run_objects; then (the frame after) Wily ($4A) drops out.
 * Returns 1 while it runs. */
static int m1_wm_seq_frame(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t s;
    switch (o->wm_seq) {
    case 1u:
        for (s = 1u; s < MM1_OBJ_SLOTS; ++s) { if (o->y[s] != 0xF8u) { o->frozen[s]++; } }
        if (++o->wm_c == 0x20u) { o->wm_seq = 2u;  o->wm_c = 0u; }
        return 1;
    case 2u: {
        uint8_t t = (uint8_t)(12u - o->wm_c);
        if ((t & 3u) == 0u) { m1_wm_piece(o, (uint8_t)(t >> 2)); }
        m1_run_objects(frame);
        if (++o->wm_c == 12u) { o->wm_seq = 3u;  o->wm_c = 0u; }
        return 1;
    }
    case 3u:
        if (o->wm_c == 0u) {
            m1_refight_ring(frame);
            mm1_track_push(frame, M1S_EXPLOSION);
            o->wm_c = 1u;
            if (o->bcur == 10u) {
                m1_wm_defeated(frame);
                o->wm_seq = 5u;  o->wm_c = 0u;
                return 1;
            }
        }
        if (o->hp[1] != 0x1Cu) {
            if ((s_m1_nmi_frame & 1u) == 0u) {         /* _boss_hp_filled */
                o->hp[1]++;
                if ((s_m1_nmi_frame & 7u) == 0u) { mm1_track_push(frame, M1S_REFILL); }
            }
            return 1;
        }
        mm1_track_push(frame, M1S_MUTE_SFX);
        o->wm_seq = 4u;  o->wm_c = 0u;
        /* fall through - the rows start this frame */
    case 4u:
        if (o->wm_c == 7u) {
            m1_wm_phase2(frame);
            o->wm_seq = 0u;
            return 0;
        }
        m1_wm_break_row(o, o->wm_c);
        m1_run_objects(frame);
        o->wm_c++;
        return 1;
    case 5u:
        if (o->wm_c < 15u) { o->wm_c++; return 1; }   /* _tiles_update x 2 (its 16th
                                                         wait ended the burst's frame) */
        if (o->wm_c < 15u + 128u) { m1_run_objects(frame); o->wm_c++; return 1; }
        m1_gen_common(o, 0x11u, 0x4Au, 0x11u);
        o->flag[0x11] = (uint8_t)(M1F_MAP | M1F_TEMPORARY);
        o->ys[0x11] = 0x02u;
        o->wm_seq = 0u;
        return 0;
    default:
        return 0;
    }
}

/* The loaders (_load_*, blocking cutscenes in MM1: one _run_bosses_ai pass)
 * for bosses 6-8: each ends with p = 5.  The HP bar is filled at once. */
static void m1_wily_load(MM2FrameState *frame, uint8_t b)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->bcur = b;
    o->bflag = o->btimer = o->binv = 0u;
    o->boss_room = 1u;
    o->boss_dead = 0u;
    o->hp[1] = 0x1Cu;                             /* _boss_hp_filled_regular */
    if (b == 8u) {                                /* CWU-01P: @common */
        o->btimer = 0x3Fu;
        o->bp = 5u;
    }
    if (b == 7u) {                                /* the Copy Robot */
        uint8_t k, x;
        uint16_t n;
        if (o->ptr[0] != 0x00u) {                 /* waits for Mega Man to stand */
            /* MM1 forces Down on entering Wily 2's boss segment (stage_loop.asm
             * @force_pressed_on_stage_table): come in down the ladder and he
             * climbs on down and lands.  MM2's boss loop clears the pad, so
             * without it he hung on the ladder for good, the intro waiting
             * for him to stand (tools/mm1_farmcheck.py, the ROM's route). */
            o->force_pad = 0x20u;
            o->bp = 2u;
            return;
        }
        o->force_pad = 0u;
        /* MM1's ~800-frame intro in one go: Mega Man slides to $50, the
         * telebeams, the Copy Robot appears (_bosses_ai_run_regular, ms $5E)
         * and stands through 128 + 56 + 144 + 16 frames, everything else is
         * cleared, SP3 becomes grey. */
        m1_boss_spawn(frame, 7u);
        o->bstage = 0x5Eu;
        {   /* The HP fill counts on even frames only: 55 or 56 frames by the
             * frame-counter parity where it starts -- after the slide to $50
             * (one frame a pixel), 128 + 144 + 48 + 128 frames of beams, and
             * the 128 the Copy Robot stands before it. */
            uint8_t start = (uint8_t)(s_m1_nmi_frame + (uint8_t)(0x50u - o->x[0] - 1u) + 576u);
            uint16_t fill = (start & 1u) ? 56u : 55u;
            for (n = 0u; n < 128u + fill + 144u + 16u; ++n) { m1_advance_fst(o, 1u); }
        }
        o->intro_hold = 1u;                       /* (the replay's intro draws are done) */
        for (x = 0x10u; x < 0x14u; ++x) { o->id[x] = 0x00u; }   /* the beams, made as id 0 */
        for (x = 2u; x < MM1_OBJ_SLOTS; ++x) { o->y[x] = 0xF8u; }
        for (k = 0u; k < 3u; ++k) {
            uint8_t v = m1rd(7u, (uint16_t)(M1_B7_CR_PALETTE + k));
            if (s_m1_nmi != NULL) {
                s_m1_nmi->pal_out_0356[29u + k] = v;
                s_m1_nmi->nmi_palette_stream[29u + k] = v;
            }
        }
        if (!s_mm1_replaying) {                   /* MM2's Mega Man where MM1's ends */
            frame->obj_x_hi_0460[0] = 0x50u;
            frame->obj_flags_0420[0] |= 0x40u;
        }
        o->hp[1] = 0x1Cu;
        o->bp = 5u;
    }
    if (b == 9u) {                                /* the Wily Machine: 7:F128 */
        static const uint8_t k_part_ids[6] = { 0x00u, 0x01u, 0x00u, 0x02u, 0x02u, 0x02u };
        uint8_t x, k;
        uint16_t n, fill;
        m1_chr_queue(o, 3u, 0xB800u, 0x1900u, 0x38u, 0u);  /* its body: BG $90-$FF */
        m1_chr_queue(o, 2u, 0xBB00u, 0x1200u, 0x10u, 0u);  /*        and BG $20-$3F */
        m1_nt_strings(5u, M1_B5_WM_SCREEN, 12u);
        for (k = 0u; k < 8u; ++k) {                      /* the fade's last step */
            uint8_t v = m1rd(7u, (uint16_t)(M1_B7_WM_FADE + k));
            o->pal_orig[4u + k] = v;
            if (s_m1_nmi != NULL) {
                s_m1_nmi->pal_out_0356[4u + k] = v;  s_m1_nmi->nmi_palette_stream[4u + k] = v;
                s_m1_nmi->pal_table_0376[4u + k] = v;
            }
        }
        /* The parts, as the fly-in (103 object passes, 102 draws), the 128
         * frames of the fade and the HP fill (55 or 56 by the frame counter's
         * parity where it starts) leave them. */
        fill = ((uint8_t)(s_m1_nmi_frame + 314u) & 1u) ? 56u : 55u;
        for (x = 0x10u; x < 0x16u; ++x) {
            m1_gen_common(o, x, k_part_ids[x - 0x10u], 0u);
            o->flag[x] = M1F_MEGAMAN;
            m1_speed_init(o, x, 0x08u);
            if (x < 0x12u) {
                o->ptr[x] = m1rd(7u, (uint16_t)(M1_B7_WM_PARTS + (x - 0x10u)));
                o->x[x] = 0xACu;
                o->xf[x] = (uint8_t)(103u * 0x99u);      /* 103 steps of $0199 from 8.00 */
                o->y[x] = m1rd(7u, (uint16_t)(M1_B7_WM_PARTS + 2u + (x - 0x10u)));
                for (n = 0u; n < 102u; ++n) { m1_advance_fst(o, x); }
            } else {
                o->ptr[x] = m1rd(7u, (uint16_t)(M1_B7_WM_SHOWN + (x - 0x12u)));
                o->x[x] = m1rd(7u, (uint16_t)(M1_B7_WM_SHOWN + 4u + (x - 0x12u)));
                o->y[x] = m1rd(7u, (uint16_t)(M1_B7_WM_SHOWN + 8u + (x - 0x12u)));
            }
        }
        o->frozen[0x11] = 1u;
        for (x = 0x10u; x < 0x16u; ++x) {
            if (x == 0x11u) { continue; }
            for (n = 0u; n < 128u + (x == 0x10u ? fill : fill); ++n) { m1_advance_fst(o, x); }
        }
        m1_gen_common(o, 1u, 0x60u, 0u);             /* the weak point, at $60 */
        o->ptr[1] = 0x7Eu;
        o->flag[1] = (uint8_t)(M1F_MEGAMAN | M1F_SHOOTABLE);
        o->x[1] = 0x84u;  o->y[1] = 0x87u;
        m1_speed_init(o, 1u, 0x08u);
        o->hp[1] = 0x1Cu;                             /* 0, then the fill */
        for (n = 0u; n < 97u + fill; ++n) { m1_advance_fst(o, 1u); }
        o->y[0x11] = 0xF8u;
        o->btimer = 0x3Fu;
        o->bp = 5u;
        o->intro_hold = s_mm1_replaying ? 104u : 1u;   /* the replay's fly-in passes */
    }
    if (b == 6u) {                                /* the Yellow Devil */
        m1_chr_queue(o, 3u, 0xB000u, 0x1800u, 0x40u, 0u);   /* its body: BG $80-$FF */
        o->bp = 5u;
        o->flag[1] = M1F_RIGHT;
        o->bstage = 0x40u;
    }
}

/* _bosses_ai_run_regular 7:DBC4: boss b appears in slot 1, standing (it
 * does not fall in). */
static void m1_boss_spawn(MM2FrameState *frame, uint8_t b)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame);
    o->bcur = b;
    o->bflag = o->btimer = 0u;
    o->binv = 0u;
    m1_speed_init(o, 1u, 0xC4u);
    /* _generate_object_common from slot 0, then the boss's own fields. */
    o->flag[1] = (uint8_t)(M1F_MAP | M1F_MEGAMAN | M1F_SHOOTABLE | M1F_TEMPORARY);
    o->hp[1] = 0u;
    o->t[1] = o->frozen[1] = 0u;
    o->xf[1] = o->yf[1] = 0u;                 /* MM1 leaves these as they were */
    o->ptr[1]    = m1rd(7u, (uint16_t)(M1_B7_BOSS_PTR + b));
    o->x[1]      = m1rd(7u, (uint16_t)(M1_B7_BOSS_X + b));
    o->y[1]      = m1rd(7u, (uint16_t)(M1_B7_BOSS_Y + b));
    o->screen[1] = frame->obj_x_page_0440[0];
    o->fst[1] = 1u;
    o->bp = 3u;
    o->bstage = 0x5Eu;
    o->boss_room = 1u;
    o->boss_dead = 0u;
    /* _write_special_object_xcoord_speed runs with X = zcurrent_boss: slot
     * b's x speed, by its pointer (a free weapon slot, or the boss's own for
     * Ice Man). */
    if (b < MM1_OBJ_SLOTS) { m1_write_special_xs(o, b); }
    if (b == 0u) { mm1_track_push(frame, M1S_CUTMAN_MOVE); }
    /* A refight in Wily 2 comes from the left: x $40, facing right. */
    if (b != (uint8_t)stage && stage == 7) {
        o->x[1] = 0x40u;
        o->flag[1] |= M1F_RIGHT;
    }
}

/* Called from MM2's LC808 right after LA451 set the room up, in place of
 * MM1's door wait (bosses_ai.asm:11-21; the port's door is MM2's). */
static void mm1_boss_start(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (!m1_boss_ported(frame)) { return; }
    frame->obj_flags_0420[1] = 0u;            /* MM2's boss (LA451's) is not drawn */
    /* Mega Man as he is now: the loaders place the boss from slot 0, and the
     * port's last MM1 pass ran before the room's door scroll. */
    if (!s_mm1_replaying) { m1_mirror_mega(frame); }
    if (m1_stage(frame) >= 6) { m1_wily_load(frame, (uint8_t)m1_stage(frame)); }
    else { m1_boss_spawn(frame, (uint8_t)m1_stage(frame)); }   /* zcurrent_boss = stage */
    /* The boss segment's BG flash (_update_background_palette_alternative,
     * zpalette_update_flag = $48; MM1 runs it before the door timer). */
    if (s_m1_nmi != NULL) {
        uint8_t k;
        for (k = 0u; k < 16u; ++k) { o->pal_orig[k] = s_m1_nmi->pal_out_0356[k]; }
        o->pal_flash = 0x48u;
    }
    /* Bomb's and Elec's rooms are entered from above or below: MM1 closes a
     * hatch behind Mega Man (close_door_index_table), where MM2's door loop
     * (L8FE6) runs only for a horizontal entry. */
    if (frame->z37_boss_dir & 0x01u) { o->hatch = 1u; }
}

/* A Robot Master refight in a Wily stage (M8), $3B's: MM1's
 * zboss_ai_pointer = 2 with the pad forced (to the stale forced bits: none).
 * The next boss pass spawns it; MM2's boss flow is not involved -- the
 * port shows the HP bar and holds the pad itself until the fight. */
static void m1_refight_start(MM2FrameState *frame, uint8_t b)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->bcur = b;
    o->bp = 2u;
    o->refight = 1u;
}

/* _boss_death's refight path (home/boss_death.asm:36-84): no tally, no
 * music change; the room's invisible plug opens (its special block's type
 * 0, 7:C14E); in Wily 4 the teleporter to the next room appears at ($08,
 * $B0).  MM1 first freezes the world for 32 frames and bursts the boss
 * over 12 more (_clear_timer, _explosion); the port bursts it at once. */
/* _explosion's burst (home/explosion.asm): 12 pieces ($5F) from the boss. */
static void m1_refight_ring(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    int i;
    for (i = 0x0B; i >= 0; --i) {
        uint8_t c = m1_free_slot(o, 0x02u);
        if (c == 0xFFu) { break; }
        o->y[c] = o->y[1];  o->x[c] = o->x[1];  o->screen[c] = o->screen[1];
        o->ptr[c] = 0x5Fu;
        o->xsf[c] = m1rd(7u, (uint16_t)(0xF88Au + i));
        o->xs[c]  = m1rd(7u, (uint16_t)(0xF896u + i));
        o->ysf[c] = m1rd(7u, (uint16_t)(0xF8A2u + i));
        o->ys[c]  = m1rd(7u, (uint16_t)(0xF8AEu + i));
        o->flag[c] = m1rd(7u, (uint16_t)(0xF8BAu + i));
        o->fst[c] = 0x10u;
        o->frozen[c] = o->t[c] = 0u;
    }
}

static void m1_refight_death(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t cx, cy, x;
    frame->port_bosses_beaten++;              /* port (M9): the Mega Game's stats */
    for (x = 2u; x < MM1_OBJ_SLOTS; ++x) {           /* the boss's objects go */
        if (o->ptr[x] != 0xFFu && x >= 0x10u) { o->y[x] = 0xF8u; }
    }
    m1_refight_ring(frame);
    mm1_track_push(frame, M1S_EXPLOSION);
    m1_sblk_set_type(frame, m1rd(7u, (uint16_t)(M1_B7_REFIGHT_PLUG + o->bcur)), 0x00u, &cx, &cy);
    if (m1_stage(frame) != 7) {                      /* Wily 4: the teleporter */
        x = 0x1Fu;
        o->id[x] = 0x43u;  o->ptr[x] = 0xFFu;
        o->y[x] = 0xB0u;  o->x[x] = 0x08u;  o->screen[x] = o->screen[1];
        o->hp[x] = 0x14u;  o->t[x] = o->frozen[x] = 0u;  o->fst[x] = 0u;
        o->thread[x - 0x10u] = 0u;
        m1_speed_init(o, x, 0x08u);
        o->flag[x] = (uint8_t)(M1F_MEGAMAN | M1F_INVISIBLE);
    }
    o->bp = 0u;
    o->btimer = 0u;
    o->refight = 0u;
    o->boss_room = 0u;
    o->y[1] = 0xF8u;
    frame->obj_spawn_06c0[1] = 0u;
}

/* _palette_update 7:? for the boss entry: every 8 frames the alternative
 * BG palette or the original, in turn, ending on the original. */
static void m1_bg_palette(MM2ResetNmiState *nmi, const uint8_t *pal)
{
    uint8_t k;
    for (k = 0u; k < 16u; ++k) {
        nmi->pal_out_0356[k] = pal[k];
        nmi->nmi_palette_stream[k] = pal[k];
        nmi->pal_table_0376[k] = pal[k];
    }
}

static void m1_palette_flash(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    const uint8_t *pb = (frame->collision_bank_16k != NULL)
                      ? &frame->collision_bank_16k[MM1_PB_OFFSET] : NULL;
    if (pb == NULL || pb[MM1_PB_MAGIC] != MM1_PB_MAGIC_VALUE) { o->pal_flash = 0u; return; }
    if ((o->pal_flash & 7u) == 0u) {
        m1_bg_palette(nmi, (o->pal_flash & 8u) ? &pb[MM1_PB_BOSS_PAL] : o->pal_orig);
    }
    if (--o->pal_flash == 0u) { m1_bg_palette(nmi, o->pal_orig); }
}

/* Stands in for MM2's boss AI (L8003's per-boss dispatch) while an MM1 boss
 * runs: MM2's boss slot stays hidden, and MM2's boss flow reads the MM1 boss's
 * HP ($06C1, the bar), phase ($B1: 1 until the fight starts, which ends
 * LC808's loop) and position (the explosion site).  Returns 1 if it did. */
static int mm1_boss_proxy(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (!m1_boss_ported(frame) || (nmi->zb1_stage & 0x80u)) { return 0; }
    frame->obj_flags_0420[1] = 0u;
    if (o->pal_flash != 0u) { m1_palette_flash(frame, nmi); }
    if (o->hatch != 0u && frame->collision_bank_16k != NULL) {
        const uint8_t *pb = &frame->collision_bank_16k[MM1_PB_OFFSET];
        uint8_t k = (uint8_t)(o->hatch - 1u);
        if ((k & 7u) == 0u && pb[MM1_PB_MAGIC] == MM1_PB_MAGIC_VALUE) {
            mm2_track_queue_push_lc051(frame, 0x34u);
            mm1_door_step(nmi, pb, pb[MM1_PB_CLOSE_SCRIPT], (uint8_t)(k >> 3), frame->z20_scroll_x_hi);
        }
        o->hatch = (k >= 0x18u) ? 0u : (uint8_t)(o->hatch + 1u);
    }
    if (o->bp == 0u) { return 1; }
    frame->obj_spawn_06c0[1] = o->hp[1];
    nmi->zb1_stage = (o->bp >= 5u) ? 2u : 1u;
    frame->obj_x_page_0440[1] = o->screen[1];
    frame->obj_x_hi_0460[1]   = o->x[1];
    frame->obj_y_hi_04a0[1]   = o->y[1];
    return 1;
}

/* A weapon hit on the boss (_check_collision 7:C8B2, boss part): weapon
 * column w of 7:FDEE.  At 0 HP, MM2's death flow takes over (LC5A9 sees
 * $05AA): the boss and his projectiles go, MM2 explodes and grants. */
static void m1_boss_hit(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t w)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t dmg = m1rd(7u, (uint16_t)(M1_B7_BOSS_WPN_DMG + o->bcur * 8u + w));
    int stage = m1_stage(frame);
    uint8_t x;
    if (o->hp[1] <= dmg && o->refight) {        /* a refight: the stage goes on */
        o->hp[1] = 0u;
        m1_refight_death(frame);
        return;
    }
    if (o->wm_seq != 0u) { return; }
    if (o->hp[1] <= dmg && (o->bcur == 9u || o->bcur == 10u)) {
        /* not MM2's death flow: phase 2, or Wily falls out and his bow ends
         * it (m1_wm_seq_frame, from this frame on) */
        o->hp[1] = 0u;
        o->wm_seq = 1u;  o->wm_c = 0u;
        return;
    }
    if (o->hp[1] <= dmg) {
        o->hp[1] = 0u;
        if (o->bcur == 6u) { m1_bg_pal1(o, M1_B7_YD_GREY); }     /* the body turns grey */
        frame->obj_spawn_06c0[1]  = 0u;
        frame->obj_x_page_0440[1] = o->screen[1];
        frame->obj_x_hi_0460[1]   = o->x[1];
        frame->obj_y_hi_04a0[1]   = o->y[1];
        for (x = 1u; x < MM1_OBJ_SLOTS; ++x) {
            if (o->ptr[x] != 0xFFu) { o->y[x] = 0xF8u; }
        }
        o->bp = 0u;
        o->btimer = 0u;
        o->boss_dead = 1u;
        o->stomp = o->stun = o->shake = 0u;
        nmi->z05aa_obj_dead++;
        return;
    }
    o->hp[1] = (uint8_t)(o->hp[1] - dmg);
    if (stage != 6 && stage != 9) {           /* the hit spark (not Wily 1/4) */
        x = m1_free_slot(o, 0x16u);
        if (x != 0xFFu) {
            o->id[x] = 0x01u;
            o->y[x] = o->y[1];  o->x[x] = o->x[1];  o->screen[x] = o->screen[1];
            o->hp[x] = 0x14u;  o->t[x] = o->frozen[x] = 0u;
            o->thread[x - 0x10u] = 0u;
            o->ptr[x] = 0x19u;
            o->fst[x] = 1u;
            m1_speed_init(o, x, 0x08u);
            o->flag[x] = M1F_MISC;
            o->ysf[x] = 0x08u;
            o->y[x] = (uint8_t)(o->y[x] - m1rd(7u, (uint16_t)(M1_B7_SPARK_Y + stage)));
        }
    }
    o->binv = m1rd(7u, (uint16_t)(M1_B7_BOSS_INV + o->bcur));
    mm1_track_push(frame, M1S_ENEMY_HIT);
}

/* ── Per-frame entry points ───────────────────────────────────────────────── */

/* Mega Man as MM1's code reads him (slot 0), from MM2's player: position,
 * facing, the pose pointer the weapons and bosses test ($09 airborne, MM2's
 * $2C state 6; $15 on a ladder, states 9/10), and the held pad. */
static void m1_mirror_mega(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t st = frame->z2c_stage_clear;
    o->screen[0] = frame->obj_x_page_0440[0];
    o->x[0]      = frame->obj_x_hi_0460[0];
    o->y[0]      = frame->obj_y_hi_04a0[0];
    o->flag[0]   = (uint8_t)(frame->obj_flags_0420[0] & M1F_RIGHT);
    o->ptr[0]    = (st == 0x06u) ? 0x09u : (st == 0x09u || st == 0x0Au) ? 0x15u : 0x00u;
    o->wpad      = frame->z23_joy1;
    o->wpress    = frame->z27_anim_phase;   /* MM2's new-press byte */
}

/* What an MM1 weapon asked of Mega Man, as MM2 poses: the heavy throw, or
 * the shoot pose (o->t[0] = $1F; the Magnet Beam re-arms it every frame it
 * grows). */
static void m1_weapon_poses(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (o->wheavy || o->t[0] == 0x2Fu) { mm2_player_shoot_pose(frame, 0x03u); }   /* (and Super Arm's lift) */
    else if (o->t[0] == 0x1Fu) { mm2_player_shoot_pose(frame, 0x01u); }
    o->wheavy = 0u;
    o->t[0] = 0u;
}

/* Mega Man's B press with MM1 weapon w equipped (port id w + 11): MM2's fire
 * code hands it here.  _use_weapons 5:A71E and its energy gate. */
static void mm1_player_weapon_fire(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t w = m1_player_weapon(frame);
    const uint8_t *e = mm2_wpn_energy(frame, frame->za9_sub_weapon_slot);
    (void)nmi; (void)cbs;
    if (w == 0u || !(o->live || o->wlive)) { return; }
    if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }   /* a new B press */
    if (e == NULL || *e == 0u) { return; }
    m1_mirror_mega(frame);
    o->t[0] = 0u;
    o->wheavy = 0u;
    m1_use_weapon(frame, nmi, w);
    m1_weapon_poses(frame);
}

/* _init_enemies_special_blockset 5:A105, its stage part: Ice's and Elec's
 * appearing blocks go again, Fire's pillar blocks empty and (before the
 * boss corridor, by `screen`) its lava palette cycler takes slot $10;
 * Wily 1's pillar blocks empty too. */
static void m1_sblk_init(MM2FrameState *frame, uint8_t screen)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame), r;
    uint8_t cx, cy;
    if (stage == 6) {                  /* Wily 1's three pillar blocks */
        for (r = 0x1E; r <= 0x2A; r += 6) { m1_fire_block(frame, (uint8_t)r, -1); }
        return;
    }
    if (stage == 3) {                  /* the pillars' blocks empty; the cycler */
        for (r = 0x54; r >= 0; r -= 6) { m1_fire_block(frame, (uint8_t)r, -1); }
        if (screen < 0x0Fu) {
            o->ptr[0x10] = 0xFFu;  o->id[0x10] = 0x32u;
            o->flag[0x10] = M1F_INVISIBLE;
            m1_clean_speed(o, 0x10u);
            o->fst[0x10] = o->t[0x10] = 0u;
            o->y[0x10] = 0xE0u;
        }
        return;
    }
    if (stage != 1 && stage != 4) { return; }
    for (r = (stage == 1) ? 0x66 : 0x2A; r >= 0; r -= 6) {
        m1_sblk_set_type(frame, (uint8_t)r, 0x00u, &cx, &cy);
    }
}

/* Reset for a (re)start at the current checkpoint ($B0): clear every slot,
 * and set the object-set cursors from 5:93C3 as MM1's init_regular does. */
static void mm1_objects_reset(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame);
    uint8_t k;
    uint8_t  undo_n;
    uint16_t undo_off[sizeof o->sb_undo_off / sizeof o->sb_undo_off[0]];
    uint8_t  undo_val[sizeof o->sb_undo_val];
    m1_sb_restore(frame);                 /* the special blocks, as loaded */
    undo_n = o->sb_undo_n;                /* ... or kept, with their log */
    memcpy(undo_off, o->sb_undo_off, sizeof undo_off);
    memcpy(undo_val, o->sb_undo_val, sizeof undo_val);
    memset(o, 0, sizeof *o);
    o->sb_undo_n = undo_n;
    memcpy(o->sb_undo_off, undo_off, sizeof undo_off);
    memcpy(o->sb_undo_val, undo_val, sizeof undo_val);
    o->sablk = 0xFFu;
    for (k = 0u; k < MM1_OBJ_SLOTS; ++k) { o->y[k] = 0xF8u; }
    memset(o->registry, 0xFF, sizeof o->registry);
    if (stage < 0) {
        /* An MM2 stage: only Mega Man's MM1 weapons can run (M5). */
        o->wlive = (uint8_t)(s_mm1_prg != NULL);
        return;
    }
    o->left  = m1rd(5u, (uint16_t)(M1_B5_CKPT_ENEMY_IDX + (frame->zb0_room_index % 3u) * 12u + stage));
    o->right = (uint8_t)(o->left + 1u);
    /* init_regular.asm:118 starts every (re)start sweeping LEFT: that is what
     * spawns the objects already on the start screen, behind the left cursor.
     * The camera is only placed after this (LC4CD), so its first position is
     * recorded, not taken as a scroll. */
    o->scroll_dir = 0x01u;
    o->live = 1u;
    /* init_regular.asm:75, on Mega Man's respawn screen. */
    m1_sblk_init(frame, m1rd(7u, (uint16_t)(M1_B7_RESPAWN_SCREEN +
                                             (frame->zb0_room_index % 3u) * 12u + stage)));
}

/* Room change (MM2's L9220 object clear): MM1 clears its objects on a
 * section change too. */
static void mm1_objects_clear(MM2FrameState *frame)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t k;
    if (!o->live && !o->wlive) { return; }
    /* _init_enemies_special_blockset: every slot but Mega Man's (his MM1
     * weapon too; in an MM2 stage, as MM2 clears its own shots). */
    for (k = 1u; k < MM1_OBJ_SLOTS; ++k) { o->y[k] = 0xF8u; }
    memset(o->registry, 0xFF, sizeof o->registry);
    o->fshot_n = 0u;
    o->spec_index = o->st_size = 0u;  /* stage_loop.asm:188/296 */
    m1_sblk_init(frame, frame->z20_scroll_x_hi);
}

/* One frame, from the end of MM2's enemy dispatch (L925B): MM1's frame order
 * is contact, weapon hits, AIs, then spawning. */
static void mm1_objects_step_ex(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2GameFrameCallbacks *cbs, uint8_t frozen_world,
                                uint8_t short_frozen, uint8_t do_spawn)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame);
    uint8_t s;
    s_m1_nmi = nmi;
    s_m1_nmi_frame = nmi->znmi_frame;
    if (cbs != NULL) { s_m1_cbs = cbs; }
    if (o->intro_hold != 0u) { o->intro_hold--; }
    if (stage < 0) {
        /* An MM2 stage: Mega Man's MM1 weapon only (slots 2-15), while one
         * is equipped.  Never taken in a stock run ($A9 < 12). */
        if (!o->wlive || m1_player_weapon(frame) == 0u) { return; }
        if (o->stepped && o->last_step_frame == nmi->znmi_frame) { return; }
        o->stepped = 1u;
        o->last_step_frame = nmi->znmi_frame;
        m1_mirror_mega(frame);
        if (frozen_world) { return; }
        m1_run_weapons_trajectory(frame, nmi);
        m1_weapon_poses(frame);
        for (s = 2u; s < 0x10u; ++s) {
            if (o->y[s] != 0xF8u && o->ptr[s] != 0xFFu) { m1_run_nonenemy(frame, s); }
        }
        m1_export_foreign(frame);          /* for MM2's hit tests (LE5EC, LA59D) */
        return;
    }
    if (!o->live) { return; }
    if (!s_mm1_replaying && o->stepped && o->last_step_frame == nmi->znmi_frame) {
        return;                                                 /* once a frame */
    }
    o->stepped = 1u;
    o->last_step_frame = nmi->znmi_frame;

    /* zrandom: MM1 steps it every NMI (0-127); the port's own generator. */
    o->zrandom = (uint8_t)(((uint8_t)(o->zrandom * 5u + 0x3Bu + nmi->znmi_frame)) >> 1);
    if (s_mm1_rnd_override >= 0) { o->zrandom = (uint8_t)s_mm1_rnd_override; }

    /* Slot 0 is Mega Man. */
    if (!s_mm1_replaying) { m1_mirror_mega(frame); }
    else {
        o->screen[0] = frame->obj_x_page_0440[0];
        o->x[0]      = frame->obj_x_hi_0460[0];
        o->y[0]      = frame->obj_y_hi_04a0[0];
    }

    /* The sweep direction follows the camera. */
    {
        uint16_t now  = (uint16_t)((frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo);
        uint16_t last = (uint16_t)((o->last_cam_hi << 8) | o->last_cam_lo);
        if (o->cam_seen && now > last) { o->scroll_dir = 0x41u; }
        else if (o->cam_seen && now < last) { o->scroll_dir = 0x01u; }
        o->cam_seen = 1u;
        o->last_cam_hi = frame->z20_scroll_x_hi;
        o->last_cam_lo = frame->z1f_scroll_x_lo;
    }

    if (o->wm_seq != 0u) {                     /* the Wily Machine's death */
        if (!s_mm1_replaying) { m1_chr_stream(o); }
        if (m1_wm_seq_frame(frame)) { return; }
    }

    if (short_frozen) {
        /* _short_frozen (home/short_frozen.asm), run by Mega Man's teleport
         * object every frame of the landing, before the objects: every live
         * object's frozen timer goes up by one, so none moves or animates;
         * _unfrozen takes it back off after the draw.  Objects spawned later
         * in the frame animate. */
        for (s = 1u; s < MM1_OBJ_SLOTS; ++s) {
            if (o->y[s] != 0xF8u) { o->frozen[s]++; }
        }
    }
    if (!frozen_world) {
        if (!s_mm1_replaying) {                  /* replay: T and B events */
            o->shake = o->stomp;
            m1_chr_stream(o);
            if (o->stomp != 0u) {                /* MM1's NMI (7:D4F8) */
                o->stomp--;
                /* ... stuns Mega Man on the ground (not airborne, $09): the
                 * pose runs its 47 frames once, whatever the shake does. */
                if (o->stun == 0u && frame->z2c_stage_clear != 0x06u) { o->stun = 0x2Fu; }
            }
            if (o->stun != 0u) { o->stun--; }
            if (o->refight) { frame->obj_spawn_06c0[1] = o->hp[1]; }   /* the HP bar */
            m1_run_weapons_trajectory(frame, nmi);
            m1_weapon_poses(frame);
            m1_run_boss(frame, nmi);
        }
        if (m1_contact(frame, nmi, cbs)) { return; }
        if (s_mm1_hit_override >= 0) {             /* replay: MM1's own hits */
            if (s_mm1_boss_hit > 0) { m1_boss_hit(frame, nmi, m1_player_weapon(frame)); }
            for (s = 0x10u; s < MM1_OBJ_SLOTS; ++s) {
                if (s_mm1_hit_override & (1 << (s - 0x10u))) { o->flag[s] |= M1F_HIT; }
                else { o->flag[s] &= (uint8_t)~M1F_HIT; }
            }
        } else {
            m1_weapon_hits(frame, nmi);
        }
        if (o->wm_seq != 0u) { (void)m1_wm_seq_frame(frame); return; }   /* its first frame */
        m1_run_objects(frame);
    }
    if (do_spawn) { m1_find_enemies(frame, nmi, stage); }
}

static void mm1_objects_step(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs)
{
    mm1_objects_step_ex(frame, nmi, cbs, 0u, 0u, 1u);
}

/* A frame of MM1's stage loop with the world frozen -- Mega Man teleporting
 * in (stage_loop.asm:41-45 skips contact, weapons and AIs while his state is
 * can_collide_map): objects still spawn and animate, so the ones on the start
 * screen are already there when play begins.  Called from MM2's teleport-in
 * loop (LC7C9). */
static void mm1_objects_step_frozen(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm1_objects_step_ex(frame, nmi, NULL, 1u, 1u, 1u);
}

/* _draw_object 7:D16E for enemy-type slots, appended to MM2's OAM after
 * LCC77.  Advances each drawn object's animation (_object_frameset_timer) on
 * frames the objects stepped; unfreezes (_unfrozen 7:D46A) after. */
/* The Copy Robot drawn as MM2's Mega Man (M8): its MM1 pose (Mega Man's own
 * framesets and tiles, which the port does not load) as the MM2 player's
 * animation of the same pose, MM2's metasprites in palette 0 -- his colours,
 * as MM1's copy takes Mega Man's. */
static uint16_t m1_cr_draw(MM2FrameState *frame, uint16_t cur, uint8_t advance)
{
    Mm1ObjState *o = &frame->mm1obj;
    const uint8_t *anim;
    uint8_t type, shape, saved;
    uint16_t addr;
    if (s_m1_cbs == NULL || s_m1_cbs->bank0a_window == NULL) { return cur; }
    switch (o->ptr[1]) {
    case 0x01u: type = 0x01u; break;              /* stand, shooting  */
    case 0x6Eu: type = 0x03u; break;              /* stand, throwing  */
    case 0x06u: type = 0x08u; break;              /* running          */
    case 0x09u: type = 0x0Cu; break;              /* in the air       */
    case 0x6Fu: type = 0x0Fu; break;              /* in the air, throwing */
    case 0x12u: type = 0x18u; break;              /* hurt             */
    default:    type = 0x00u; break;              /* standing         */
    }
    if (type != o->cr_type) { o->cr_type = type;  o->cr_seq = 0u;  o->cr_ctr = 0u; }
    addr = (uint16_t)((k_anim_hi_lfa00[type] << 8) | k_anim_lo_lf900[type]);
    anim = &k_anim_data_fb00[addr - 0xFB00u];
    shape = anim[2u + o->cr_seq];
    if (advance && ++o->cr_ctr > anim[1]) {
        o->cr_ctr = 0u;
        if (++o->cr_seq > anim[0]) { o->cr_seq = 0u; }
    }
    if (shape == 0u) { return cur; }
    addr = (uint16_t)((lce69_rd(s_m1_cbs->bank0a_window, s_m1_cbs->bank0a_len, (uint16_t)(0x8200u + shape)) << 8) |
                      lce69_rd(s_m1_cbs->bank0a_window, s_m1_cbs->bank0a_len, (uint16_t)(0x8000u + shape)));
    frame->obj_x_hi_0460[1] = o->x[1];
    frame->obj_y_hi_04a0[1] = o->y[1];
    saved = frame->obj_flags_0420[1];
    frame->obj_flags_0420[1] = (uint8_t)(o->flag[1] & M1F_RIGHT);
    oam_cursor_set(frame, cur);
    (void)lce69_emit(frame, 1u, addr, 0u, s_m1_cbs->bank0a_window, s_m1_cbs->bank0a_len);
    frame->obj_flags_0420[1] = saved;
    return oam_cursor(frame);
}

/* _object_frameset_timer: one draw's step of slot s's frameset (at fs). */
static void m1_fst_step(Mm1ObjState *o, uint8_t s, uint16_t fs)
{
    uint8_t hdr = m1rd(6u, fs), delay = (uint8_t)(hdr & 0x0Fu), maxf = (uint8_t)(hdr & 0xF0u);
    if ((o->fst[s] & 0x0Fu) < delay) { o->fst[s]++; }
    else if ((o->fst[s] & 0xF0u) >= maxf) { o->fst[s] = 0u; }
    else { o->fst[s] = (uint8_t)((o->fst[s] & 0xF0u) + 0x10u); }
}

static void m1_advance_fst(Mm1ObjState *o, uint8_t s)
{
    uint16_t fs = (o->ptr[s] == 0xFFu)
        ? m1word(6u, (uint16_t)(M1_B6_FRAMESETS + o->id[s] * 2u))
        : m1word(6u, (uint16_t)(M1_B6_NE_FRAMESETS + (uint8_t)((o->t[s] >> 4) + o->ptr[s]) * 2u));
    m1_fst_step(o, s, fs);
}

static void m1_draw_pass(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t advance)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t n, i;
    uint16_t cur;
    cur = oam_cursor(frame);
    for (n = 0u; n < MM1_OBJ_SLOTS - 1u; ++n) {
        /* MM1 draws slots 0-31 up on odd frames, down on even ones; slot 0
         * is MM2's Mega Man, drawn by MM2. */
        uint8_t s = (nmi->znmi_frame & 1u) ? (uint8_t)(1u + n) : (uint8_t)(0x1Fu - n);
        uint16_t fs, sp, co;
        uint8_t spr, cnt, ci, xs, right;
        if (s_mm1_replaying) {
            /* Where MM1's pass stood: Mega Man and his buster shots (slots 0,
             * 2-4) are not in the replay, the OAM they took is.  A pass the
             * ROM abandoned (full OAM) before getting here ends here. */
            if (s == 1u && s_mm1_oam_at1 == -2) { oam_cursor_set(frame, 0u); return; }
            if (s == 1u && s_mm1_oam_at1 >= 0) { cur = (uint16_t)s_mm1_oam_at1; }
            if (s == 0x10u && (nmi->znmi_frame & 1u)) {
                if (s_mm1_oam_base == 0xFFu) { oam_cursor_set(frame, 0u); return; }
                if (m1_player_weapon(frame) == 0u) { cur = s_mm1_oam_base; }
            }
        }
        if (o->y[s] == 0xF8u) { continue; }
        if (o->ptr[s] == 0xFFu) {                         /* enemies */
            if (o->flag[s] & M1F_INVISIBLE) { continue; }
            fs  = m1word(6u, (uint16_t)(M1_B6_FRAMESETS + o->id[s] * 2u));
            spr = m1rd(6u, (uint16_t)(fs + 1u + (o->fst[s] >> 4)));
        } else {                                          /* the rest, 7:D184 */
            uint8_t k = (uint8_t)((o->t[s] >> 4) + o->ptr[s]);
            fs  = m1word(6u, (uint16_t)(M1_B6_NE_FRAMESETS + k * 2u));
            spr = m1rd(6u, (uint16_t)(fs + 1u + (o->fst[s] >> 4)));
            if (s == 1u && o->binv != 0u) {               /* the boss blinks */
                uint8_t a = o->binv;
                if (advance) { o->binv--; }
                if (a & 0x02u) { spr = (m1_stage(frame) == 5) ? 0x75u : 0x1Au; }
            }
            if (advance && o->frozen[s] == 0u && o->t[s] != 0u) {
                if ((o->t[s] & 0x0Fu) == 1u) { o->t[s] = 0u; } else { o->t[s]--; }
            }
        }
        if (advance && o->frozen[s] == 0u && !o->intro_hold) { m1_fst_step(o, s, fs); }
        /* (A replay draws it MM1's way: its sprites are not in VRAM, but its
         * OAM count is what MM1's 63-sprite cut-off depends on.) */
        if (s == 1u && o->bcur == 7u && !s_mm1_replaying) {  /* the Copy Robot: MM2's frames */
            if (spr != 0x1Au) { cur = m1_cr_draw(frame, cur, advance); }
            continue;
        }
        if (o->ptr[s] == 0xFFu) {
            sp = m1word(6u, (uint16_t)(((spr & 0x80u) ? M1_B6_SPRITES_MSB : M1_B6_SPRITES_LSB) +
                                       (uint16_t)((spr & 0x7Fu) * 2u)));
        } else {
            sp = m1word(6u, (uint16_t)(M1_B6_NE_SPRITES + spr * 2u));
        }
        cnt = m1rd(6u, sp);
        ci  = m1rd(6u, (uint16_t)(sp + 1u));
        co  = m1word(6u, (uint16_t)(M1_B6_COORD_PTRS + ci * 2u));
        xs  = (uint8_t)(o->x[s] - frame->z1f_scroll_x_lo);
        right = (uint8_t)(o->flag[s] & M1F_RIGHT);
        for (i = 0u; i < cnt; ++i) {
            uint8_t tile = m1rd(6u, (uint16_t)(sp + 2u + i * 2u));
            uint8_t attr = (uint8_t)(m1rd(6u, (uint16_t)(sp + 3u + i * 2u)) ^ right);
            uint8_t c    = m1rd(6u, (uint16_t)(co + i));
            uint8_t oy   = m1rd(6u, (uint16_t)(M1_B6_OAM_Y + c));
            uint8_t ox   = m1rd(6u, (uint16_t)((right ? M1_B6_OAM_XRIGHT : M1_B6_OAM_XLEFT) + c));
            uint16_t ys  = (uint16_t)(oy + o->y[s]);
            uint16_t xsum = (uint16_t)(ox + xs);
            uint8_t mt   = (s >= 2u && s < 0x10u) ? mm1_spr_remap_weapon(tile, o->boss_room)
                         : o->boss_room ? mm1_spr_remap_boss_st(o->bcur, tile) : mm1_spr_remap(tile);
            /* A negative offset must carry, a positive one must not. */
            if ((oy & 0x80u) ? (ys < 0x100u) : (ys >= 0x100u)) { continue; }
            if ((ox & 0x80u) ? (xsum < 0x100u) : (xsum >= 0x100u)) { continue; }
            /* A tile the port has no copy of (Mega Man's hurt spark, $74-$76,
             * outside the boss room) is not drawn, but takes its OAM slot as
             * in MM1: the 63-sprite cut-off falls where MM1's does. */
            oam_store(frame, cur,               (mt == 0u) ? 0xF8u : (uint8_t)ys);
            oam_store(frame, (uint16_t)(cur + 1u), mt);
            oam_store(frame, (uint16_t)(cur + 2u), (uint8_t)(attr & 0xE3u));
            oam_store(frame, (uint16_t)(cur + 3u), (uint8_t)xsum);
            cur = (uint16_t)(cur + 4u);
            if (cur >= 0xFCu) {
                /* OAM full: MM1 stops at 63 sprites and abandons the whole
                 * draw pass (@max pops _draw_object's return), so no later
                 * object is drawn or animated this frame either. */
                oam_cursor_set(frame, 0u);
                return;
            }
        }
    }
    oam_cursor_set(frame, (uint16_t)(cur >= 256u ? 0u : cur));
}

/* _unfrozen 7:D46A */
static void m1_unfrozen(Mm1ObjState *o)
{
    uint8_t n;
    for (n = 1u; n < MM1_OBJ_SLOTS; ++n) { if (o->frozen[n] != 0u) { o->frozen[n]--; } }
}

static void mm1_objects_draw(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t advance = o->stepped;
    if (m1_stage(frame) < 0) {
        /* An MM2 stage: Mega Man's MM1 weapon only, while equipped. */
        if (!o->wlive || m1_player_weapon(frame) == 0u) { return; }
    } else if (!o->live) {
        return;
    }
    o->stepped = 0u;
    m1_draw_pass(frame, nmi, advance);
    m1_unfrozen(o);
}

/* ── Test entry points (tools/mm1_obj_replay.c) ─────────────────────────────
 * Replay MM1's own world -- camera, Mega Man, zrandom, frame counter, as the
 * ROM logged them -- through this runtime, so its output can be held to the
 * ROM's frame by frame with nothing of MM2's player or lag in between. */
void mm1_objects_replay_reset(MM2FrameState *frame) { mm1_objects_reset(frame); }

/* The object-set cursor a patched start (tools/probe_mm1_stage.lua
 * M1_START_SEG) gives MM1: left = the last record before (page, 0). */
void mm1_objects_replay_start_page(MM2FrameState *frame, uint8_t page)
{
    Mm1ObjState *o = &frame->mm1obj;
    int stage = m1_stage(frame);
    uint8_t i = 0u;
    if (stage < 0) { return; }
    while (m1rd(6u, m1_record(stage, i)) < page) { i++; }
    o->left  = (i == 0u) ? 0xFFu : (uint8_t)(i - 1u);
    o->right = (uint8_t)(o->left + 1u);
    o->y[0x10] = 0xF8u;                  /* the patched respawn screen's init */
    m1_sblk_init(frame, page);
}

/* Mega Man as the ROM logged him for a P or T event (his flag, pose pointer
 * and held pad), with the position the tool set in the frame. */
static void m1_replay_mega(MM2FrameState *frame, uint8_t mflag, uint8_t mptr, uint8_t pad)
{
    Mm1ObjState *o = &frame->mm1obj;
    o->screen[0] = frame->obj_x_page_0440[0];
    o->x[0]      = frame->obj_x_hi_0460[0];
    o->y[0]      = frame->obj_y_hi_04a0[0];
    o->flag[0]   = mflag;
    o->ptr[0]    = mptr;
    o->wpad      = pad;
}

void mm1_objects_replay_use(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t mflag,
                            uint8_t mptr, uint8_t pad, uint8_t energy)
{
    uint8_t *e = mm2_wpn_energy(frame, frame->za9_sub_weapon_slot);
    if (m1_player_weapon(frame) == 0u) { return; }
    m1_replay_mega(frame, mflag, mptr, pad);
    if (e != NULL) { *e = energy; }
    m1_use_weapon(frame, nmi, m1_player_weapon(frame));
}

void mm1_objects_replay_trajectory(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t mflag,
                                   uint8_t mptr, uint8_t pad)
{
    m1_replay_mega(frame, mflag, mptr, pad);
    m1_run_weapons_trajectory(frame, nmi);
}

void mm1_objects_replay_hints(int boss_hit, int oam_at1)
{
    s_mm1_boss_hit = boss_hit;
    s_mm1_oam_at1  = oam_at1;
}

void mm1_objects_replay_boss(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t zrandom, uint8_t mega_ptr, uint8_t pad, uint8_t press, uint8_t stomp,
                             uint8_t rom_bp, uint8_t rom_timer)
{
    Mm1ObjState *o = &frame->mm1obj;
    s_mm1_replaying = 1;
    o->zrandom = zrandom;
    o->ptr[0]  = mega_ptr;
    o->wpad    = pad;
    o->wpress  = press;
    s_m1_nmi_frame = nmi->znmi_frame;
    o->stomp   = stomp;
    o->screen[0] = frame->obj_x_page_0440[0];
    o->x[0]      = frame->obj_x_hi_0460[0];
    o->y[0]      = frame->obj_y_hi_04a0[0];
    if (rom_bp == 2u && !o->refight) {        /* the door wait, then the spawn */
        if (rom_timer == 0u) { mm1_boss_start(frame); }
    } else {
        m1_run_boss(frame, nmi);
    }
    s_mm1_replaying = 0;
}

/* The Wily Machine's _boss_death runs from its weapon collision, before
 * _run_objects: the ROM's frame shows no R, only _clear_timer's first S.
 * The hit, by the buster (as the ROM's) or the port's own MM1 weapon. */
void mm1_objects_replay_kill(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t zrandom,
                             int buster)
{
    Mm1ObjState *o = &frame->mm1obj;
    if (!o->live || !o->boss_room || o->wm_seq != 0u || o->bcur < 9u) { return; }
    s_mm1_replaying = 1;
    s_m1_nmi = nmi;
    s_m1_nmi_frame = nmi->znmi_frame;
    o->zrandom = zrandom;
    if (buster) { m1_boss_hit(frame, nmi, m1_player_weapon(frame)); }
    else { m1_weapon_hits(frame, nmi); }
    if (o->wm_seq != 0u) { (void)m1_wm_seq_frame(frame); }
    s_mm1_replaying = 0;
}

/* A frame of that sequence, at the frame's first event; 1 if it took the
 * frame (the ROM's S and R events are its own then). */
int mm1_objects_replay_seq(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t zrandom)
{
    Mm1ObjState *o = &frame->mm1obj;
    int r;
    if (!o->live || o->wm_seq == 0u) { return 0; }
    s_mm1_replaying = 1;
    s_m1_nmi = nmi;
    s_m1_nmi_frame = nmi->znmi_frame;
    o->zrandom = zrandom;
    s_mm1_rnd_override = zrandom;
    r = m1_wm_seq_frame(frame);
    s_mm1_rnd_override = -1;
    s_mm1_replaying = 0;
    return r;
}

void mm1_objects_replay_event(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              char kind, uint8_t zrandom, int hit_mask)
{
    s_mm1_oam_base = (kind == 'D' && hit_mask >= 0) ? (uint8_t)hit_mask : 0u;
    s_mm1_rnd_override = zrandom;
    s_mm1_hit_override = hit_mask;
    s_mm1_replaying = 1;
    switch (kind) {
    case 'S': mm1_objects_step_ex(frame, nmi, NULL, 1u, 1u, 0u); break;   /* _short_frozen */
    case 'R': mm1_objects_step_ex(frame, nmi, NULL, 0u, 0u, 0u); break;   /* _run_objects  */
    case 'C': mm1_objects_clear(frame); break;          /* _init_enemies_special_blockset */
    case 'F': mm1_objects_step_ex(frame, nmi, NULL, 1u, 0u, 1u); break;   /* _find_enemies */
    case 'D':                                                           /* _sprites      */
        /* MM1 rebuilds OAM each pass; the replay passes where the ROM's
         * index stood when it reached the enemies (score bar, Mega Man and
         * his shots come first on odd frames). */
        frame->z06_oam_idx = s_mm1_oam_base;
        m1_draw_pass(frame, nmi, 1u);
        break;
    case 'U': m1_unfrozen(&frame->mm1obj); break;                          /* _unfrozen     */
    default: break;
    }
    s_mm1_replaying = 0;
    s_mm1_rnd_override = -1;
    s_mm1_hit_override = -1;
    s_mm1_boss_hit = -1;
    s_mm1_oam_at1 = -1;
}
