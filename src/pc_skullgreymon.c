/* SkullGreymon (CHARACTER_SKULLGREYMON, mod): BlackWarGreymon's class with its own special move 1, Dark Shot.
 *
 * The missile is DW3's EffectModel 107 (skullgreymon_missile_data.h / skullgreymon_missile_anim.h): ticks 0..39
 * play DW3's motion as it is (out of the back, up and over), ticks 40..59 the body homes in on the opponent, and
 * it explodes on touching the opponent or at tick 60, whichever comes first. */

#include "common.h"
#include "battle/game_classes.h"
#include "engine/gfx/camera.h"
#include "engine/gfx/prim_buffer.h"
#include "engine/gfx/tmd.h"
#include "engine/sound/sound_control.h"
#include "engine/task/entity.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "skullgreymon_missile_data.h"
#include "skullgreymon_missile_anim.h"

struct BlackWarGreymon *BlackWarGreymon_init(struct BlackWarGreymon *this);

#define SKULL_FIGHTER_SIZE 0x4C8
#define MISSILE_NODE 21           /* the dorsal missile of the skeleton */
#define MISSILE_ANIM_TICKS 40     /* DW3's motion as it is */
#define MISSILE_LIFE 60           /* then 20 ticks homing in */
#define MISSILE_HIT_FROM 20       /* the sphere joins the side's list */
#define MISSILE_RADIUS 0xA0
#define MISSILE_BODY 2
#define MISSILE_PLUME 3
#define MISSILE_CHASE_SPEED 44.0f
#define MISSILE_CHASE_MAX_SPEED 72.0f

/* the explosion's damage: 0x1800, special move 1, combo, chip (as WarGreymon's special move 1) */
#define MISSILE_EXPLOSION_DAMAGE (0x1800 | HIT_MOVE(MOVE_SPECIAL1) | HIT_FLAG_COMBO | HIT_FLAG_CHIP)
#define MISSILE_EXPLOSION_RADIUS 0x400

typedef struct SkullMissile {
    /* 0x00 */ UnkPartsEntity38 parts;
    Fighter *owner;
    u32 ownerHandle;
    s32 facing;
    s32 tick;    /* the next tick to run */
    s32 shown;   /* the tick the pose is of, -1 before the first */
    s32 linked;  /* the sphere is in the side's list */
    s32 lower;   /* side 1: textures 256 lines down */
    float origin[3];
    float pos[3];      /* the body, in the world */
    float vel[3];      /* homing */
    float body[3][3];  /* the body's rotation and scale, in the world */
    float theta;       /* homing: the body's pitch, DW3 units of 4096 a turn */
} SkullMissile;

static void SkullMissile_tick(SkullMissile *this);
static void SkullMissile_draw(SkullMissile *this, s32 cameraArg);
static void SkullMissile_destroy(SkullMissile *this, s32 flags);
static void SkullMissile_hit(SkullMissile *this, CollisionSphere *sum);

static const VtableEntry SKULL_MISSILE_HIT_VTABLE[] VTABLE_ALIGN = {
    VTABLE_START(-0x18),
    VTABLE_ENTRY(-0x18, SkullMissile_hit),
    VTABLE_ENTRY(-0x18, SkullMissile_destroy),
    VTABLE_END,
};

static const EntityVtableData SKULL_MISSILE_VTABLE VTABLE_ALIGN = {
    {
        VTABLE_START(0),
        VTABLE_ENTRY(0, SkullMissile_tick),
        VTABLE_ENTRY(0, SkullMissile_draw),
        VTABLE_ENTRY(0, SkullMissile_destroy),
    },
    VTABLE_END,
};

static const CVECTOR SKULL_MISSILE_EXPLOSION_COLOR = { 0x9C, 0x1F, 0x3F, 0 };

/* ------------------------------------------------------------------------------------------------------------ */
/* The TMD: two writable copies, the second with its textures in the lower half of VRAM (side 1).              */

static TmdHeader *s_missileTmd[2];

static TmdHeader *missileTmd(s32 lower) {
    if (s_missileTmd[lower] == NULL) {
        TmdHeader *tmd = (TmdHeader *)malloc(SKULLGREYMON_MISSILE_TMD_SIZE);
        if (tmd == NULL) {
            return NULL;
        }
        memcpy(tmd, SKULLGREYMON_MISSILE_TMD_RAW, SKULLGREYMON_MISSILE_TMD_SIZE);
        if (lower) {
            tmdHeaderMoveTexturesDown(tmd);
        } else {
            tmdHeaderRelocate(tmd);
        }
        s_missileTmd[lower] = tmd;
    }
    return s_missileTmd[lower];
}

