/* SPDX-License-Identifier: MPL-2.0 · Copyright (C) 2026 Kiframe */
/* Motor de sonido del KIFRAME para el FM-1 (versión 2): 10 voces, 16 sonidos, 6 pistas de batería y 3 de notas,
 * 8 patrones, arpegiador, acordes y efectos. No sabe nada de la pantalla: recibe eventos y entrega audio. */
#pragma once
#include <stdint.h>

#define PASOS 16
#define N_VOCES 10
#define N_PATRONES 8
#define N_SONIDOS 16
#define N_KITS 4                        /* variantes de cada pieza de la batería */
#define FREC 44100.0f
#define BPM_MIN 60
#define BPM_MAX 200

enum { P_KICK, P_SNARE, P_CLAP, P_HAT, P_OPEN, P_TOM, N_GOLPES, P_N1 = N_GOLPES, P_N2, P_N3, N_PISTAS };
#define N_NOTAS 3
enum { LFO_FILTRO, LFO_TONO, LFO_VOL, LFO_PAN, N_LFO_DST };
enum { ARP_OFF, ARP_UP, ARP_DOWN, ARP_UPDN, ARP_RAND, N_ARP };
enum { AC_OFF, AC_MAJ, AC_MIN, AC_7, AC_SUS, AC_OCT, AC_KEY, N_ACORDES };
#define N_ESCALAS 7

/* una pista de notas: todo de 0 a 100 salvo lo que es una lista */
typedef struct {
    uint8_t sonido, corte, res, atq, cae, sos, suelta, fenv;
    uint8_t lfo_hz, lfo_amt, lfo_dst, lfo_forma;
    uint8_t acorde, arp, arp_vel, arp_oct;
    uint8_t glide, detune, gate, vol, pan, eco, rev;
} notas_t;
/* una pieza de la batería; tono, largo y pan tienen el centro en 50 */
typedef struct { uint8_t kit, tono, largo, vol, pan, rev; } golpe_t;
/* atributos de un paso: bits 0-1 fuerza (0 = apagado), 2-3 repeticiones menos una, 4-5 probabilidad (100 75 50 25) */
typedef struct { uint8_t a[N_PISTAS][PASOS], n[N_NOTAS][PASOS]; } patron_t;
#define PASO_VEL(a) ((a) & 3u)
#define PASO_REP(a) ((a) >> 2 & 3u)
#define PASO_PROB(a) ((a) >> 4 & 3u)

/* todo lo que se guarda con SAVE (entra en un objeto de la memoria: 3840 bytes como mucho) */
#define TEMA_MAGIA 0x32464B46u          /* "FKF2" */
typedef struct {
    uint32_t magia;
    uint16_t mudas;                     /* un bit por pista */
    uint8_t patron, cadena;             /* el que suena; cadena: un bit por patrón, 0 = repite el mismo */
    uint8_t bpm, swing, escala, raiz;
    uint8_t drive, crush, chorus, pump, eco_t, repite, sala, helado, hold;
    int8_t octava;
    uint16_t orden;                     /* cuál se guardó última: con esa arranca */
    notas_t nt[N_NOTAS];
    golpe_t gp[N_GOLPES];
    patron_t pat[N_PATRONES];
    uint8_t estilo;                     /* STYLE: entra en el relleno del final, las canciones viejas siguen valiendo (0 = FREE) */
} tema_t;
enum { E_LIBRE, E_AMBIENT, E_ACID, E_TECHNO, E_HOUSE, N_ESTILOS };

typedef struct {
    volatile uint8_t sonando, paso, voces, arpeando;
    volatile uint8_t en_cola;           /* patrón que entra en el próximo compás, 255 = ninguno */
    volatile uint32_t golpes;           /* cuenta de negras desde PLAY: el gatito la sigue */
    volatile uint32_t bombos;           /* y cuántas veces sonó el bombo: el gatito salta */
    volatile uint8_t toques[N_PISTAS], altura[N_PISTAS];    /* cuántas veces sonó cada pista y con qué nota: la banda salta */
    volatile uint8_t nivel[N_PISTAS];   /* cuánto suena cada pista, 0..255, para el mezclador */
    volatile float lfo[N_NOTAS];        /* dónde va el LFO de cada pista, -1..1 */
} estado_t;

extern tema_t tema;
extern estado_t estado;
extern const char *const NOMBRE_SONIDO[N_SONIDOS];
extern const char *const NOMBRE_KIT[N_GOLPES][N_KITS];
extern int16_t osci[256];               /* últimas muestras, para el osciloscopio */
extern volatile uint8_t osci_i;
extern volatile uint8_t grabando;       /* REC: el arpegiador también escribe */

void motor_inicio(void);
#define N_DEMOS 8
extern const char *const NOMBRE_DEMO[N_DEMOS];
void tema_demo(tema_t *d, int k);       /* una canción de fábrica; k = -1: vacía, para empezar de cero */
int tema_valido(const tema_t *t);
void poner_sonido(int n, int sonido);   /* n: pista de notas 0..2; trae la envolvente y el filtro de ese sonido */
int en_escala(int nota);                /* la lleva a la nota de la escala más cercana, hacia abajo */
void patron_azar(patron_t *p);          /* según STYLE */
extern const char *const NOMBRE_ESTILO[N_ESTILOS];
void poner_estilo(int e);               /* los sonidos, el BPM y los efectos de ese estilo */
void elegir_patron(int p);              /* parado cambia ya; sonando, en el próximo compás */
/* desde la pantalla: entran en una cola y el audio los toca */
void nota_on(int pista, int nota, int vel);
void nota_off(int pista, int nota);
void tocar_golpe(int pista, int vel);
void pedir_play(int on);
void motor_silencio(void);
/* desde el audio */
void nota_on_audio(int pista, int nota, int vel);
void nota_off_audio(int pista, int nota);
void golpe_audio(int pista, int vel);
void motor_render(int32_t *lr, uint32_t n, float ganancia);
void motor_aligerar(void);              /* el procesador no llega: menos voces por un rato */
extern volatile uint8_t motor_parlante; /* 1: suena por el parlante chico (sin auriculares): sin los graves que no puede mover */
/* para grabar en vivo: en qué paso cae lo que acabás de tocar; lo marca para que no suene dos veces */
int paso_para_grabar(int pista);
