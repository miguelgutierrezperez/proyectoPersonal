#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <sbv_patches.h>
#include <libpad.h>
#include <audsrv.h>
#include <dmaKit.h>
#include <gsKit.h>
#include <gsToolkit.h>
#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "niveles.h"
#include "personalizar.h"

extern unsigned char usbd_irx[];
extern unsigned int size_usbd_irx;
extern unsigned char bdm_irx[];
extern unsigned int size_bdm_irx;
extern unsigned char bdmfs_fatfs_irx[];
extern unsigned int size_bdmfs_fatfs_irx;
extern unsigned char usbmass_bd_irx[];
extern unsigned int size_usbmass_bd_irx;
extern unsigned char audsrv_irx[];
extern unsigned int size_audsrv_irx;

static void init_usb_drivers(void) {
    int ret = 0;
    while (!SifIopReset("", 0)) {};
    while (!SifIopSync()) {};
    SifInitRpc(0);
    SifLoadFileInit();
    sbv_patch_enable_lmb();

    SifExecModuleBuffer(usbd_irx, size_usbd_irx, 0, NULL, &ret);
    SifExecModuleBuffer(bdm_irx, size_bdm_irx, 0, NULL, &ret);
    SifExecModuleBuffer(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx, 0, NULL, &ret);
    SifExecModuleBuffer(usbmass_bd_irx, size_usbmass_bd_irx, 0, NULL, &ret);
}

#define BASE_W 960.0f
#define BASE_H 540.0f
#define SCR_W  640.0f
#define SCR_H  448.0f
#define SX     (SCR_W / BASE_W)
#define SY     (SCR_H / BASE_H)

#define COL_W 60
#define SUELO_Y 450

#define MAX_RECTS 512
#define MAX_ENEM  128
#define MAX_CHISP 64

#define SPRITE_FRAMES 10

#define SAVE_PATH   "mass:/KATEMIGUE/save.dat"
#define ASSETS_PATH "mass:/KATEMIGUE/recursos"
#define MUSIC_MENU   ASSETS_PATH "/musica/labios_rotos.wav"
#define MUSIC_TIENDA ASSETS_PATH "/musica/starboy.wav"
#define MUSIC_ALBUM  ASSETS_PATH "/musica/la_cinta_rosa.wav"

static const char *MUSIC_NIVELES[] = {
    ASSETS_PATH "/musica/die_for_you.wav",          // Nivel 1
    ASSETS_PATH "/musica/amor.wav",                 // Nivel 2
    ASSETS_PATH "/musica/una_y_otra_vez.wav",       // Nivel 3
    ASSETS_PATH "/musica/mia.wav",                  // Nivel 4
    ASSETS_PATH "/musica/donde_nadie_pueda_ir.wav", // Nivel 5
    ASSETS_PATH "/musica/luna.wav",                 // Nivel 6
    ASSETS_PATH "/musica/afuera_del_planeta.wav",   // Nivel 7
    ASSETS_PATH "/musica/labios_rotos.wav",         // Nivel 8
    ASSETS_PATH "/musica/solo_tu.wav",              // Nivel 9
    ASSETS_PATH "/musica/die_for_you.wav",          // Nivel 10
    ASSETS_PATH "/musica/la_cinta_rosa.wav"         // Nivel 11
};
#define NUM_MUSIC_NIVELES (int)(sizeof(MUSIC_NIVELES) / sizeof(MUSIC_NIVELES[0]))

typedef enum {
    P_MENU,
    P_PERSONAJE,
    P_MAPA,
    P_JUEGO,
    P_TIENDA,
    P_ALBUM,
    P_VER
} Pantalla;

typedef struct {
    int x, y, w, h;
    int active;
} Rect;

typedef struct {
    float x, x0, fase;
    int tipo; // 0 suelo, 1 volador
    int active;
} Enemigo;

typedef struct {
    float x, y, vx, vy;
    int vida;
} Chispa;

typedef struct {
    const char *nombre;
    float x, y, vy, paso;
    int enSuelo, mirandoIzq, andando;
    int aire, vidas, invulnerable;
} Jugador;

typedef struct {
    int corazones;
    int superados;
    int comprado[NUM_TIENDA];
} SaveData;

static u64 rgb_col(unsigned int hex, u64 a) {
    u64 r = (hex >> 16) & 0xFF;
    u64 g = (hex >> 8) & 0xFF;
    u64 b = hex & 0xFF;
    return GS_SETREG_RGBAQ(r, g, b, a, 0x00);
}

static int rects_hit(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw) && (ax + aw > bx) && (ay < by + bh) && (ay + ah > by);
}

// ---------- Audio WAV en streaming (audsrv) ----------
static FILE *wav_file = NULL;
static long wav_data_offset = 44;
static int audio_ready = 0;
static char current_track[256] = "";
static char wav_buf[16384] __attribute__((aligned(64)));
static char audio_dbg[96] = "";

static void audio_init(void) {
    SifLoadModule("rom0:LIBSD", 0, NULL);
    int ret = 0;
    SifExecModuleBuffer(audsrv_irx, size_audsrv_irx, 0, NULL, &ret);
    if (ret >= 0) {
        if (audsrv_init() == 0) {
            audsrv_set_volume(MAX_VOLUME);
            audio_ready = 1;
            strcpy(audio_dbg, "Audio OK");
        } else {
            strcpy(audio_dbg, "ERR audsrv_init");
        }
    } else {
        strcpy(audio_dbg, "ERR audsrv.irx");
    }
}

static void audio_stop(void) {
    if (audio_ready) {
        audsrv_stop_audio();
    }
    if (wav_file) {
        fclose(wav_file);
        wav_file = NULL;
    }
    current_track[0] = '\0';
}