/* ------------------------------------------------------------------------------------------------------------ */
/* Math. DW3's effect space has -z ahead and y down; the world has the facing along x and y down too:           */
/* world = M * effect, M = [[0, 0, -f], [0, 1, 0], [f, 0, 0]], a turn about y.                                  */

#define TURN_TO_RAD (6.28318530718f / 4096.0f)

static void mat3Mul(float out[3][3], float a[3][3], float b[3][3]) {
    float r[3][3];
    s32 i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
    memcpy(out, r, sizeof(r));
}

static void effectToWorld(float m[3][3], s32 facing) {
    float f = (float)facing;

    m[0][0] = 0; m[0][1] = 0; m[0][2] = -f;
    m[1][0] = 0; m[1][1] = 1; m[1][2] = 0;
    m[2][0] = f; m[2][1] = 0; m[2][2] = 0;
}

/* RotMatrixZYX (Rz * Ry * Rx), then the columns scaled: as DW3's FIGHTSTG_poseBone */
static void keyMatrix(float out[3][3], const short rot[3], const short scale[3]) {
    float ax = rot[0] * TURN_TO_RAD, ay = rot[1] * TURN_TO_RAD, az = rot[2] * TURN_TO_RAD;
    float cx = cosf(ax), sx = sinf(ax), cy = cosf(ay), sy = sinf(ay), cz = cosf(az), sz = sinf(az);
    float rx[3][3] = { { 1, 0, 0 }, { 0, cx, -sx }, { 0, sx, cx } };
    float ry[3][3] = { { cy, 0, sy }, { 0, 1, 0 }, { -sy, 0, cy } };
    float rz[3][3] = { { cz, -sz, 0 }, { sz, cz, 0 }, { 0, 0, 1 } };
    s32 i, j;

    mat3Mul(out, rz, ry);
    mat3Mul(out, out, rx);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            out[i][j] *= scale[j] / 4096.0f;
        }
    }
}

static void mat3Apply(float out[3], float m[3][3], const float v[3]) {
    float r[3];
    s32 i;

    for (i = 0; i < 3; i++) {
        r[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
    }
    memcpy(out, r, sizeof(r));
}

static s16 toFixed(float v) {
    s32 x = (s32)lrintf(v * 4096.0f);

    if (x > 0x7FFF) {
        x = 0x7FFF;
    } else if (x < -0x8000) {
        x = -0x8000;
    }
    return (s16)x;
}

static void toMatrix(MATRIX *out, float m[3][3], const float t[3]) {
    s32 i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            out->m[i][j] = toFixed(m[i][j]);
        }
        out->t[i] = (s32)lrintf(t[i]);
    }
}

/* The body's world position and matrix at animation tick t (DW3 frame t + 1). */
static void animBody(SkullMissile *this, s32 t, float pos[3], float m[3][3]) {
    const SkullMissileKey *key = &SKULLGREYMON_MISSILE_ANIM[t][MISSILE_BODY];
    float e2w[3][3];
    float local[3][3];
    float p[3];

    effectToWorld(e2w, this->facing);
    p[0] = key->pos[0];
    p[1] = key->pos[1];
    p[2] = key->pos[2];
    mat3Apply(pos, e2w, p);
    pos[0] += this->origin[0];
    pos[1] += this->origin[1];
    pos[2] += this->origin[2];
    keyMatrix(local, key->rot, key->scale);
    mat3Mul(m, e2w, local);
}

static float wrapTurn(float a) {
    while (a > 2048.0f) {
        a -= 4096.0f;
    }
    while (a < -2048.0f) {
        a += 4096.0f;
    }
    return a;
}

/* the body's matrix while homing: DW3's pitch about the effect's x, the nose (local -y) along the flight */
static void chaseBodyMatrix(SkullMissile *this) {
    const SkullMissileKey *key = &SKULLGREYMON_MISSILE_ANIM[MISSILE_ANIM_TICKS - 1][MISSILE_BODY];
    short rot[3];
    float e2w[3][3];
    float local[3][3];

    rot[0] = (short)lrintf(this->theta);
    rot[1] = 0;
    rot[2] = 0;
    keyMatrix(local, rot, key->scale);
    effectToWorld(e2w, this->facing);
    mat3Mul(this->body, e2w, local);
}

