/*
 * 68000 music sequencer: STMIK-compatible S3M player (md/player.c, ported from
 * SecondReality-A1200 src/m2/music/player.c) and the link to the slave SH2
 * mixer (md/sound.c, protocol in common/sound_ipc.h and docs/sound.md).
 */
#ifndef MUSIC_H
#define MUSIC_H

#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;

/* SRM module (tools/s3m_convert.py, big-endian, read in place from ROM) */
#define MOD_MAGIC 0x53524D31u   /* 'SRM1' */

typedef struct {
    u32 magic;
    u16 num_orders;
    u16 num_instruments;
    u16 num_patterns;
    u8 num_channels;
    u8 init_speed;
    u8 init_tempo;
    u8 mastervol;
    u16 pad;
    u32 order_list_off;     /* u8[num_orders] */
    u32 instruments_off;    /* ModInstrument[num_instruments] */
    u32 patterns_tbl_off;   /* u32[num_patterns] (offsets from module start) */
    u32 samples_off;
} ModHeader;                /* 32 bytes */

typedef struct {
    char name[28];
    u8 volume;
    u8 flags;               /* bit0: loop */
    u16 c2spd;
    u32 length;
    u32 loop_start;
    u32 loop_end;
    u32 data_offset;        /* from module start */
} ModInstrument;            /* 48 bytes */

#define CELL_SIZE 5
#define CELLS_PER_ROW 8

#define MOD_NOTE_NONE 0xFF
#define MOD_NOTE_CUT  0xFE
#define MOD_VOL_NONE  0xFF

/* S3M commands (A1200 mod.h) */
#define CMD_NONE 0
#define CMD_SPEED 1      /* A */
#define CMD_ORDERJUMP 2  /* B */
#define CMD_PATBREAK 3   /* C */
#define CMD_VOLSLIDE 4   /* D */
#define CMD_PORTADOWN 5  /* E */
#define CMD_PORTAUP 6    /* F */
#define CMD_TONEPORTA 7  /* G */
#define CMD_VIBRATO 8    /* H */
#define CMD_ARPEGGIO 10  /* J */
#define CMD_VIBVOL 11    /* K */
#define CMD_OFFSET 15    /* O */
#define CMD_RETRIG 17    /* Q */
#define CMD_SPECIAL 19   /* S */
#define CMD_TEMPO 20     /* T */
#define CMD_ZINFO 26     /* Z (STMIK: np_zinfo = info) */

/* What the player wants each mixer voice to do. On the Amiga this was the
 * mixer's own MixVoice; here the mixer runs on the slave SH2, so the player
 * fills this and md/sound.c sends the changes. pos / ended are a model of the
 * mixer's position (same integer arithmetic, sound.c voice_advance), needed
 * because the player looks at "has the sample ended" (tone portamento). */
typedef struct {
    u8 active;          /* A1200 MixVoice.active */
    u8 ended;           /* non-looping sample played to its end */
    u8 ins;             /* instrument number (1..), 0 = none */
    u8 gain;            /* 0-128 */
    u8 loop;
    u8 trigger;         /* this tick: restart at offset (clears ended) */
    u8 setpos;          /* this tick: pos = offset only */
    u8 pad;
    u16 offset;         /* samples */
    u32 step;           /* 16.16 */
    u32 pos;            /* 16.16 */
    u32 length;
    u32 loop_start;
    u32 loop_end;
} MixVoice;

extern MixVoice mix_voices[8];

/* STMIK-compatible API (A1200 music.h) */
int zinitmodule(const void *module);
int zplaysong(int order);
int zgotosong(int order, int row);
void zcarrystate(int order);
int zstopsong(void);
int zshutup(void);
void player_tick(void);
int player_playing(void);

extern u16 np_ord, np_pat, np_row, np_speed, np_tempo, np_loop;
extern u16 np_zinfo, np_zplus, np_zframe;

/* md/sound.c */
void sound_wait_ready(void);
void sound_start_song(u32 rom_offset, u8 pan_mask);
int  sound_queue_room(void);    /* 1 if the mixer can take another tick */
void sound_tick(void);          /* player_tick + send the tick record */

#endif