static void audio_play_wav(const char *path) {
    if (!audio_ready) return;
    if (strcmp(current_track, path) == 0 && wav_file != NULL) return;

    audio_stop();
    FILE *f = fopen(path, "rb");
    if (!f && strncmp(path, "mass:/", 6) == 0) {
        char alt_path[256];
        snprintf(alt_path, sizeof(alt_path), "mass0:/%s", path + 6);
        f = fopen(alt_path, "rb");
    }
    if (!f) {
        strcpy(audio_dbg, "ERR no abre WAV");
        return;
    }

    unsigned char riff[12];
    if (fread(riff, 1, 12, f) != 12 ||
        memcmp(riff, "RIFF", 4) != 0 ||
        memcmp(riff + 8, "WAVE", 4) != 0) {
        strcpy(audio_dbg, "ERR no es WAVE");
        fclose(f);
        return;
    }

    int audio_fmt = 0, channels = 0, sample_rate = 0, bits = 0;
    long data_off = 0;
    unsigned char chdr[8];

    while (fread(chdr, 1, 8, f) == 8) {
        unsigned int csize = (unsigned int)chdr[4]
                           | ((unsigned int)chdr[5] << 8)
                           | ((unsigned int)chdr[6] << 16)
                           | ((unsigned int)chdr[7] << 24);
        long next_pos = ftell(f) + (long)((csize + 1) & ~1U);

        if (memcmp(chdr, "fmt ", 4) == 0 && csize >= 16) {
            unsigned char fmtb[16];
            if (fread(fmtb, 1, 16, f) == 16) {
                audio_fmt   = fmtb[0] | (fmtb[1] << 8);
                channels    = fmtb[2] | (fmtb[3] << 8);
                sample_rate = fmtb[4] | (fmtb[5] << 8) | (fmtb[6] << 16) | (fmtb[7] << 24);
                bits        = fmtb[14] | (fmtb[15] << 8);
            }
        } else if (memcmp(chdr, "data", 4) == 0) {
            data_off = ftell(f);
            break;
        }
        fseek(f, next_pos, SEEK_SET);
    }

    if (audio_fmt != 1 || (bits != 8 && bits != 16) || data_off == 0) {
        snprintf(audio_dbg, sizeof(audio_dbg), "BAD WAV fmt=%d %db %dHz", audio_fmt, bits, sample_rate);
        fclose(f);
        return;
    }

    wav_data_offset = data_off;
    fseek(f, wav_data_offset, SEEK_SET);

    struct audsrv_fmt_t fmt;
    fmt.bits = bits;
    fmt.freq = sample_rate;
    fmt.channels = (channels == 1 || channels == 2) ? channels : 2;
    int fret = audsrv_set_format(&fmt);
    audsrv_set_volume(MAX_VOLUME);

    snprintf(audio_dbg, sizeof(audio_dbg), "OK %db %dHz %dch r=%d", bits, sample_rate, channels, fret);

    wav_file = f;
    strncpy(current_track, path, sizeof(current_track) - 1);
}

static void audio_update(void) {
    if (!audio_ready || !wav_file) return;
    int avail = audsrv_available();
    if (avail >= 4096) {
        int to_read = (avail > 8192) ? 8192 : 4096;
        size_t n = fread(wav_buf, 1, to_read, wav_file);
        if (n == 0) {
            fseek(wav_file, wav_data_offset, SEEK_SET);
            n = fread(wav_buf, 1, to_read, wav_file);
        }
        n &= ~3U;
        if (n > 0) {
            audsrv_play_audio(wav_buf, (int)n);
        }
    }
}

// ---------- Guardado ----------
static SaveData save_data = {0, 0, {0}};

static void cargar_save(void) {
    FILE *f = fopen(SAVE_PATH, "r");
    if (!f) return;
    fscanf(f, "corazones=%d\n", &save_data.corazones);
    fscanf(f, "superados=%d\n", &save_data.superados);
    for (int i = 0; i < NUM_TIENDA; i++) {
        int v = 0;
        if (fscanf(f, "item%d=%d\n", &i, &v) == 2) save_data.comprado[i] = v;
    }
    fclose(f);
}

static void guardar_save(void) {
    FILE *f = fopen(SAVE_PATH, "w");
    if (!f) return;
    fprintf(f, "corazones=%d\n", save_data.corazones);
    fprintf(f, "superados=%d\n", save_data.superados);
    for (int i = 0; i < NUM_TIENDA; i++) {
        fprintf(f, "item%d=%d\n", i, save_data.comprado[i]);
    }
    fclose(f);
}

// ---------- Controles ----------
static char padBuf0[256] __attribute__((aligned(64)));
static char padBuf1[256] __attribute__((aligned(64)));
static u32 pad_prev[2] = {0, 0};
static u32 pad_now[2]  = {0, 0};
static u32 pad_trig[2] = {0, 0};

static void init_pads(void) {
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    padInit(0);
    padPortOpen(0, 0, padBuf0);
    padPortOpen(1, 0, padBuf1);
}

static void read_pads(void) {
    struct padButtonStatus buttons;
    for (int p = 0; p < 2; p++) {
        pad_prev[p] = pad_now[p];
        int state = padGetState(p, 0);
        if (state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) {
            if (padRead(p, 0, &buttons) != 0) {
                pad_now[p] = 0xFFFF ^ buttons.btns;
            }
        } else {
            pad_now[p] = 0;
        }
        pad_trig[p] = pad_now[p] & ~pad_prev[p];
    }
}

// ---------- Texturas (gsKit) ----------
static GSGLOBAL *gsGlobal = NULL;
static GSFONTM *gsFontM = NULL;

static GSTEXTURE tex_kate, tex_migue, tex_bg, tex_ver;
static int has_kate = 0, has_migue = 0, has_bg = 0, has_ver = 0;
static u32 vram_dynamic_base = 0;
static char loaded_bg_path[256] = "";
static char loaded_ver_path[256] = "";

static void free_tex_mem(GSTEXTURE *t) {
    if (t->Mem) {
        free(t->Mem);
        t->Mem = NULL;
    }
    if (t->Clut) {
        free(t->Clut);
        t->Clut = NULL;
    }
}

static int load_tex_static(GSTEXTURE *t, const char *path) {
    memset(t, 0, sizeof(GSTEXTURE));
    t->Filter = GS_FILTER_NEAREST;

    char alt_path[256];
    const char *use_path = path;

    FILE *f = fopen(path, "rb");
    if (!f && strncmp(path, "mass:/", 6) == 0) {
        snprintf(alt_path, sizeof(alt_path), "mass0:/%s", path + 6);
        f = fopen(alt_path, "rb");
        if (f) use_path = alt_path;
    }

    if (!f) {
        return 0;
    }
    fclose(f);

    return (gsKit_texture_png(gsGlobal, t, (char *)use_path) == 0);
}

static void reload_dynamic_textures(const char *bg_path, const char *ver_path) {
    int need_bg = (bg_path && strcmp(loaded_bg_path, bg_path) != 0);
    int need_ver = (ver_path && strcmp(loaded_ver_path, ver_path) != 0);
    if (!need_bg && !need_ver) return;

    // Reinicia el puntero dinámico de VRAM para no desbordar los 4 MB de la PS2
    if (vram_dynamic_base > 0) {
        gsGlobal->CurrentPointer = vram_dynamic_base;
    }
    free_tex_mem(&tex_bg);
    free_tex_mem(&tex_ver);
    has_bg = 0;
    has_ver = 0;
    loaded_bg_path[0] = '\0';
    loaded_ver_path[0] = '\0';

    if (bg_path) {
        memset(&tex_bg, 0, sizeof(GSTEXTURE));
        tex_bg.Filter = GS_FILTER_LINEAR;
        if (gsKit_texture_png(gsGlobal, &tex_bg, (char *)bg_path) == 0) {
            has_bg = 1;
            strncpy(loaded_bg_path, bg_path, sizeof(loaded_bg_path) - 1);
        }
    }
    if (ver_path) {
        memset(&tex_ver, 0, sizeof(GSTEXTURE));
        tex_ver.Filter = GS_FILTER_LINEAR;
        if (gsKit_texture_png(gsGlobal, &tex_ver, (char *)ver_path) == 0) {
            has_ver = 1;
            strncpy(loaded_ver_path, ver_path, sizeof(loaded_ver_path) - 1);
        }
    }
}