/* ------------------------------------------------------------------------------------------------------------ */
/* The missile entity                                                                                         */

static void SkullMissile_unlink(SkullMissile *this) {
    ListNode *node = &this->parts.part.link;

    node->next->prev = node->prev;
    node->prev->next = node->next;
    node->next = node;
    node->prev = node;
}

static SkullMissile *SkullMissile_init(SkullMissile *this, Fighter *owner) {
    static const Vec3 zero = { 0, 0, 0 };
    VECTOR offset = { 0, 0, 0, 0 };
    VECTOR start;
    Vec3 kb;

    entityInit(&this->parts.entity, ENTITY_KIND_FIGHTER_OBJECT);
    kb.vx = 0;
    kb.vy = 0;
    kb.vz = 0;
    Hit_init(&this->parts.base, owner, MISSILE_EXPLOSION_DAMAGE, &kb, 2);
    this->parts.base.vtable = SKULL_MISSILE_HIT_VTABLE;
    this->parts.entity.vtable = &SKULL_MISSILE_VTABLE.entries;
    CollisionSphere_init(&this->parts.part, (Vec3 *)&zero, MISSILE_RADIUS, &this->parts.base);
    this->parts.part.entity = &this->parts.entity;

    this->owner = owner;
    this->ownerHandle = entityGetHandle(&owner->entity);
    this->facing = Fighter_getFacing(owner);
    this->tick = 0;
    this->shown = -1;
    this->linked = 0;
    this->lower = Fighter_getVramY(owner) != 0;
    Fighter_getNodePosition(owner, &start, MISSILE_NODE, &offset);
    this->origin[0] = (float)start.vx;
    this->origin[1] = (float)start.vy;
    this->origin[2] = (float)start.vz;
    animBody(this, 0, this->pos, this->body);
    memset(this->vel, 0, sizeof(this->vel));
    this->theta = 0;
    missileTmd(this->lower);
    return this;
}

static void SkullMissile_explode(SkullMissile *this) {
    Entity *child;
    Vec3 pos;

    pos.vx = (s32)this->pos[0];
    pos.vy = (s32)this->pos[1];
    pos.vz = (s32)this->pos[2];
    if (this->linked) {
        SkullMissile_unlink(this);
        this->linked = 0;
    }
    child = allocEntityMemory(0xE0);
    if (child != NULL) {
        WarGreymonSpecial3Explosion_init(entityOperatorNewAt(0xE0, child), (s32)this->owner, &pos,
                                         MISSILE_EXPLOSION_DAMAGE, MISSILE_EXPLOSION_RADIUS,
                                         &SKULL_MISSILE_EXPLOSION_COLOR);
    }
    entityAddSibling(&this->parts.entity, child);
    child = allocEntityMemory(0x3C);
    if (child != NULL) {
        ParticleBurst_init(entityOperatorNewAt(0x3C, child), 3, &pos, 0xC0, 0xC0, 0x30, 0x808080);
    }
    entityAddSibling(&this->parts.entity, child);
    soundControlPlaySound(&SOUND_CONTROL, 0x11C, 0);
}

static void SkullMissile_chase(SkullMissile *this, Fighter *owner) {
    Fighter *target = Fighter_getOpponent(owner);
    float speed, want[3], d[3], len, aim;
    s32 i;

    speed = sqrtf(this->vel[0] * this->vel[0] + this->vel[1] * this->vel[1] + this->vel[2] * this->vel[2]);
    if (speed < MISSILE_CHASE_SPEED) {
        speed = MISSILE_CHASE_SPEED;
    }
    speed += 2.0f;
    if (speed > MISSILE_CHASE_MAX_SPEED) {
        speed = MISSILE_CHASE_MAX_SPEED;
    }
    if (target != NULL) {
        Vec3 tp;

        Fighter_getPosition(target, &tp);
        d[0] = tp.vx - this->pos[0];
        d[1] = tp.vy - Fighter_getParams(target)->height / 2 - this->pos[1];
        d[2] = tp.vz - this->pos[2];
        len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 1.0f) {
            for (i = 0; i < 3; i++) {
                want[i] = d[i] / len * speed;
                this->vel[i] += (want[i] - this->vel[i]) * 0.25f;
            }
        }
    }
    for (i = 0; i < 3; i++) {
        this->pos[i] += this->vel[i];
    }
    /* the pitch that puts the nose along the flight: theta = atan2(f * dx, -dy) */
    if (this->vel[0] != 0.0f || this->vel[1] != 0.0f) {
        aim = atan2f(this->facing * this->vel[0], -this->vel[1]) / TURN_TO_RAD;
        this->theta += wrapTurn(aim - this->theta) * 0.35f;
    }
    chaseBodyMatrix(this);
}

