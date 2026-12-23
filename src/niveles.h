#ifndef NIVELES_H
#define NIVELES_H

#define NUM_TRAMOS 10
#define NUM_NIVELES 11

static const char *TRAMOS[NUM_TRAMOS] = {
    /*A*/ "..cc.e...pp..e..",
    /*B*/ "..c  ..b.e.B..  c..",
    /*C*/ "..xx...e.e..xx.cc..",
    /*D*/ "..  o o  ..e..  o o o  ..",
    /*E*/ "...b.B..xx..B.e.b..",
    /*F*/ "..  m  ...  m  ..",
    /*G*/ "..v..c..v..cc.v..",
    /*H*/ "..e.xx.e..  pp  ..x..",
    /*I*/ "..xx..  o o o o  ..ee..",
    /*J*/ "..c.c.c.c.c.c.c.c.c.c.."
};

typedef struct {
    const char *nombre;
    const char *decoracion;
    unsigned int cieloArriba;
    unsigned int cieloAbajo;
    unsigned int monte;
    unsigned int suelo;
    const char *plan;
} InfoNivel;

static const InfoNivel NIVELES[NUM_NIVELES] = {
    {"Nivel 1", "arbol",    0x8187BD, 0xF5BBC4, 0x9C93B5, 0x759B6B, "ABACDA"},
    {"Nivel 2", "palmera",  0x5BC0EB, 0xFFF1C1, 0x3A9BC1, 0xE8C47C, "ACBDAFC"},
    {"Nivel 3", "edificio", 0x0F1033, 0x4A3B78, 0x252553, 0x55566B, "BCEDAGCE"},
    {"Nivel 4", "pino",     0xA8D8C9, 0xEAF4E2, 0x5E8C7A, 0x4F6F45, "CDFBGEAH"},
    {"Nivel 5", "cactus",   0xF29E6D, 0xFCE2A6, 0xC97B5A, 0xD9A05B, "ECHFDGBEC"},
    {"Nivel 6", "flor",     0x9ED8F6, 0xFDE4EF, 0x8CBF8E, 0x6FAE5C, "HDEFGCIBE"},
    {"Nivel 7", "nieve",    0x7D9CC0, 0xE6F0FA, 0x9FB4D0, 0xC9D8EA, "FHGEICDHF"},
    {"Nivel 8", "farol",    0x6D5A9C, 0xF7B7A3, 0x8E6F9E, 0x8A7F8D, "IEHFGCIDHE"},
    {"Nivel 9", "estrella", 0x05071F, 0x243B6B, 0x1B2A4A, 0x3D4F6B, "GIFHECFIGH"},
    {"Nivel 10","petalo",   0xF7A8B8, 0xFFE8D6, 0xD49AB0, 0x8FB07A, "HIFEGHIFCEIH"},
    {"Nivel 11 (final)", "boda", 0xBFD7F5, 0xFFF4F0, 0xE7C6D5, 0x9CBF8B, "JJ"}
};

#endif