// ---------- Nivel ----------
static Rect solidos[MAX_RECTS];
static int n_solidos = 0;
static Rect plataformas[MAX_RECTS];
static int n_plat = 0;
static Rect moviles[64];
static int base_movil[64];
static int n_moviles = 0;
static Rect corazones[MAX_RECTS];
static int n_corazones = 0;
static Rect pinchos[MAX_RECTS];
static int n_pinchos = 0;
static Enemigo enemigos[MAX_ENEM];
static int n_enemigos = 0;
static int controles[64];
static int n_controles = 0;

static int nivel_largo = 1200;
static int dx_movil = 0, desfase_movil = 0;
static float nivel_t = 0.0f;

static void construir_nivel(int idx) {
    char mapa[1024];
    mapa[0] = '\0';
    strcat(mapa, ".....");
    const char *plan = NIVELES[idx].plan;
    int plen = (int)strlen(plan);
    for (int i = 0; i < plen; i++) {
        int ti = plan[i] - 'A';
        if (ti >= 0 && ti < NUM_TRAMOS) {
            strcat(mapa, TRAMOS[ti]);
        }
        if (i % 2 == 1) strcat(mapa, "..k..");
    }
    strcat(mapa, ".......");

    n_solidos = n_plat = n_moviles = n_corazones = n_pinchos = n_enemigos = n_controles = 0;
    dx_movil = desfase_movil = 0;
    nivel_t = 0.0f;

    int len = (int)strlen(mapa);
    nivel_largo = len * COL_W;
    for (int i = 0; i < len; i++) {
        char c = mapa[i];
        int x = i * COL_W;
        if (c != ' ' && c != 'o' && c != 'm' && n_solidos < MAX_RECTS) {
            solidos[n_solidos++] = (Rect){x, SUELO_Y, COL_W, 200, 1};
        }
        if (c == 'b' && n_solidos < MAX_RECTS) {
            solidos[n_solidos++] = (Rect){x + 10, SUELO_Y - 45, 40, 45, 1};
        }
        if (c == 'B' && n_solidos < MAX_RECTS) {
            solidos[n_solidos++] = (Rect){x + 10, SUELO_Y - 90, 40, 90, 1};
        }
        if ((c == 'p' || c == 'o') && n_plat < MAX_RECTS && n_corazones < MAX_RECTS) {
            plataformas[n_plat++] = (Rect){x, 345, COL_W, 16, 1};
            corazones[n_corazones++] = (Rect){x + 18, 305, 24, 24, 1};
        }
        if (c == 'm' && n_moviles < 64 && n_corazones < MAX_RECTS) {
            moviles[n_moviles] = (Rect){x - 15, 390, 90, 16, 1};
            base_movil[n_moviles] = x - 15;
            n_moviles++;
            corazones[n_corazones++] = (Rect){x + 18, 340, 24, 24, 1};
        }
        if (c == 'c' && n_corazones < MAX_RECTS) {
            corazones[n_corazones++] = (Rect){x + 18, 405, 24, 24, 1};
        }
        if (c == 'x' && n_pinchos < MAX_RECTS) {
            pinchos[n_pinchos++] = (Rect){x + 10, SUELO_Y - 20, 40, 20, 1};
        }
        if (c == 'e' && n_enemigos < MAX_ENEM) {
            enemigos[n_enemigos++] = (Enemigo){(float)(x + 10), (float)(x + 10), 1.0f, 0, 1};
        }
        if (c == 'v' && n_enemigos < MAX_ENEM) {
            enemigos[n_enemigos++] = (Enemigo){(float)(x + 10), (float)(x + 10), (float)i, 1, 1};
        }
        if (c == 'k' && n_controles < 64) {
            controles[n_controles++] = x;
        }
    }
}

static void avanzar_nivel(float vel) {
    nivel_t += 0.025f;
    int nuevo = (int)(sinf(nivel_t) * 70.0f);
    dx_movil = nuevo - desfase_movil;
    desfase_movil = nuevo;
    for (int i = 0; i < n_moviles; i++) {
        moviles[i].x = base_movil[i] + desfase_movil;
    }
    for (int i = 0; i < n_enemigos; i++) {
        if (!enemigos[i].active) continue;
        if (enemigos[i].tipo == 1) {
            enemigos[i].fase += 0.025f * vel;
            continue;
        }
        enemigos[i].x += enemigos[i].fase * vel;
        if (fabsf(enemigos[i].x - enemigos[i].x0) > 45.0f) {
            enemigos[i].fase = (enemigos[i].x > enemigos[i].x0) ? -1.0f : 1.0f;
        }
    }
}

static Rect caja_enemigo(const Enemigo *e) {
    if (e->tipo == 0) {
        return (Rect){(int)e->x, SUELO_Y - 32, 40, 32, 1};
    }
    return (Rect){(int)e->x, 360 + (int)(sinf(e->fase) * 65.0f), 40, 30, 1};
}

// ---------- Estado del juego ----------
static Pantalla pantalla = P_MENU, volver_p = P_MENU;
static Jugador migue = {"Migue", 60, SUELO_Y - 76, 0, 0, 1, 0, 0, 0, 3, 0};
static Jugador kate  = {"Kate", 120, SUELO_Y - 76, 0, 0, 1, 0, 0, 0, 3, 0};
static Jugador *activos[2];
static int n_activos = 2;

static int numero = 0, sel = 0, cam = 0;
static int punto = 60, tiempo = 0, tiempo_max = 1, dura_msg = 0, tiempo_beso = 0;
static char mensaje[128] = "";
static char aviso[128] = "";
static char ver_titulo[128] = "";
static char ver_img_path[256] = "";
static Chispa chispas[MAX_CHISP];

static void spawn_chispas(float cx, float cy) {
    int count = 0;
    for (int i = 0; i < MAX_CHISP && count < 8; i++) {
        if (chispas[i].vida <= 0) {
            float ang = count * 0.785f;
            chispas[i] = (Chispa){cx, cy, cosf(ang) * 3.0f, sinf(ang) * 3.0f, 22};
            count++;
        }
    }
}

