#include <c64.h>
#include <peekpoke.h>
#include <joystick.h>
#include <string.h>

#define SCREEN_RAM ((unsigned char*)0x0400)
#define COLOR_RAM  ((unsigned char*)0xD800)
#define SOLID_TILE 160
#define EMPTY_TILE 32

// 8.8 Fixed-Point Physics Constants
#define GRAVITY       36
#define JUMP_VEL     -1024
#define MAX_FALL      1152
#define RUN_ACCEL     64
#define MAX_RUN       768

// Jazz Hitbox Offsets
#define HB_LEFT   4
#define HB_RIGHT  19
#define HB_TOP    2
#define HB_BOTTOM 20

// Entities & Level Size
#define MAX_BULLETS  3
#define BULLET_SPEED 6
#define MAX_ENEMIES  3
#define MAP_WIDTH    96
#define MAP_HEIGHT   25

typedef struct {
    unsigned char active;
    int x;
    unsigned char y;
    signed char vx;
} Bullet;

typedef struct {
    unsigned char active;
    int x;
    unsigned char y;
    signed char vx;
} Enemy;

// --- PLAYER & CAMERA STATE (unsigned int prevents Y > 127 overflow) ---
unsigned int px = 60 << 8;
unsigned int py = 140 << 8;
int vx = 0;
int vy = 0;
unsigned char on_ground = 0;
signed char facing = 1;
unsigned char anim_timer = 0;
unsigned char anim_step = 0;

// Scrolling State
unsigned char fine_x = 7;
unsigned char map_col = 40;

// Blaster, Enemies & SID State
Bullet bullets[MAX_BULLETS];
Enemy enemies[MAX_ENEMIES];
unsigned char fire_held = 0;
unsigned char sfx_timer = 0;
unsigned char sfx_type = 0; // 1 = laser, 2 = explosion
unsigned int sfx_freq = 0;

// --- SPRITE GRAPHICS (63 bytes each) ---
// Multicolor bit pairs: 00=Trans, 01=Red (Shared0), 10=SpriteColor, 11=Purple (Shared1)

const unsigned char jazz_idle_r[63] = {
    0x00,0xA0,0x0A, 0x00,0xA8,0x2A, 0x00,0x6A,0xA8,
    0x01,0x55,0x54, 0x02,0xAA,0xA8, 0x02,0x8A,0x28,
    0x02,0xAA,0xA8, 0x01,0x55,0x50, 0x00,0xAA,0x80,
    0x02,0xAA,0xA0, 0x0B,0xEA,0xA8, 0x0F,0xFA,0xA8,
    0x0F,0xFA,0xA0, 0x02,0xAA,0x80, 0x02,0xAA,0x80,
    0x02,0x82,0x80, 0x0A,0x00,0xA0, 0x0A,0x00,0xA0,
    0x15,0x01,0x54, 0x15,0x01,0x54, 0x00,0x00,0x00
};

const unsigned char jazz_run_r[63] = {
    0x00,0xA8,0x00, 0x02,0xA8,0x00, 0x01,0x55,0x40,
    0x02,0xAA,0xA0, 0x02,0x8A,0x20, 0x02,0xAA,0xA0,
    0x01,0x55,0x40, 0x00,0xAA,0x80, 0x02,0xAA,0xA0,
    0x0F,0xFF,0xFC, 0x0F,0xFF,0xFC, 0x02,0xAA,0x80,
    0x02,0xAA,0x80, 0x0A,0x02,0x80, 0x28,0x00,0xA0,
    0x54,0x00,0x28, 0x00,0x00,0x15, 0x00,0x00,0x15,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00
};

const unsigned char jazz_jump_r[63] = {
    0x00,0x00,0x00, 0x00,0x55,0x40, 0x02,0xAA,0xA0,
    0x02,0x8A,0x20, 0x02,0xAA,0xA0, 0x01,0x55,0x40,
    0x02,0xAA,0x80, 0x0F,0xFA,0xA0, 0x0F,0xFA,0xA0,
    0x0A,0xAA,0x80, 0x0A,0xAA,0xA0, 0x15,0x01,0x50,
    0x15,0x01,0x50, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00
};