static void SkullMissile_tick(SkullMissile *this) {
    Fighter *owner = (Fighter *)getEntityByHandle(this->ownerHandle);
    s32 t = this->tick;

    if (owner == NULL) {
        entityDelete(&this->parts.entity);
        return;
    }
    this->owner = owner;
    if (t < MISSILE_ANIM_TICKS) {
        animBody(this, t, this->pos, this->body);
    } else {
        if (t == MISSILE_ANIM_TICKS) {
            /* carry on with the motion's last velocity and pitch */
            float prev[3], m[3][3];
            s32 i;

            animBody(this, t - 2, prev, m);
            for (i = 0; i < 3; i++) {
                this->vel[i] = this->pos[i] - prev[i];
            }
            this->theta = wrapTurn(SKULLGREYMON_MISSILE_ANIM[t - 1][MISSILE_BODY].rot[0]);
        }
        SkullMissile_chase(this, owner);
    }
    this->shown = t;
    this->parts.part.position.vx = (s32)this->pos[0];
    this->parts.part.position.vy = (s32)this->pos[1];
    this->parts.part.position.vz = (s32)this->pos[2];
    this->parts.part.radius = MISSILE_RADIUS;
    if (t == MISSILE_HIT_FROM && !this->linked) {
        Fight *fight = Fighter_getScene(owner);

        if (Fighter_getSide(owner) == 0) {
            Fight_addSide0Shape(fight, &this->parts.part.link);
        } else {
            Fight_addSide1Shape(fight, &this->parts.part.link);
        }
        this->linked = 1;
    }
    this->tick = t + 1;
    if (this->tick >= MISSILE_LIFE) {
        SkullMissile_explode(this);
        entityDelete(&this->parts.entity);
    }
}

/* On touching the opponent: explodes there (the explosion deals the damage). */
static void SkullMissile_hit(SkullMissile *this, CollisionSphere *sum) {
    if (getHitFighter(sum) != NULL && getEntityByHandle(this->ownerHandle) != NULL) {
        SkullMissile_explode(this);
        entityDelete(&this->parts.entity);
    }
}

static void SkullMissile_draw(SkullMissile *this, s32 cameraArg) {
    Camera *camera = (Camera *)cameraArg;
    TmdHeader *tmd = missileTmd(this->lower);
    const SkullMissileKey *keys;
    float e2w[3][3];
    float worlds[SKULLGREYMON_MISSILE_BONES][3][3];
    float wpos[SKULLGREYMON_MISSILE_BONES][3];
    s32 b;
    s32 t = this->shown;

    if (tmd == NULL || t < 0 || isPrimBufferNearlyFull()) {
        return;
    }
    if (t >= SKULLGREYMON_MISSILE_FRAMES) {
        t = SKULLGREYMON_MISSILE_FRAMES - 1;
    }
    keys = SKULLGREYMON_MISSILE_ANIM[t];
    effectToWorld(e2w, this->facing);
    for (b = 0; b < SKULLGREYMON_MISSILE_BONES; b++) {
        const SkullMissileKey *key = &keys[b];
        s32 parent = SKULLGREYMON_MISSILE_PARENTS[b];
        float local[3][3];
        float p[3];
        MATRIX world;
        TmdObject *obj;

        if (b == MISSILE_BODY) {
            memcpy(worlds[b], this->body, sizeof(worlds[b]));
            memcpy(wpos[b], this->pos, sizeof(wpos[b]));
        } else {
            keyMatrix(local, key->rot, key->scale);
            p[0] = key->pos[0];
            p[1] = key->pos[1];
            p[2] = key->pos[2];
            if (parent < 0) {
                mat3Mul(worlds[b], e2w, local);
                mat3Apply(wpos[b], e2w, p);
                wpos[b][0] += this->origin[0];
                wpos[b][1] += this->origin[1];
                wpos[b][2] += this->origin[2];
            } else {
                mat3Mul(worlds[b], worlds[parent], local);
                mat3Apply(wpos[b], worlds[parent], p);
                wpos[b][0] += wpos[parent][0];
                wpos[b][1] += wpos[parent][1];
                wpos[b][2] += wpos[parent][2];
            }
        }
        if (key->scale[0] == 0 && key->scale[1] == 0 && key->scale[2] == 0) {
            continue;
        }
        obj = tmdHeaderGetObject(tmd, b);
        if (obj == NULL) {
            continue;
        }
        toMatrix(&world, worlds[b], wpos[b]);
        setModelMatrixAndLights(&world);
        PRIM_BUFFER_FREE = tmdObjectDraw(obj, &camera->gsot, PRIM_BUFFER_FREE, camera->zShift);
    }
}