static void mover_jugador(Jugador *j, int dir, int quiere_saltar) {
    j->andando = (dir != 0);
    if (j->andando) {
        j->mirandoIzq = (dir < 0);
        j->paso += 4.5f;
    }
    if (j->enSuelo) {
        for (int i = 0; i < n_moviles; i++) {
            Rect *r = &moviles[i];
            if (fabsf(j->y + 76.0f - r->y) < 1.5f && j->x + 43.0f > r->x && j->x < r->x + r->w + 3.0f) {
                j->x += dx_movil;
            }
        }
    }
    float antesX = j->x;
    j->x += dir * 4.5f;
    if (j->x < 0) j->x = 0;
    if (j->x > nivel_largo - 40) j->x = (float)(nivel_largo - 40);
    for (int i = 0; i < n_solidos; i++) {
        if (rects_hit(j->x, j->y, 40, 76, solidos[i].x, solidos[i].y, solidos[i].w, solidos[i].h)) {
            j->x = antesX;
            break;
        }
    }
    j->aire = j->enSuelo ? 0 : j->aire + 1;
    if (quiere_saltar && j->aire < 6 && j->vy >= 0) {
        j->vy = -14.0f;
        j->aire = 9;
    }
    j->vy += 0.7f;
    if (j->vy > 14.0f) j->vy = 14.0f;
    float base = j->y + 76.0f;
    j->y += j->vy;
    j->enSuelo = 0;

    for (int i = 0; i < n_solidos; i++) {
        Rect *r = &solidos[i];
        if (j->vy >= 0 && base <= r->y + 0.5f && j->y + 76.0f >= r->y && j->x + 40 > r->x && j->x < r->x + r->w) {
            j->y = (float)(r->y - 76);
            j->vy = 0;
            j->enSuelo = 1;
        }
    }
    for (int i = 0; i < n_plat; i++) {
        Rect *r = &plataformas[i];
        if (j->vy >= 0 && base <= r->y + 0.5f && j->y + 76.0f >= r->y && j->x + 40 > r->x && j->x < r->x + r->w) {
            j->y = (float)(r->y - 76);
            j->vy = 0;
            j->enSuelo = 1;
        }
    }
    for (int i = 0; i < n_moviles; i++) {
        Rect *r = &moviles[i];
        if (j->vy >= 0 && base <= r->y + 0.5f && j->y + 76.0f >= r->y && j->x + 40 > r->x && j->x < r->x + r->w) {
            j->y = (float)(r->y - 76);
            j->vy = 0;
            j->enSuelo = 1;
        }
    }
}

static void actualizar_recursos_pantalla(Pantalla p) {
    if (p == P_JUEGO) {
        audio_play_wav(MUSIC_NIVELES[numero % NUM_MUSIC_NIVELES]);
        return;
    }
    if (p == P_TIENDA) {
        audio_play_wav(MUSIC_TIENDA);
        reload_dynamic_textures(ASSETS_PATH "/fondo_tienda.png", NULL);
    } else if (p == P_ALBUM) {
        audio_play_wav(MUSIC_ALBUM);
        reload_dynamic_textures(ASSETS_PATH "/fondo_album.png", NULL);
    } else if (p == P_MENU || p == P_PERSONAJE) {
        audio_play_wav(MUSIC_MENU);
        reload_dynamic_textures(ASSETS_PATH "/fondo_menu.png", NULL);
    } else if (p == P_MAPA) {
        audio_play_wav(MUSIC_MENU);
        reload_dynamic_textures(ASSETS_PATH "/fondo_niveles.png", NULL);
    } else if (p == P_VER) {
        reload_dynamic_textures(NULL, ver_img_path[0] ? ver_img_path : NULL);
    }
}

static void ir_pantalla(Pantalla p) {
    pantalla = p;
    aviso[0] = '\0';
    if (p == P_MAPA) {
        sel = save_data.superados < NUM_NIVELES ? save_data.superados : NUM_NIVELES - 1;
    } else {
        sel = 0;
    }
    actualizar_recursos_pantalla(p);
}

static void empezar_nivel(int i) {
    numero = i;
    construir_nivel(i);
    cam = 0;
    punto = 60;
    for (int k = 0; k < MAX_CHISP; k++) chispas[k].vida = 0;
    for (int k = 0; k < n_activos; k++) {
        activos[k]->x = (float)(60 + k * 60);
        activos[k]->y = (float)(SUELO_Y - 76);
        activos[k]->vy = 0;
        activos[k]->vidas = 3;
        activos[k]->invulnerable = 0;
    }
    tiempo = tiempo_max = (nivel_largo / 90 + 20) * 60;
    dura_msg = 0;
    tiempo_beso = 0;
    ir_pantalla(P_JUEGO);
}

static void intentar_beso(void) {
    if (n_activos < 2 || tiempo_beso > 0) return;
    float dx = fabsf(migue.x - kate.x);
    float dy = fabsf(migue.y - kate.y);
    if (!migue.enSuelo || !kate.enSuelo || dx > 95.0f || dy > 40.0f) {
        strcpy(mensaje, "Acerquense para darse un beso!");
        dura_msg = 90;
        return;
    }
    float centro = (migue.x + kate.x) * 0.5f;
    int migue_izq = (migue.x <= kate.x);
    migue.x = centro + (migue_izq ? -16.0f : 16.0f);
    kate.x  = centro + (migue_izq ?  16.0f : -16.0f);
    migue.mirandoIzq = !migue_izq;
    kate.mirandoIzq = migue_izq;
    tiempo_beso = 90;
    spawn_chispas(centro + 20.0f, fminf(migue.y, kate.y));
}

static int num_opciones(void) {
    switch (pantalla) {
        case P_MENU: return 4;
        case P_PERSONAJE: return 2;
        case P_MAPA: return NUM_NIVELES;
        case P_ALBUM: return NUM_RECUERDOS;
        case P_TIENDA: return NUM_TIENDA;
        default: return 0;
    }
}