const unsigned char bullet_sprite[63] = {
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x01,0xFE,0x00, 0x03,0xFF,0x00, 0x01,0xFE,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00
};

// Multicolor Turtle Enemy (01=Red Shell, 10=Yellow Skin, 11=Purple Helmet)
const unsigned char turtle_sprite[63] = {
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00,
    0x00,0x3F,0x00, 0x00,0xFF,0xC0, 0x00,0xAA,0x80,
    0x00,0x8A,0x80, 0x00,0xAA,0x80, 0x05,0x55,0x40,
    0x15,0x55,0x50, 0x15,0x55,0x50, 0x15,0x55,0x50,
    0x05,0x55,0x40, 0x02,0xAA,0x80, 0x0A,0x02,0x80,
    0x0A,0x02,0x80, 0x2A,0x0A,0x80, 0x00,0x00,0x00,
    0x00,0x00,0x00, 0x00,0x00,0x00, 0x00,0x00,0x00
};

// --- SPRITE LOADER WITH AUTOMATIC HORIZONTAL FLIP ---

unsigned char flip_mc_byte(unsigned char b) {
    return ((b & 0x03) << 6) | ((b & 0x0C) << 2) |
           ((b & 0x30) >> 2) | ((b & 0xC0) >> 6);
}

void load_sprite(unsigned char block, const unsigned char* src, unsigned char flip_x) {
    unsigned char r;
    unsigned int dst = block * 64;
    for (r = 0; r < 21; ++r) {
        unsigned char idx = r * 3;
        if (!flip_x) {
            POKE(dst + idx,     src[idx]);
            POKE(dst + idx + 1, src[idx + 1]);
            POKE(dst + idx + 2, src[idx + 2]);
        } else {
            POKE(dst + idx,     flip_mc_byte(src[idx + 2]));
            POKE(dst + idx + 1, flip_mc_byte(src[idx + 1]));
            POKE(dst + idx + 2, flip_mc_byte(src[idx]));
        }
    }
}

// --- LEVEL GENERATION & STUTTER-FREE 6502 SCROLLING ---

unsigned char get_map_tile(unsigned char col, unsigned char row) {
    if (row >= 23) return SOLID_TILE;
    if (row == 18 && ((col >= 6 && col <= 15) || (col >= 44 && col <= 54) || (col >= 72 && col <= 82)))
        return SOLID_TILE;
    if (row == 14 && ((col >= 20 && col <= 31) || (col >= 58 && col <= 68)))
        return SOLID_TILE;
    if (row == 10 && ((col >= 10 && col <= 17) || (col >= 48 && col <= 56)))
        return SOLID_TILE;
    return EMPTY_TILE;
}

unsigned char get_map_color(unsigned char row) {
    if (row >= 23) return COLOR_GREEN;
    if (row == 10) return COLOR_CYAN;
    if (row == 14 || row == 18) return COLOR_YELLOW;
    return COLOR_BLUE;
}

void init_screen_map(void) {
    unsigned char r, c;
    for (r = 0; r < MAP_HEIGHT; ++r) {
        unsigned char row_col = get_map_color(r);
        for (c = 0; c < 40; ++c) {
            SCREEN_RAM[r * 40 + c] = get_map_tile(c, r);
            COLOR_RAM[r * 40 + c]  = row_col;
        }
    }
    VIC.ctrl2 = (VIC.ctrl2 & 0xF0) | fine_x;
}

void shift_screen_rows_fast(void) {
    __asm__("ldx #0");
    __asm__("shift_loop:");
    __asm__("lda $0541,x"); __asm__("sta $0540,x");
    __asm__("lda $0569,x"); __asm__("sta $0568,x");
    __asm__("lda $0591,x"); __asm__("sta $0590,x");
    __asm__("lda $05B9,x"); __asm__("sta $05B8,x");
    __asm__("lda $05E1,x"); __asm__("sta $05E0,x");
    __asm__("lda $0609,x"); __asm__("sta $0608,x");
    __asm__("lda $0631,x"); __asm__("sta $0630,x");
    __asm__("lda $0659,x"); __asm__("sta $0658,x");
    __asm__("lda $0681,x"); __asm__("sta $0680,x");
    __asm__("lda $06A9,x"); __asm__("sta $06A8,x");
    __asm__("lda $06D1,x"); __asm__("sta $06D0,x");
    __asm__("lda $06F9,x"); __asm__("sta $06F8,x");
    __asm__("lda $0721,x"); __asm__("sta $0720,x");
    __asm__("lda $0749,x"); __asm__("sta $0748,x");
    __asm__("lda $0771,x"); __asm__("sta $0770,x");
    __asm__("inx");
    __asm__("cpx #39");
    __asm__("bne shift_loop");
}