static void SkullMissile_destroy(SkullMissile *this, s32 flags) {
    this->parts.base.vtable = SKULL_MISSILE_HIT_VTABLE;
    this->parts.entity.vtable = &SKULL_MISSILE_VTABLE.entries;
    this->parts.part.vtable = COLLISION_SHAPE_VTABLE;
    SkullMissile_unlink(this);
    this->parts.base.vtable = COLLISION_OWNER_VTABLE;
    entityDestroy(&this->parts.entity, 0);
    if (flags & DESTROY_FREE) {
        entityOperatorDelete(this);
    }
}

static void SkullGreymon_spawnMissile(Fighter *this) {
    Entity *child = allocEntityMemory(sizeof(SkullMissile));

    if (child != NULL) {
        SkullMissile_init(entityOperatorNewAt(sizeof(SkullMissile), child), this);
    }
    Fighter_addEntity(this, child);
}

/* ------------------------------------------------------------------------------------------------------------ */
/* The fighter                                                                                                */

#define SKULL_SPECIAL1_LAUNCH 20
#define SKULL_AIR_SPECIAL1_LAUNCH 14
#define SKULL_SPECIAL1_COOLDOWN 30

/* Special move 1, Dark Shot: the voice at frame 0, the missile out of the back at frame 20. */
static void SkullGreymon_special1(Fighter *this, s32 frame) {
    Fighter_special1(this, frame);
    switch (frame) {
    case 0:
        Fighter_playVoice(this, 0x11F);
        this->rotation.vy = this->targetRotation.vy;
        break;
    case SKULL_SPECIAL1_LAUNCH:
        Fighter_playSound(this, 0x119);
        SkullGreymon_spawnMissile(this);
        break;
    }
    if (Fighter_isActionClipDone(this)) {
        Fighter_setSpecial1Cooldown(this, SKULL_SPECIAL1_COOLDOWN);
    }
}

/* In the air: the missile at frame 14; until then it brakes as Agumon's does. */
static void SkullGreymon_airSpecial1(Fighter *this, s32 frame) {
    Fighter_airSpecial1(this, frame);
    Fighter_lockSteering(this);
    switch (frame) {
    case 0:
        Fighter_playVoice(this, 0x11F);
        break;
    case SKULL_AIR_SPECIAL1_LAUNCH:
        Fighter_playSound(this, 0x119);
        SkullGreymon_spawnMissile(this);
        break;
    }
    if (frame <= SKULL_AIR_SPECIAL1_LAUNCH) {
        this->force.vx -= this->velocity.vx >> 4;
        if (this->velocity.vy > 0) {
            this->force.vy -= this->velocity.vy;
        }
    }
    if (Fighter_isActionClipDone(this)) {
        Fighter_setSpecial1Cooldown(this, SKULL_SPECIAL1_COOLDOWN);
    }
}

static WarGreymonVtableData s_skullVtable;
static s32 s_skullVtableReady;

/* BlackWarGreymon with the special move 1 slots of its own: a copy of its virtual table. */
Fighter *SkullGreymon_init(void *memory) {
    Fighter *this = (Fighter *)BlackWarGreymon_init((struct BlackWarGreymon *)memory);

    if (!s_skullVtableReady) {
        memcpy(&s_skullVtable, this->entity.vtable, sizeof(s_skullVtable));
        s_skullVtable.entries.base.special1.func = (void (*)())SkullGreymon_special1;
        s_skullVtable.entries.base.special1.delta = 0;
        s_skullVtable.entries.base.airSpecial1.func = (void (*)())SkullGreymon_airSpecial1;
        s_skullVtable.entries.base.airSpecial1.delta = 0;
        s_skullVtableReady = 1;
    }
    this->entity.vtable = &s_skullVtable.entries.base.entity;
    return this;
}