static void update_menu(void) {
    if ((pad_trig[0] & PAD_START) || (pad_trig[0] & PAD_CIRCLE)) {
        if (pantalla == P_VER) ir_pantalla(volver_p);
        else ir_pantalla(P_MENU);
        return;
    }
    if (pantalla == P_VER) {
        if (pad_trig[0] & PAD_CROSS) ir_pantalla(volver_p);
        return;
    }
    int n = num_opciones();
    if (pad_trig[0] & PAD_UP)   sel = (sel + n - 1) % n;
    if (pad_trig[0] & PAD_DOWN) sel = (sel + 1) % n;
    if (!(pad_trig[0] & PAD_CROSS)) return;

    switch (pantalla) {
        case P_MENU:
            if (sel == 0) { activos[0] = &migue; activos[1] = &kate; n_activos = 2; ir_pantalla(P_MAPA); }
            else if (sel == 1) ir_pantalla(P_PERSONAJE);
            else if (sel == 2) ir_pantalla(P_TIENDA);
            else if (sel == 3) ir_pantalla(P_ALBUM);
            break;
        case P_PERSONAJE:
            activos[0] = (sel == 0) ? &migue : &kate;
            n_activos = 1;
            ir_pantalla(P_MAPA);
            break;
        case P_MAPA:
            if (sel <= save_data.superados) empezar_nivel(sel);
            break;
        case P_ALBUM:
            if (sel < save_data.superados) {
                strcpy(ver_titulo, RECUERDOS[sel]);
                sprintf(ver_img_path, "%s/recuerdos/nivel%d.png", ASSETS_PATH, sel + 1);
                volver_p = P_ALBUM;
                ir_pantalla(P_VER);
            }
            break;
        case P_TIENDA:
            if (save_data.comprado[sel]) {
                strcpy(ver_titulo, TIENDA[sel]);
                sprintf(ver_img_path, "%s/tienda/item%d.png", ASSETS_PATH, sel + 1);
                volver_p = P_TIENDA;
                ir_pantalla(P_VER);
            } else if (save_data.corazones >= PRECIOS[sel]) {
                save_data.corazones -= PRECIOS[sel];
                save_data.comprado[sel] = 1;
                guardar_save();
                strcpy(ver_titulo, TIENDA[sel]);
                sprintf(ver_img_path, "%s/tienda/item%d.png", ASSETS_PATH, sel + 1);
                volver_p = P_TIENDA;
                ir_pantalla(P_VER);
            } else {
                strcpy(aviso, "Te faltan corazones");
            }
            break;
        default: break;
    }
}

static void update_juego(void) {
    if (pad_trig[0] & PAD_START) { ir_pantalla(P_MENU); return; }
    if ((pad_trig[0] & (PAD_R1 | PAD_SQUARE)) || (pad_trig[1] & (PAD_R1 | PAD_SQUARE))) {
        intentar_beso();
    }
    if (--tiempo <= 0) {
        empezar_nivel(numero);
        strcpy(mensaje, "Se acabo el tiempo!");
        dura_msg = 120;
        return;
    }
    if (dura_msg > 0) dura_msg--;
    avanzar_nivel(1.2f + numero * 0.15f);

    for (int i = 0; i < MAX_CHISP; i++) {
        if (chispas[i].vida > 0) {
            chispas[i].x += chispas[i].vx;
            chispas[i].y += chispas[i].vy;
            chispas[i].vida--;
        }
    }
    if (tiempo_beso > 0) {
        tiempo_beso--;
        return;
    }

    int todos_meta = 1, perdio = 0, sin_vidas = 0;
    for (int i = 0; i < n_activos; i++) {
        Jugador *j = activos[i];
        int p = (n_activos == 1) ? 0 : (j == &migue ? 0 : 1);
        if (j->invulnerable > 0) j->invulnerable--;
        int dir = ((pad_now[p] & PAD_RIGHT) ? 1 : 0) - ((pad_now[p] & PAD_LEFT) ? 1 : 0);
        int salta = (pad_now[p] & PAD_CROSS) ? 1 : 0;
        mover_jugador(j, dir, salta);

        for (int k = 0; k < n_corazones; k++) {
            if (!corazones[k].active) continue;
            if (rects_hit(j->x, j->y, 40, 76, corazones[k].x, corazones[k].y, corazones[k].w, corazones[k].h)) {
                corazones[k].active = 0;
                save_data.corazones++;
                spawn_chispas(corazones[k].x + 12.0f, corazones[k].y + 12.0f);
            }
        }
        for (int k = 0; k < n_enemigos; k++) {
            if (!enemigos[k].active) continue;
            Rect r = caja_enemigo(&enemigos[k]);
            if (!rects_hit(j->x, j->y, 40, 76, r.x, r.y, r.w, r.h)) continue;
            if (j->vy > 0 && j->y + 76.0f < r.y + 20.0f) {
                enemigos[k].active = 0;
                j->vy = -11.0f;
                spawn_chispas(r.x + 20.0f, r.y + 15.0f);
            } else if (j->invulnerable == 0) {
                j->vidas--;
                j->invulnerable = 90;
                j->vy = -8.0f;
            }
        }
        int herido = 0;
        for (int k = 0; k < n_pinchos; k++) {
            if (rects_hit(j->x, j->y, 40, 76, pinchos[k].x, pinchos[k].y, pinchos[k].w, pinchos[k].h)) herido = 1;
        }
        for (int k = 0; k < n_controles; k++) {
            if (j->x >= controles[k] && controles[k] > punto) punto = controles[k];
        }
        if (j->y > 560.0f || herido) {
            if (j->y > 560.0f || j->invulnerable == 0) j->vidas--;
            perdio = 1;
        }
        if (j->vidas <= 0) sin_vidas = 1;
        if (j->x <= nivel_largo - 200) todos_meta = 0;
    }

    if (sin_vidas) {
        empezar_nivel(numero);
        strcpy(mensaje, "Sin vidas! Reiniciando nivel");
        dura_msg = 120;
        return;
    }
    if (perdio) {
        for (int i = 0; i < n_activos; i++) {
            activos[i]->x = (float)(punto + i * 45);
            activos[i]->y = (float)(SUELO_Y - 76);
            activos[i]->vy = 0;
            activos[i]->invulnerable = 90;
        }
    }
    float centro = 0.0f, atras = 99999.0f;
    for (int i = 0; i < n_activos; i++) {
        centro += activos[i]->x;
        if (activos[i]->x < atras) atras = activos[i]->x;
    }
    centro /= n_activos;
    float target = fminf(centro - 460.0f, atras - 20.0f);
    if (target < 0) target = 0;
    if (target > nivel_largo - 960) target = (float)(nivel_largo - 960);
    cam = (int)target;

    for (int i = 0; i < n_activos; i++) {
        if (activos[i]->x > cam + 920) activos[i]->x = (float)(cam + 920);
    }

    if (todos_meta) {
        if (numero + 1 > save_data.superados) {
            save_data.superados = numero + 1;
        }
        guardar_save();
        strcpy(ver_titulo, RECUERDOS[numero]);
        sprintf(ver_img_path, "%s/recuerdos/nivel%d.png", ASSETS_PATH, numero + 1);
        volver_p = (numero == NUM_NIVELES - 1) ? P_MENU : P_MAPA;
        ir_pantalla(P_VER);
    }
}

// ---------- Dibujo ----------
static void draw_rect(float x, float y, float w, float h, u64 col) {
    gsKit_prim_sprite(gsGlobal, x * SX, y * SY, (x + w) * SX, (y + h) * SY, 1, col);
}

static void draw_text(float x, float y, float scale, u64 col, const char *txt) {
    gsKit_fontm_print_scaled(gsGlobal, gsFontM, x * SX, y * SY, 2, scale, col, txt);
}