void scroll_world_left(unsigned char pixels) {
    unsigned char step, r, i;
    for (step = 0; step < pixels; ++step) {
        if (fine_x > 0) {
            --fine_x;
        } else {
            fine_x = 7;
            shift_screen_rows_fast();
            for (r = 8; r < 23; ++r) {
                SCREEN_RAM[r * 40 + 39] = get_map_tile(map_col, r);
            }
            if (++map_col >= MAP_WIDTH) map_col = 0;
        }
        for (i = 0; i < MAX_ENEMIES; ++i) {
            if (enemies[i].active) enemies[i].x -= 1;
        }
        for (i = 0; i < MAX_BULLETS; ++i) {
            if (bullets[i].active) bullets[i].x -= 1;
        }
    }
    VIC.ctrl2 = (VIC.ctrl2 & 0xF0) | fine_x;
}

unsigned char tile_solid_at(unsigned int sx, unsigned char sy) {
    unsigned char col, row;
    if (sx < 24) return 1;
    if (sy < 50) return 0;
    col = (sx - 24 + (7 - fine_x)) >> 3;
    row = (sy - 50) >> 3;
    if (col >= 40) return 0;
    if (row >= 25) return 1;
    return (SCREEN_RAM[row * 40 + col] == SOLID_TILE);
}

// --- SID SOUND EFFECTS ---

void init_sid(void) {
    memset((void*)0xD400, 0, 25);
    SID.amp = 0x0F;
}

void trigger_sfx(unsigned char type) {
    sfx_type = type;
    if (type == 1) {
        sfx_timer = 8;
        sfx_freq  = 0x5200;
        SID.v3.pw   = 0x0800;
        SID.v3.ad   = 0x03;
        SID.v3.sr   = 0x60;
        SID.v3.ctrl = 0x41;
    } else if (type == 2) {
        sfx_timer = 14;
        sfx_freq  = 0x1800;
        SID.v3.ad   = 0x07;
        SID.v3.sr   = 0x40;
        SID.v3.ctrl = 0x81;
    }
}

void update_sid(void) {
    if (sfx_timer > 0) {
        --sfx_timer;
        if (sfx_type == 1) {
            sfx_freq -= 0x0750;
        } else {
            sfx_freq -= 0x0120;
        }
        SID.v3.freq = sfx_freq;
        if (sfx_timer == 0) {
            SID.v3.ctrl = (sfx_type == 1) ? 0x40 : 0x80;
        }
    }
}

// --- PLAYER PHYSICS & ANIMATION ---