static void draw_corazon(float x, float y, float s, u64 col) {
    draw_rect(x, y, s, s * 0.6f, col);
    draw_rect(x + s * 0.2f, y + s * 0.55f, s * 0.6f, s * 0.35f, col);
}

static void draw_tex_fit(GSTEXTURE *t, float x, float y, float w, float h) {
    gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
    u64 neutral = GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00);
    gsKit_prim_sprite_texture(gsGlobal, t,
        x * SX, y * SY, 0.0f, 0.0f,
        (x + w) * SX, (y + h) * SY, (float)t->Width, (float)t->Height,
        0, neutral);
    gsGlobal->PrimAlphaEnable = GS_SETTING_ON;
}

static void draw_jugador_sprite(const Jugador *j, float jx) {
    GSTEXTURE *t = (j == &kate) ? &tex_kate : &tex_migue;
    int has = (j == &kate) ? has_kate : has_migue;
    if (!has) {
        u64 pcol = (j == &migue) ? rgb_col(0x3B82F6, 0x80) : rgb_col(0xEC4899, 0x80);
        draw_rect(jx, j->y, 40, 76, pcol);
        draw_rect(jx + 8, j->y + 12, 24, 18, rgb_col(0xFFE0C8, 0x80));
        return;
    }

    int frame = 0;
    if (j->andando) {
        frame = ((int)(j->paso * 0.12f)) % SPRITE_FRAMES;
    }
    float fw = (float)t->Width / (float)SPRITE_FRAMES;
    float u1 = frame * fw;
    float u2 = u1 + fw;
    if (j->mirandoIzq) {
        float tmp = u1; u1 = u2; u2 = tmp;
    }

    // Dibuja el personaje un poco mas ancho/alto para que se luzca el sprite
    float draw_w = 56.0f;
    float draw_h = 80.0f;
    float draw_x = jx - (draw_w - 40.0f) * 0.5f;
    float draw_y = j->y - (draw_h - 76.0f);

   gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
    gsKit_set_test(gsGlobal, GS_ATEST_OFF);

    u64 neutral = GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x00);
    gsKit_prim_sprite_texture(gsGlobal, t,
        draw_x * SX, draw_y * SY, u1, 0.0f,
        (draw_x + draw_w) * SX, (draw_y + draw_h) * SY, u2, (float)t->Height,
        1, neutral);

    gsGlobal->PrimAlphaEnable = GS_SETTING_ON;
}
static void render_juego(void) {
    const InfoNivel *info = &NIVELES[numero];
    // 1. Cielo degradado
    gsKit_prim_quad_gouraud(gsGlobal,
        0,     0,
        SCR_W, 0,
        0,     SCR_H,
        SCR_W, SCR_H,
        0,
        rgb_col(info->cieloArriba, 0x80), rgb_col(info->cieloArriba, 0x80),
        rgb_col(info->cieloAbajo,  0x80), rgb_col(info->cieloAbajo,  0x80));

    // 2. Sol con halo suave (fijo en la esquina derecha)
    draw_rect(708, 52, 104, 104, rgb_col(0xFFF3B0, 0x26));
    draw_rect(718, 62, 84,  84,  rgb_col(0xFDE68A, 0x55));
    draw_rect(728, 72, 64,  64,  rgb_col(0xFCD34D, 0x7A));

    // 3. Nubes suaves (parallax lento)
    for (int i = 0; i < 8; i++) {
        float nx = (float)((i * 230) - (int)(cam * 0.2f));
        while (nx < -140) nx += 1840;
        while (nx > 1050) nx -= 1840;
        float ny = (float)(75 + (i % 3) * 48);
        u64 ncol = GS_SETREG_RGBAQ(255, 255, 255, 0x60, 0);
        draw_rect(nx + 20, ny,      56, 22, ncol);
        draw_rect(nx,      ny + 14, 96, 20, ncol);
    }

    // 4. Montanas / colinas al fondo (parallax)
    for (int i = 0; i < 6; i++) {
        float hx = (float)((i * 280) - (int)(cam * 0.15f));
        while (hx < -320) hx += 1680;
        while (hx > 1100) hx -= 1680;
        u64 hcol = rgb_col(0x8FB996, 0x45);
        draw_rect(hx,      365, 260, 90, hcol);
        draw_rect(hx + 30, 342, 200, 25, hcol);
        draw_rect(hx + 70, 326, 120, 18, hcol);
    }

    // 5. Arboles con tronco, copa y brillo
    for (int i = 0; i < 12; i++) {
        float tx = (float)((i * 190 + 40) - (int)(cam * 0.6f));
        if (tx < -100 || tx > 1020) continue;
        // Tronco
        draw_rect(tx + 34, 348, 12, SUELO_Y - 348, rgb_col(0x7C4D3A, 0x80));
        draw_rect(tx + 34, 348, 4,  SUELO_Y - 348, rgb_col(0x9C6644, 0x80));
        // Copa verde + sombra + brillo
        draw_rect(tx + 8,  298, 64, 52, rgb_col(0x3D9970, 0x80));
        draw_rect(tx + 18, 286, 44, 14, rgb_col(0x3D9970, 0x80));
        draw_rect(tx + 14, 304, 52, 34, rgb_col(0x52B788, 0x80));
        draw_rect(tx + 22, 294, 24, 12, rgb_col(0x74C69D, 0x80));
    }

    // 6. Controles / banderines
    for (int i = 0; i < n_controles; i++) {
        float cx = (float)(controles[i] - cam);
        if (cx < -60 || cx > 1000) continue;
        draw_rect(cx + 28, 385, 4, 65, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0));
        u64 flag_col = (controles[i] <= punto) ? rgb_col(0xFF5D8F, 0x80) : rgb_col(0x9A9AB0, 0x80);
        draw_rect(cx + 32, 385, 28, 20, flag_col);
    }

    // 7. Solidos (pasto verde con tierra texturizada)
    for (int i = 0; i < n_solidos; i++) {
        Rect *r = &solidos[i];
        float rx = (float)(r->x - cam);
        if (rx + r->w < 0 || rx > 960) continue;
        if (r->y == SUELO_Y) {
            // Tierra
            draw_rect(rx, (float)r->y + 14, (float)r->w, 80, rgb_col(0x7F5E5B, 0x80));
            draw_rect(rx, (float)r->y + 14, (float)r->w, 6,  rgb_col(0x5E4240, 0x80));
            // Piedritas / textura
            draw_rect(rx + 10, (float)r->y + 34, 6, 4, rgb_col(0xA48784, 0x80));
            draw_rect(rx + 36, (float)r->y + 48, 5, 4, rgb_col(0xA48784, 0x80));
            draw_rect(rx + 22, (float)r->y + 64, 7, 4, rgb_col(0x694A47, 0x80));
            // Pasto verde con brillo arriba
            draw_rect(rx, (float)r->y,     (float)r->w, 16, rgb_col(0x7CB368, 0x80));
            draw_rect(rx, (float)r->y,     (float)r->w, 5,  rgb_col(0xA8D58D, 0x80));
        } else {
            // Bloques con relieve
            draw_rect(rx, (float)r->y,     (float)r->w, (float)r->h, rgb_col(0xC9825B, 0x80));
            draw_rect(rx, (float)r->y,     (float)r->w, 6,           rgb_col(0xE8A87C, 0x80));
            draw_rect(rx, (float)r->y + r->h - 6, (float)r->w, 6,    rgb_col(0x9E5E3E, 0x80));
        }
    }

    // 8. Plataformas
    for (int i = 0; i < n_plat; i++) {
        float rx = (float)(plataformas[i].x - cam);
        if (rx + plataformas[i].w < 0 || rx > 960) continue;
        float ry = (float)plataformas[i].y;
        draw_rect(rx, ry,      (float)plataformas[i].w, (float)plataformas[i].h, rgb_col(0xE6B87D, 0x80));
        draw_rect(rx, ry,      (float)plataformas[i].w, 5,                       rgb_col(0xF8D9A0, 0x80));
        draw_rect(rx, ry + 11, (float)plataformas[i].w, 5,                       rgb_col(0xB8874E, 0x80));
    }
    for (int i = 0; i < n_moviles; i++) {
        float rx = (float)(moviles[i].x - cam);
        float ry = (float)moviles[i].y;
        draw_rect(rx, ry,      (float)moviles[i].w, (float)moviles[i].h, rgb_col(0x9F8CE8, 0x80));
        draw_rect(rx, ry,      (float)moviles[i].w, 5,                   rgb_col(0xCEC2FA, 0x80));
        draw_rect(rx, ry + 11, (float)moviles[i].w, 5,                   rgb_col(0x7664BA, 0x80));
    }

    // 9. Pinchos
    for (int i = 0; i < n_pinchos; i++) {
        float rx = (float)(pinchos[i].x - cam);
        if (rx + 40 < 0 || rx > 960) continue;
        float ry = (float)pinchos[i].y;
        draw_rect(rx,      ry + 12, 40, 8, rgb_col(0xCBD5E1, 0x80));
        draw_rect(rx + 4,  ry + 4,  8,  8, rgb_col(0xE2E8F0, 0x80));
        draw_rect(rx + 16, ry,      8, 12, rgb_col(0xF1F5F9, 0x80));
        draw_rect(rx + 28, ry + 4,  8,  8, rgb_col(0xE2E8F0, 0x80));
    }

    // 10. Corazones
    for (int i = 0; i < n_corazones; i++) {
        if (!corazones[i].active) continue;
        float rx = (float)(corazones[i].x - cam);
        if (rx + 24 < 0 || rx > 960) continue;
        draw_corazon(rx, (float)corazones[i].y, 22, rgb_col(0xFF5D8F, 0x80));
    }

    // 11. Enemigos detallados (ojos, cejas, paticas / alitas)
    for (int i = 0; i < n_enemigos; i++) {
        if (!enemigos[i].active) continue;
        Rect r = caja_enemigo(&enemigos[i]);
        float rx = (float)(r.x - cam);
        if (rx + r.w < 0 || rx > 960) continue;
        float ry = (float)r.y;
        u64 ecol = (enemigos[i].tipo == 1) ? rgb_col(0xC2577A, 0x80) : rgb_col(0x5B6EAE, 0x80);
        u64 eosc = (enemigos[i].tipo == 1) ? rgb_col(0x8F3654, 0x80) : rgb_col(0x3E4E82, 0x80);
        // Cuerpo y borde oscuro
        draw_rect(rx,     ry + 4,  (float)r.w,     (float)r.h - 8, ecol);
        draw_rect(rx + 4, ry,      (float)r.w - 8, (float)r.h - 4, ecol);
        // Alitas para voladores o paticas/orejas para los del suelo
        if (enemigos[i].tipo == 1) {
            draw_rect(rx - 8,      ry + 6, 8, 10, eosc);
            draw_rect(rx + r.w,    ry + 6, 8, 10, eosc);
        } else {
            draw_rect(rx + 4,  ry - 4, 8, 6, eosc);
            draw_rect(rx + 28, ry - 4, 8, 6, eosc);
            draw_rect(rx + 6,  ry + r.h - 4, 10, 4, eosc);
            draw_rect(rx + 24, ry + r.h - 4, 10, 4, eosc);
        }
        // Ojos blancos, pupilas y cejas
        draw_rect(rx + 7,  ry + 8,  10, 10, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0));
        draw_rect(rx + 23, ry + 8,  10, 10, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0));
        draw_rect(rx + 10, ry + 11, 5,  5,  GS_SETREG_RGBAQ(20,  20,  30,  0x80, 0));
        draw_rect(rx + 25, ry + 11, 5,  5,  GS_SETREG_RGBAQ(20,  20,  30,  0x80, 0));
        draw_rect(rx + 6,  ry + 6,  11, 3,  eosc);
        draw_rect(rx + 23, ry + 6,  11, 3,  eosc);
    }

    // 12. Meta
    float mx = (float)(nivel_largo - 150 - cam);
    draw_rect(mx, 330, 6, 120, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0));
    draw_corazon(mx + 6, 330, 42, rgb_col(0xFF5D8F, 0x80));

    // 13. Chispas
    for (int i = 0; i < MAX_CHISP; i++) {
        if (chispas[i].vida > 0) {
            draw_corazon(chispas[i].x - cam, chispas[i].y, 10, rgb_col(0xFF8FB1, 0x80));
        }
    }

    // 14. Jugadores + cajita oscura para el nombre
    for (int i = 0; i < n_activos; i++) {
        Jugador *j = activos[i];
        if (j->invulnerable > 0 && ((j->invulnerable / 6) % 2 == 1)) continue;
        float jx = j->x - cam;
        draw_jugador_sprite(j, jx);
       float nw = (float)strlen(j->nombre) * 20.0f + 24.0f;
        float nx = jx + 20.0f - nw * 0.5f;
        draw_rect(nx, j->y - 32, nw, 24, GS_SETREG_RGBAQ(15, 23, 42, 0x55, 0));
        draw_text(nx + 12, j->y - 27, 0.5f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), j->nombre);
    }

    // HUD (Tiempo movido a x=670 para evitar que se corte en el borde derecho de la TV)
    char buf[64];
    sprintf(buf, "%s", NIVELES[numero].nombre);
    draw_text(400, 18, 0.7f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), buf);
    sprintf(buf, "Tiempo: %ds", (tiempo + 59) / 60);
    draw_text(670, 18, 0.6f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), buf);

    for (int i = 0; i < n_activos; i++) {
        Jugador *j = activos[i];
        float hy = (float)(52 + i * 28);
        draw_rect(14, hy, 200, 22, GS_SETREG_RGBAQ(0, 0, 0, 0x45, 0));
        draw_text(22, hy + 2, 0.5f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), j->nombre);
        for (int v = 0; v < j->vidas; v++) {
            draw_corazon(132.0f + v * 22.0f, hy + 4, 14, rgb_col(0xFF5D8F, 0x80));
        }
    }

    if (tiempo_beso > 0) {
        float bx = (migue.x + kate.x) * 0.5f - cam;
        draw_text(bx - 10, fminf(migue.y, kate.y) - 42, 0.65f, rgb_col(0xFF8FB1, 0x80), "Muak!");
    }

    if (dura_msg > 0) {
        draw_rect(250, 150, 460, 50, GS_SETREG_RGBAQ(0, 0, 0, 0x60, 0));
        draw_text(290, 165, 0.65f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), mensaje);
    }
}

static void render_interfaz(void) {
    if (has_bg) {
        draw_tex_fit(&tex_bg, 0, 0, BASE_W, BASE_H);
    } else {
        gsKit_prim_quad_gouraud(gsGlobal,
            0,     0,
            SCR_W, 0,
            0,     SCR_H,
            SCR_W, SCR_H,
            0,
            rgb_col(0x6C6FB5, 0x80), rgb_col(0x6C6FB5, 0x80),
            rgb_col(0xF5AFC0, 0x80), rgb_col(0xF5AFC0, 0x80));
    }

    if (pantalla == P_VER) {
        draw_text(300, 60, 0.9f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), ver_titulo);
        if (has_ver) {
            draw_tex_fit(&tex_ver, 200, 110, 560, 340);
        } else {
            draw_rect(200, 120, 560, 320, GS_SETREG_RGBAQ(255, 255, 255, 0x60, 0));
            draw_corazon(440, 220, 80, rgb_col(0xFF5D8F, 0x80));
        }
        draw_text(310, 470, 0.6f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), "Presiona X para continuar");
        return;
    }

    const char *titulo = (pantalla == P_MENU) ? "Kate y Migue"
        : (pantalla == P_PERSONAJE) ? "Elige personaje"
        : (pantalla == P_MAPA) ? "Niveles"
        : (pantalla == P_TIENDA) ? "Tienda" : "Album";
    int tx = 480 - ((int)strlen(titulo) * 34) / 2;
    draw_text(tx, 40, 1.0f, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0), titulo);
    int n = num_opciones();
    int paso = (n > 8) ? 34 : 56;
    char buf[96];
    for (int i = 0; i < n; i++) {
        float y = (float)(105 + i * paso);
        u64 bg = (i == sel) ? GS_SETREG_RGBAQ(255, 255, 255, 0x75, 0) : GS_SETREG_RGBAQ(0, 0, 0, 0x35, 0);
        u64 fg = (i == sel) ? rgb_col(0x55407A, 0x80) : GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0);
        draw_rect(240, y, 480, (float)(paso - 6), bg);

        if (pantalla == P_MENU) {
            const char *op[] = {"Modo historia (2 jugadores)", "Un jugador", "Tienda", "Album de recuerdos"};
            strcpy(buf, op[i]);
        } else if (pantalla == P_PERSONAJE) {
            strcpy(buf, i == 0 ? "Migue" : "Kate");
        } else if (pantalla == P_MAPA) {
            if (i <= save_data.superados) sprintf(buf, "%d. %s", i + 1, NIVELES[i].nombre);
            else sprintf(buf, "%d. Bloqueado", i + 1);
        } else if (pantalla == P_ALBUM) {
            if (i < save_data.superados) sprintf(buf, "%d. %s", i + 1, RECUERDOS[i]);
            else sprintf(buf, "%d. Bloqueado", i + 1);
        } else if (pantalla == P_TIENDA) {
            if (save_data.comprado[i]) sprintf(buf, "%s (ver)", TIENDA[i]);
            else sprintf(buf, "%s - %d corazones", TIENDA[i], PRECIOS[i]);
        }
        draw_text(270, y + (paso - 28) * 0.5f, 0.58f, fg, buf);
    }
}