void update_player(unsigned char joy) {
    unsigned int sx;
    unsigned char sy, base_block, frame_block;

    if (JOY_RIGHT(joy)) {
        facing = 1;
        if (vx < MAX_RUN) vx += RUN_ACCEL;
    } else if (JOY_LEFT(joy)) {
        facing = -1;
        if (vx > -MAX_RUN) vx -= RUN_ACCEL;
    } else {
        if (vx > 0) { vx -= 96; if (vx < 0) vx = 0; }
        if (vx < 0) { vx += 96; if (vx > 0) vx = 0; }
    }

    // Safe unsigned X update
    if (vx < 0 && px < (unsigned int)(-vx)) {
        px = 0;
        vx = 0;
    } else {
        px += vx;
    }
    sx = px >> 8;
    sy = py >> 8;

    // X Collisions
    if (vx > 0) {
        if (tile_solid_at(sx + HB_RIGHT, sy + HB_TOP) ||
            tile_solid_at(sx + HB_RIGHT, sy + HB_BOTTOM - 1)) {
            sx = (((sx + HB_RIGHT - 24) & 0xF8) + 24) - HB_RIGHT - 1;
            px = sx << 8;
            vx = 0;
        }
    } else if (vx < 0) {
        if (tile_solid_at(sx + HB_LEFT, sy + HB_TOP) ||
            tile_solid_at(sx + HB_LEFT, sy + HB_BOTTOM - 1)) {
            sx = (((sx + HB_LEFT - 24) & 0xF8) + 24 + 8) - HB_LEFT;
            px = sx << 8;
            vx = 0;
        }
    }

    // Smooth Camera Scroll when Jazz passes X = 175
    if (sx > 175 && vx > 0) {
        unsigned char overflow = sx - 175;
        scroll_world_left(overflow);
        sx = 175;
        px = sx << 8;
    }

    // Jump & Variable Jump Height
    if (JOY_UP(joy) && on_ground) {
        vy = JUMP_VEL;
        on_ground = 0;
    }
    if (!JOY_UP(joy) && vy < -384) vy = -384;

    // Safe unsigned Y update
vy += GRAVITY;
if (vy > MAX_FALL) vy = MAX_FALL;
if (vy < 0 && py < (unsigned int)(-vy)) {
py = 0;
vy = 0;
} else {
py += vy;
}
sy = py >> 8;
// Y Collisions
if (vy > 0) {
if (tile_solid_at(sx + HB_LEFT + 1, sy + HB_BOTTOM) ||
tile_solid_at(sx + HB_RIGHT - 1, sy + HB_BOTTOM)) {
sy = (((sy + HB_BOTTOM - 50) & 0xF8) + 50) - HB_BOTTOM;
py = sy << 8;
vy = 0;
on_ground = 1;
} else {
on_ground = 0;
}
} else if (vy < 0) {
on_ground = 0;
if (tile_solid_at(sx + HB_LEFT + 1, sy + HB_TOP) ||
tile_solid_at(sx + HB_RIGHT - 1, sy + HB_TOP)) {
sy = (((sy + HB_TOP - 50) & 0xF8) + 50 + 8) - HB_TOP;
py = sy << 8;
vy = 0;
}
}
// Select Sprite Frame (Blocks 192-194 Right, 195-197 Left)
base_block = (facing > 0) ? 192 : 195;
if (!on_ground) {
frame_block = base_block + 2;
} else if (vx != 0) {
if (++anim_timer >= 4) {
anim_timer = 0;
anim_step ^= 1;
}
frame_block = base_block + anim_step;
} else {
frame_block = base_block;
}
POKE(2040, frame_block);
}
// --- BLASTER & ENEMY TURTLES ---
void spawn_bullet(void) {
unsigned char i;
unsigned int sx = px >> 8;
unsigned char sy = py >> 8;
for (i = 0; i < MAX_BULLETS; ++i) {
if (!bullets[i].active) {
bullets[i].active = 1;
bullets[i].vx = (facing > 0) ? BULLET_SPEED : -BULLET_SPEED;
bullets[i].x = (facing > 0) ? (sx + 14) : (sx - 6);
bullets[i].y = sy + 2;
trigger_sfx(1);
break;
}
}
}
void init_enemies(void) {
enemies[0].active = 1; enemies[0].x = 210; enemies[0].y = 141; enemies[0].vx = -1;
enemies[1].active = 1; enemies[1].x = 280; enemies[1].y = 213; enemies[1].vx = -1;
enemies[2].active = 1; enemies[2].x = 130; enemies[2].y = 213; enemies[2].vx =  1;
}
void update_bullets_and_enemies(unsigned char joy) {
unsigned char i, j, spr_idx;
if (JOY_BTN_1(joy)) {
if (!fire_held) { spawn_bullet(); fire_held = 1; }
} else {
fire_held = 0;
}
// Update Bullets (Sprites 1..3)
for (i = 0; i < MAX_BULLETS; ++i) {
spr_idx = i + 1;
if (bullets[i].active) {
bullets[i].x += bullets[i].vx;
if (bullets[i].x < 24 || bullets[i].x > 336 ||
tile_solid_at(bullets[i].x + 12, bullets[i].y + 10)) {
bullets[i].active = 0;
VIC.spr_ena &= ~(1 << spr_idx);
} else {
for (j = 0; j < MAX_ENEMIES; ++j) {
if (enemies[j].active &&
bullets[i].x + 16 > enemies[j].x &&
bullets[i].x < enemies[j].x + 18 &&
bullets[i].y + 14 > enemies[j].y &&
bullets[i].y < enemies[j].y + 18) {
enemies[j].active = 0;
bullets[i].active = 0;
VIC.spr_ena &= ~(1 << spr_idx);
VIC.spr_ena &= ~(1 << (j + 4));
trigger_sfx(2);
break;
}
}
}
}
if (bullets[i].active) {
VIC.spr_ena |= (1 << spr_idx);
VIC.spr_pos[spr_idx].x = bullets[i].x & 0xFF;
if (bullets[i].x > 255) VIC.spr_hi_x |= (1 << spr_idx);
else                    VIC.spr_hi_x &= ~(1 << spr_idx);
VIC.spr_pos[spr_idx].y = bullets[i].y;
}
}
// Update Enemies (Sprites 4..6)
for (j = 0; j < MAX_ENEMIES; ++j) {
spr_idx = j + 4;
if (enemies[j].active) {
enemies[j].x += enemies[j].vx;
if (enemies[j].x < 20) {
enemies[j].x = 325;
enemies[j].y = 213;
enemies[j].vx = -1;
}
if (enemies[j].vx > 0) {
if (tile_solid_at(enemies[j].x + 18, enemies[j].y + 10) ||
!tile_solid_at(enemies[j].x + 18, enemies[j].y + 22)) {
enemies[j].vx = -1;
}
} else {
if (tile_solid_at(enemies[j].x + 4, enemies[j].y + 10) ||
!tile_solid_at(enemies[j].x + 4, enemies[j].y + 22)) {
enemies[j].vx = 1;
}
}
VIC.spr_ena |= (1 << spr_idx);
VIC.spr_pos[spr_idx].x = enemies[j].x & 0xFF;
if (enemies[j].x > 255) VIC.spr_hi_x |= (1 << spr_idx);
else                    VIC.spr_hi_x &= ~(1 << spr_idx);
VIC.spr_pos[spr_idx].y = enemies[j].y;
}
}
}
// --- MAIN LOOP ---
void main(void) {
unsigned char i, joy;
unsigned int sx;
VIC.bgcolor0 = COLOR_BLUE;
VIC.bordercolor = COLOR_BLACK;
init_screen_map();
init_sid();
// Load Jazz frames into safe RAM at $3000 (Blocks 192-194 Right, 195-197 Left)
load_sprite(192, jazz_idle_r, 0);
load_sprite(193, jazz_run_r,  0);
load_sprite(194, jazz_jump_r, 0);
load_sprite(195, jazz_idle_r, 1);
load_sprite(196, jazz_run_r,  1);
load_sprite(197, jazz_jump_r, 1);
// Load Bullet (198) & Turtle (199)
load_sprite(198, bullet_sprite, 0);
load_sprite(199, turtle_sprite, 0);
VIC.spr_mcolor   = 0x71;
VIC.spr_mcolor0  = COLOR_RED;
VIC.spr_mcolor1  = COLOR_PURPLE;
VIC.spr_color[0] = COLOR_GREEN;
POKE(2040, 192);
for (i = 1; i <= 3; ++i) {
POKE(2040 + i, 198);
VIC.spr_color[i] = COLOR_CYAN;
}
for (i = 4; i <= 6; ++i) {
POKE(2040 + i, 199);
VIC.spr_color[i] = COLOR_YELLOW;
}
init_enemies();
VIC.spr_ena = 0x01;
joy_install(joy_static_stddrv);
while (1) {
while (VIC.rasterline != 250);
joy = joy_read(JOY_2);
update_player(joy);
update_bullets_and_enemies(joy);
update_sid();
sx = px >> 8;
VIC.spr_pos[0].x = sx & 0xFF;
if (sx > 255) VIC.spr_hi_x |= 0x01;
else          VIC.spr_hi_x &= ~0x01;
VIC.spr_pos[0].y = py >> 8;
}
}