int main(int argc, char *argv[]) {
    SifInitRpc(0);
    init_usb_drivers();
    init_pads();

    gsGlobal = gsKit_init_global();
    gsFontM = gsKit_init_fontm();

    gsGlobal->Mode = GS_MODE_NTSC;
    gsGlobal->Interlace = GS_INTERLACED;
    gsGlobal->Field = GS_FIELD;
    gsGlobal->Width = 640;
    gsGlobal->Height = 448;
    gsGlobal->PSM = GS_PSM_CT24;
    gsGlobal->PSMZ = GS_PSMZ_16S;
    gsGlobal->DoubleBuffering = GS_SETTING_ON;
    gsGlobal->ZBuffering = GS_SETTING_OFF;
    gsGlobal->PrimAlphaEnable = GS_SETTING_ON;

    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);

    gsKit_init_screen(gsGlobal);
    gsKit_fontm_upload(gsGlobal, gsFontM);
    gsKit_mode_switch(gsGlobal, GS_ONESHOT);
    gsKit_set_primalpha(gsGlobal, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);

    // Espera breve para que mass:/ termine de montarse
    sleep(2);
    cargar_save();
    audio_init();

    // Carga permanente de los sprites de Kate y Migue
    has_kate  = load_tex_static(&tex_kate,  ASSETS_PATH "/personajes/kate_sprites.png");
    has_migue = load_tex_static(&tex_migue, ASSETS_PATH "/personajes/migue_sprites.png");
    vram_dynamic_base = gsGlobal->CurrentPointer;

    // Carga inicial de fondo de menu y musica
    actualizar_recursos_pantalla(P_MENU);

    while (1) {
        audio_update();
        read_pads();
        if (pantalla == P_JUEGO) update_juego();
        else update_menu();

        gsKit_mode_switch(gsGlobal, GS_ONESHOT);
        gsKit_queue_reset(gsGlobal->Os_Queue);
        gsKit_clear(gsGlobal, GS_SETREG_RGBAQ(0x00, 0x00, 0x00, 0x80, 0x00));
        if (pantalla == P_JUEGO) render_juego();
        else render_interfaz();

       // Contador de corazones arriba a la izquierda
        char cbuf[32];
        sprintf(cbuf, "%d", save_data.corazones);
        draw_rect(14, 12, 100, 32, GS_SETREG_RGBAQ(0, 0, 0, 0x45, 0));
        draw_corazon(24, 18, 18, rgb_col(0xFF5D8F, 0x80));
        draw_text(58, 16, 0.6f, GS_SETREG_RGBAQ(255, 255, 255, 0x80, 0), cbuf);

        gsKit_queue_exec(gsGlobal);
        gsKit_sync_flip(gsGlobal);
    }
    return 0;
}
