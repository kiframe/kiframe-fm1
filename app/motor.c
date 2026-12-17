/* SPDX-License-Identifier: MPL-2.0 · Copyright (C) 2026 Kiframe */
/* Motor de sonido. Las ondas, la batería, las escalas y los efectos salen del synth de kiframe.xyz (juegos.js); aquí
 * cada muestra se calcula a mano, en float y sin libm. */
#include "motor.h"
#include "plat.h"
#include "fastmath.h"

#define TROZO 32u                       /* los parámetros se recalculan cada 32 muestras (0,7 ms) */
#define TICS 12                         /* por paso: alcanza para repetir 2, 3 y 4 veces y para tresillos */
#define ECO_MAX 33280u                  /* 0,75 s */
#define CHO_MAX 2048u
#define N_LINEAS 8

/* -------------------------------------------------------------- sonidos --- */
enum { SIERRA, CUADRADA, TRIANGULO, SENO, SUPER, FM, CAMPANA, ORGANO, RUIDO, PULSO, VOZ };
typedef struct {
    uint8_t onda;
    int8_t oct;
    float nivel;
    float razon, indice;                /* FM: la moduladora y cuánto modula */
    uint8_t corte, res, atq, cae, sos, suelta, fenv, detune, gate, eco, rev;
} sonido_t;

const char *const NOMBRE_SONIDO[N_SONIDOS] = {"LEAD", "BASS", "PAD", "PLUCK", "ACID", "SUPER", "BELL", "ORGAN",
                                              "STRINGS", "VOICE", "KEYS", "RUBBER", "GLASS", "AIR", "CHIP", "DEEP"};
static const sonido_t SONIDOS[N_SONIDOS] = {
    /* onda    oct nivel raz  ind  corte res atq cae sos sol fenv det gate eco rev */
    {SIERRA,    0, .299f, 0,   0,    62, 25, 29, 75, 55, 53,  0, 30, 60, 25, 15},
    {CUADRADA, -1, .227f, 0,   0,    43, 25, 20, 70, 60, 42,  0, 30, 60,  0,  0},
    {TRIANGULO, 0, .178f, 0,   0,    67, 10, 69, 77, 85, 79,  0, 30, 92, 15, 35},
    {SENO,      1, .605f, 0,   0,    80, 10,  9, 73,  0, 58,  0, 30, 60, 30, 20},
    {SIERRA,   -1, .459f, 0,   0,    26, 78,  8, 62, 30, 36, 55,  0, 45, 10,  5},
    {SUPER,     0, .118f, 0,   0,    72, 10, 24, 80, 80, 62,  0, 60, 70, 20, 30},
    {CAMPANA,   1, .337f, 0,   0,    95,  0,  0, 88,  0, 82,  0,  0, 60, 25, 40},
    {ORGANO,    0, .164f, 0,   0,    78,  5, 14, 60, 90, 40,  0,  0, 80,  5, 25},
    {SIERRA,    0, .195f, 0,   0,    56,  8, 62, 80, 85, 72,  8, 55, 92, 10, 45},
    {VOZ,       0, .330f, 0,   0,    74,  5, 55, 80, 85, 66,  0, 40, 92, 15, 45},
    {FM,        0, .318f, 1,  1.3f,  84,  0,  5, 84, 10, 58,  0, 12, 70, 10, 25},
    {FM,       -1, .330f, 1,  2.6f,  70,  5,  5, 66, 35, 44,  0,  0, 55,  0,  5},
    {FM,        1, .220f, 2,  2.2f,  86,  0, 52, 92, 30, 84,  0, 15, 92, 30, 50},
    {RUIDO,     0, 1.055f, 0,   0,    88,  0, 46, 82, 60, 70,  0,  0, 85, 25, 40},
    {PULSO,     0, .135f, 0,   0,    80,  5,  4, 60, 60, 34,  0,  0, 50, 15,  0},
    {SENO,     -1, .420f, 0,   0,    60,  0, 14, 80, 80, 56,  0,  6, 70,  0,  5},
};

/* ------------------------------------------------------------- batería --- */
/* cada pieza es un tono que cae más un soplo de ruido filtrado */
typedef struct {
    float f0, f1, baja, at, dt;         /* tono: de f0 a f1 Hz, con qué velocidad, volumen y duración */
    float duro;                         /* cuánto se satura el tono: le da armónicos que el parlante chico sí mueve */
    float ar, dr, agudo, grave;         /* ruido: volumen, duración, y entre qué frecuencias pasa */
    uint8_t palmas;                     /* tres golpecitos antes de la cola */
} pieza_t;
const char *const NOMBRE_KIT[N_GOLPES][N_KITS] = {
    {"PUNCH", "808", "BOOM", "CLICK"}, {"SNARE", "SNAP", "RIM", "LOFI"}, {"CLAP", "SNAPS", "CRASH", "NOISE"},
    {"HAT", "TICK", "SHAKER", "METAL"}, {"OPEN", "RIDE", "SIZZLE", "SPRAY"}, {"TOM", "CONGA", "ZAP", "BLIP"}};
static const pieza_t PIEZAS[N_GOLPES][N_KITS] = {
    {{300, 46, .022f, .95f, .34f, 2.6f, .30f, .012f, 5000, 900, 0}, {150, 40, .060f, .95f, .95f, 1.9f, .12f, .008f, 5000, 1200, 0},
     {190, 34, .075f, 1.0f, 1.3f, 2.2f, .10f, .010f, 4000, 800, 0}, {520, 70, .016f, .90f, .16f, 2.8f, .45f, .010f, 9000, 1500, 0}},
    {{270, 185, .020f, .42f, .13f, 1.3f, .78f, .19f, 11000, 1200, 0}, {420, 260, .015f, .22f, .06f, 1.2f, .94f, .10f, 6500, 1900, 0},
     {1750, 1680, .010f, .42f, .045f, 2.5f, .13f, .02f, 9000, 2500, 0}, {210, 150, .030f, .46f, .17f, 3.0f, .60f, .24f, 4200, 600, 0}},
    {{0, 0, .01f, 0, .01f, 1, 1.20f, .22f, 3800, 900, 1}, {0, 0, .01f, 0, .01f, 1, 1.07f, .09f, 7000, 2200, 1},
     {0, 0, .01f, 0, .01f, 1, .53f, 1.6f, 10000, 3500, 0}, {0, 0, .01f, 0, .01f, 1, .76f, .45f, 5000, 300, 0}},
    {{0, 0, .01f, 0, .01f, 1, 1.77f, .055f, 10000, 7000, 0}, {0, 0, .01f, 0, .01f, 1, 1.95f, .025f, 10000, 9000, 0},
     {0, 0, .01f, 0, .01f, 1, 1.70f, .11f, 9000, 4200, 0}, {5400, 5200, .01f, .10f, .05f, 5.0f, 1.06f, .06f, 10000, 7500, 0}},
    {{0, 0, .01f, 0, .01f, 1, 1.18f, .34f, 10000, 6500, 0}, {4100, 4080, .01f, .07f, .9f, 4.0f, .56f, .70f, 10000, 7500, 0},
     {0, 0, .01f, 0, .01f, 1, 1.13f, .75f, 10000, 8500, 0}, {0, 0, .01f, 0, .01f, 1, 1.18f, .55f, 8000, 3000, 0}},
    {{230, 110, .070f, .75f, .42f, 1.6f, .08f, .02f, 4000, 800, 0}, {420, 310, .020f, .70f, .20f, 1.3f, .10f, .008f, 6000, 1500, 0},
     {2400, 90, .045f, .55f, .28f, 1.8f, 0, .01f, 5000, 1000, 0}, {880, 880, .010f, .50f, .09f, 1.1f, 0, .01f, 5000, 1000, 0}},
};

tema_t tema;
estado_t estado;
int16_t osci[256];
volatile uint8_t osci_i, grabando;

typedef struct {
    uint8_t viva, etapa, pista, snd;    /* etapa: 0 ataque, 1 caída y sostén, 2 soltar */
    int16_t nota, tecla;                /* tecla: la que la sostiene (en un acorde, varias voces la comparten); -1 = secuencia */
    uint32_t edad;
    int32_t queda;                      /* muestras hasta soltar, -1 = hasta que sueltes la tecla */
    float tono, env, fe, vel, g;        /* tono: nota que suena ahora (con glide); fe: envolvente del filtro */
    float f[5], ic1, ic2, b1, b2, c1, c2;
} voz_t;
static voz_t voz[N_VOCES];
static uint32_t reloj_voz;
static uint32_t limite = N_VOCES, alivio;

typedef struct { float fase, hz, env, envr, l, l2, h1, h2, vel, baja, kt, kr, sube, ult, cola; uint8_t p; uint32_t t; } tambor_t;
#define SIN_CLIC .9945f                 /* lo que queda del golpe anterior se apaga en unos 4 ms, no de un saque */
static tambor_t tam[N_GOLPES];
static float duck;
volatile uint8_t motor_parlante;
static float par_k, par_l1, par_l2, par_r1, par_r2;     /* cuánto de la mezcla del parlante (sin saltos) y sus dos filtros por lado */

static float lfo_f[N_NOTAS], lfo_az[N_NOTAS], gl[N_PISTAS], gr[N_PISTAS], ultimo_tono[N_NOTAS];
static int16_t eco_l[ECO_MAX] PLAT_POOL, eco_r[ECO_MAX] PLAT_POOL;
static float cho[CHO_MAX] PLAT_POOL;
/* la sala: ocho retardos que se mezclan entre sí, a la mitad de la frecuencia */
static const uint16_t LARGO[N_LINEAS] = {1031, 1187, 1361, 1523, 1709, 1907, 2141, 2389}, DIF[2] = {223, 547};
#define SALA_N 13248u
static float sala_m[SALA_N] PLAT_POOL, dif_m[770] PLAT_POOL;
static struct { uint32_t i[N_LINEAS], d[2]; float lp[N_LINEAS], g[N_LINEAS], ent, sl, sr, pl, pr; uint8_t media, tam, hel; } sala;
static uint32_t eco_i, cho_i;
static float cho_f, eco_largo, eco_lp_l, eco_lp_r, eco_rep, k_drive, k_chorus, gan, comp = 1.0f;
static struct { float l, r; uint32_t n; } mant;     /* CRUSH: la última muestra que se sostiene */
static uint32_t azar = 0x1234567u;
static float seno_t[513];

/* secuenciador */
static float hasta_tic;
static uint32_t tic_n;
static uint8_t sub, suena[N_PISTAS];
static volatile uint8_t saltar[N_PISTAS];

/* teclas apretadas, para el arpegiador */
static struct { uint8_t n, pista, sueltas, nota[8], baja[8]; uint32_t cuenta, reloj; } mano;

/* cola de eventos: escribe la pantalla, lee el audio */
typedef struct { uint8_t que, p, a, b; } evento_t;
enum { EV_ON, EV_OFF, EV_GOLPE, EV_PLAY, EV_STOP };
static evento_t cola[64];
static volatile uint32_t cola_w, cola_r;
static volatile uint8_t callar;

static void encolar(uint8_t que, int p, int a, int b)
{
    if (cola_w - cola_r >= 64u)
        return;
    cola[cola_w & 63u] = (evento_t){que, (uint8_t)p, (uint8_t)a, (uint8_t)b};
    __asm__ volatile("" ::: "memory");  /* el evento entero antes que el índice */
    cola_w++;
}
void nota_on(int p, int nota, int vel) { encolar(EV_ON, p, nota, vel); }
void nota_off(int p, int nota) { encolar(EV_OFF, p, nota, 0); }
void tocar_golpe(int p, int vel) { encolar(EV_GOLPE, p, 0, vel); }
void pedir_play(int on) { encolar(on ? EV_PLAY : EV_STOP, 0, 0, 0); }
void motor_silencio(void) { callar = 1; }

/* ------------------------------------------------------------ cuentas --- */
static inline uint32_t dado(void) { azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5; return azar; }
static inline float ruido(void) { return (float)(int32_t)dado() * 4.6566e-10f; }
static inline float seno(float f)       /* f 0..1 */
{
    float x = f * 512.0f;
    int32_t i = (int32_t)x;
    return seno_t[i] + (seno_t[i + 1] - seno_t[i]) * (x - (float)i);
}
static inline float vuelta(float f) { return f - (float)(int32_t)f; }   /* f >= 0 */
/* suaviza los saltos de la sierra y la cuadrada, para que los agudos no chillen (polyBLEP) */
static inline float blep(float f, float inc)
{
    if (f < inc) { f /= inc; return f + f - f * f - 1.0f; }
    if (f > 1.0f - inc) { f = (f - 1.0f) / inc; return f * f + f + f + 1.0f; }
    return 0.0f;
}
static inline float sierra(float f, float inc) { return 2.0f * f - 1.0f - blep(f, inc); }
static inline float pulso(float f, float inc, float w)
{
    float g = f + 1.0f - w; if (g >= 1.0f) g -= 1.0f;
    return (f < w ? 1.0f : -1.0f) + blep(f, inc) - blep(g, inc);
}
static inline float inc_de(float nota) { return fm_minf(440.0f / FREC * fm_exp2f((nota - 69.0f) / 12.0f), .45f); }
static inline float corte_hz(float v) { return 60.0f * fm_exp2f(v * .0838f); }     /* 0..100 → 60 Hz .. 20 kHz */
static inline float caida(float seg) { return fm_expf(-6.9f / (seg * FREC)); }     /* llega a -60 dB en «seg» */
static inline float seg_atq(float v) { return .001f * fm_exp2f(v * .1155f); }      /* 1 ms .. 3 s */
static inline float seg_cae(float v) { return .005f * fm_exp2f(v * .1023f); }      /* 5 ms .. 6 s */
static inline float largo_gate(float v) { return .1f * fm_exp2f(v * .0533f); }     /* 0,1 .. 4 pasos */
static inline float uno(uint8_t v) { return (float)v * .01f; }

/* ------------------------------------------------------------- escalas --- */
static const uint16_t ESCALA[N_ESCALAS] = {0xFFF, 0xAB5, 0x5AD, 0x4A9, 0x4E9, 0x6AD, 0x1A3};   /* un bit por semitono */
static int nota_ok(int n) { return ESCALA[tema.escala] >> ((n - tema.raiz + 120) % 12) & 1; }
int en_escala(int n) { int k = 0; while (!nota_ok(n) && k++ < 12) n--; return n; }

static int acorde(int tipo, int raiz, int *sal)
{
    static const uint8_t A[N_ACORDES][4] = {{0, 0, 0, 0}, {0, 4, 7, 0}, {0, 3, 7, 0}, {0, 4, 7, 10}, {0, 5, 7, 0}, {0, 12, 0, 0}, {0, 0, 0, 0}};
    static const uint8_t CUANTAS[N_ACORDES] = {1, 3, 3, 4, 3, 2, 3};
    int i, n = CUANTAS[tipo];
    if (tipo == AC_KEY) {               /* tríada con las notas de la escala: cada tecla da el acorde que le toca */
        const uint16_t e = tema.escala ? ESCALA[tema.escala] : ESCALA[1];
        int p = raiz, salto = 0;
        sal[0] = raiz;
        for (i = 1; i < 3;) { p++; if (e >> ((p - tema.raiz + 120) % 12) & 1 && ++salto == 2) { sal[i++] = p; salto = 0; } if (p > raiz + 24) break; }
        return i;
    }
    for (i = 0; i < n; i++) sal[i] = raiz + A[tipo][i];
    return n;
}

/* --------------------------------------------------------------- tocar --- */
static void tocar(int t, int nota, float vel, int tecla, int32_t dura)
{
    uint32_t i, mejor = 0, v = 0;
    const notas_t *q = &tema.nt[t];
    if (nota < 0 || nota > 127) return;
    for (i = 0; i < limite; i++) {      /* una libre; si no, la que se está soltando; si no, una de la secuencia; al final, la tecla más vieja */
        uint32_t p = !voz[i].viva ? 0xFFFFFFFFu : (reloj_voz - voz[i].edad) + (voz[i].etapa == 2 ? 0x40000000u : voz[i].tecla < 0 ? 0x20000000u : 0u);
        if (p > mejor) { mejor = p; v = i; }
    }
    voz_t *z = &voz[v];
    if (!z->viva) {                     /* robada: sigue desde donde estaba, sin clic */
        z->env = 0; z->ic1 = z->ic2 = z->b1 = z->b2 = z->c1 = z->c2 = 0;
        for (i = 0; i < 5; i++) z->f[i] = (float)i * .37f - (float)(int)((float)i * .37f);
        if (q->sonido < N_SONIDOS && (SONIDOS[q->sonido].onda == FM || SONIDOS[q->sonido].onda == CAMPANA)) for (i = 0; i < 5; i++) z->f[i] = 0;
    }
    z->viva = 1; z->etapa = 0; z->pista = (uint8_t)t; z->snd = q->sonido;
    z->nota = (int16_t)nota; z->tecla = (int16_t)tecla; z->edad = reloj_voz++; z->queda = dura; z->vel = vel; z->fe = 1.0f;
    z->tono = q->glide && ultimo_tono[t] > 0 ? ultimo_tono[t] : (float)nota;
    ultimo_tono[t] = (float)nota;
    estado.altura[P_N1 + t] = (uint8_t)nota; estado.toques[P_N1 + t]++;
}
static void tocar_acorde(int t, int nota, float vel, int tecla, int32_t dura)
{
    int s[4], i, n = acorde(tema.nt[t].acorde, nota, s);
    for (i = 0; i < n; i++) tocar(t, s[i], i ? vel * .85f : vel, tecla, dura);
}

void golpe_audio(int p, int vel)
{
    tambor_t *d = &tam[p];
    const golpe_t *g = &tema.gp[p];
    const pieza_t *z = &PIEZAS[p][g->kit];
    float tono = fm_exp2f(((float)g->tono - 50.0f) / 50.0f), largo = fm_exp2f(((float)g->largo - 50.0f) / 25.0f);
    d->cola += d->ult; d->ult = 0;      /* si todavía sonaba, el golpe nuevo arranca encima de lo que quedaba: sin clic */
    d->p = g->kit; d->vel = (float)vel / 127.0f; d->t = 0; d->fase = 0;
    d->hz = z->f0 * tono; d->sube = z->f1 * tono;
    d->baja = fm_expf(-1.0f / (z->baja * FREC));
    d->kt = caida(z->dt * largo); d->kr = caida(z->dr * largo);
    d->env = z->at; d->envr = z->ar;
    if (p == P_HAT) tam[P_OPEN].kt = tam[P_OPEN].kr = .9945f;   /* el cerrado corta al abierto, en unos milisegundos */
    estado.toques[p]++;
    if (p == P_KICK) { duck = 1.0f; estado.bombos++; }
}

static float largo_paso(void) { return FREC * 15.0f / (float)(tema.bpm < BPM_MIN ? BPM_MIN : tema.bpm); }
static const float FUERZA[4] = {0, .45f, .74f, 1.0f};

static void disparar(int t, int p)
{
    const patron_t *q = &tema.pat[tema.patron];
    uint8_t a = q->a[t][p];
    if (t < N_GOLPES) golpe_audio(t, (int)(FUERZA[PASO_VEL(a)] * 127.0f));
    else {
        float l = largo_paso() * largo_gate((float)tema.nt[t - P_N1].gate);
        if (PASO_REP(a)) l = fm_minf(l, largo_paso() / (float)(PASO_REP(a) + 1u) * .8f);
        tocar_acorde(t - P_N1, q->n[t - P_N1][p], FUERZA[PASO_VEL(a)] * .9f, -1, (int32_t)l + 1);
    }
}

static void avanzar(void)
{
    int t, p = (estado.paso + 1) % PASOS;
    if (p == 0 && estado.golpes) {      /* empieza otro compás: ¿cambia el patrón? */
        if (estado.en_cola < N_PATRONES) tema.patron = estado.en_cola;
        else if (tema.cadena) {
            int k = tema.patron;
            do k = (k + 1) % N_PATRONES; while (!(tema.cadena >> k & 1));
            tema.patron = (uint8_t)k;
        }
        estado.en_cola = 255;
    }
    estado.paso = (uint8_t)p;
    if (p % 4 == 0) estado.golpes++;
    for (t = 0; t < N_PISTAS; t++) {
        static const uint8_t PROB[4] = {100, 75, 50, 25};
        uint8_t a = tema.pat[tema.patron].a[t][p];
        suena[t] = PASO_VEL(a) && !(tema.mudas >> t & 1) && (PASO_PROB(a) == 0 || dado() % 100u < PROB[PASO_PROB(a)]);
        if (saltar[t]) { saltar[t] = 0; suena[t] = 0; }
        if (suena[t]) disparar(t, p);
    }
}

int paso_para_grabar(int t)
{
    int p = estado.paso;
    if (sub && sub <= TICS / 2) return p;   /* recién pasado: ese paso ya sonó, se escribe ahí (sub es el tic que viene) */
    saltar[t] = 1;
    return (p + 1) % PASOS;
}

/* arpegiador: las teclas apretadas (con su acorde), ordenadas, en una o más octavas */
static const uint8_t ARP_TICS[5] = {24, 16, 12, 8, 6};
static void arpegiar(void)
{
    int lista[40], n = 0, i, j, o, t = mano.pista, s[4], k, idx;
    const notas_t *q = &tema.nt[t];
    for (i = 0; i < mano.n; i++) {
        k = acorde(q->acorde, mano.nota[i], s);
        for (j = 0; j < k && n < 12; j++) {
            int x = s[j], d = n;
            for (o = 0; o < n; o++) if (lista[o] == x) d = -1;
            if (d < 0) continue;
            while (d > 0 && lista[d - 1] > x) { lista[d] = lista[d - 1]; d--; }
            lista[d] = x; n++;
        }
    }
    if (!n) return;
    k = n;
    for (o = 1; o <= q->arp_oct; o++) for (i = 0; i < k; i++) lista[n++] = lista[i] + 12 * o;
    idx = (int)(mano.cuenta++);
    if (q->arp == ARP_UP) idx %= n;
    else if (q->arp == ARP_DOWN) idx = n - 1 - idx % n;
    else if (q->arp == ARP_UPDN) { int c = n > 1 ? 2 * n - 2 : 1; idx %= c; if (idx >= n) idx = c - idx; }
    else idx = (int)(dado() % (uint32_t)n);
    tocar(t, lista[idx], .85f, -1, (int32_t)(largo_paso() * (float)ARP_TICS[q->arp_vel] / (float)TICS * fm_minf(largo_gate((float)q->gate), 1.5f)) + 1);
    if (grabando && estado.sonando && sub == 0) {
        tema.pat[tema.patron].n[t][estado.paso] = (uint8_t)lista[idx];
        tema.pat[tema.patron].a[t][estado.paso] = 3;
    }
}

static void tic(void)
{
    int t;
    if (estado.sonando) {
        if (sub == 0) avanzar();
        else for (t = 0; t < N_PISTAS; t++) {
            uint32_t r = PASO_REP(tema.pat[tema.patron].a[t][estado.paso]) + 1u;
            if (suena[t] && r > 1u && sub % (TICS / r) == 0) disparar(t, estado.paso);
        }
    }
    if (mano.n && tic_n % ARP_TICS[tema.nt[mano.pista].arp_vel] == 0) arpegiar();
    tic_n++;
    sub = (uint8_t)((sub + 1u) % TICS);
}
static float largo_tic(void)            /* swing: los pasos pares duran más y los impares menos */
{
    float s = estado.sonando ? uno(tema.swing) * .5f : 0.0f;
    return largo_paso() * (estado.paso & 1 ? 1.0f - s : 1.0f + s) / (float)TICS;
}

void nota_on_audio(int t, int nota, int vel)
{
    uint32_t i;
    if (!tema.nt[t].arp) { tocar_acorde(t, nota, (float)vel / 127.0f, nota, -1); return; }
    if (mano.pista != t || (mano.n && mano.sueltas == mano.n)) mano.n = mano.sueltas = 0;   /* HOLD: un acorde nuevo reemplaza al viejo */
    for (i = 0; i < mano.n; i++) if (mano.nota[i] == nota) { if (!mano.baja[i]) { mano.baja[i] = 1; mano.sueltas--; } return; }
    if (mano.n >= 8) return;
    if (!mano.n) { mano.cuenta = 0; if (!estado.sonando) { tic_n = 0; hasta_tic = 0; sub = 0; } }
    mano.pista = (uint8_t)t; mano.nota[mano.n] = (uint8_t)nota; mano.baja[mano.n++] = 1;
}
void nota_off_audio(int t, int nota)
{
    uint32_t i;
    for (i = 0; i < N_VOCES; i++)
        if (voz[i].viva && voz[i].pista == t && voz[i].tecla == nota && voz[i].etapa != 2) voz[i].etapa = 2;
    for (i = 0; i < mano.n; i++)
        if (mano.nota[i] == nota && mano.baja[i]) {
            if (tema.hold) { mano.baja[i] = 0; mano.sueltas++; }
            else { for (mano.n--; i < mano.n; i++) { mano.nota[i] = mano.nota[i + 1]; mano.baja[i] = mano.baja[i + 1]; } }
            return;
        }
}

static void eventos(void)
{
    uint32_t i;
    while (cola_r != cola_w) {
        evento_t e = cola[cola_r & 63u];
        cola_r++;
        if (e.que == EV_ON) nota_on_audio(e.p, e.a, e.b);
        else if (e.que == EV_OFF) nota_off_audio(e.p, e.a);
        else if (e.que == EV_GOLPE) golpe_audio(e.p, e.b);
        else if (e.que == EV_PLAY) {
            estado.golpes = 0; estado.paso = PASOS - 1; sub = 0; tic_n = 0; hasta_tic = 0; estado.sonando = 1;
            for (i = 0; i < N_PISTAS; i++) saltar[i] = 0;
        } else {
            estado.sonando = 0;
            if (estado.en_cola < N_PATRONES) { tema.patron = estado.en_cola; estado.en_cola = 255; }
        }
    }
    if (mano.n && (!tema.nt[mano.pista].arp || (!tema.hold && mano.sueltas))) {   /* se apagó ARP o HOLD */
        uint32_t k = 0;
        for (i = 0; i < mano.n; i++) if (mano.baja[i] && tema.nt[mano.pista].arp) { mano.nota[k] = mano.nota[i]; mano.baja[k++] = 1; }
        mano.n = (uint8_t)k; mano.sueltas = 0;
    }
    estado.arpeando = mano.n != 0;
}

/* ---------------------------------------------------------- una voz --- */
static void voz_onda(voz_t *z, const sonido_t *s, float *x, uint32_t n, float nota, float det, float idx)
{
    uint32_t i, k;
    float inc = inc_de(nota), a, b, *f = z->f;
    switch (s->onda) {
    case SIERRA: case CUADRADA: case TRIANGULO: case SENO:
        a = inc * (1.0f - .0067f * det); b = inc * (1.0f + .0067f * det);   /* dos ondas, una para cada lado: más gordo */
        for (i = 0; i < n; i++) {
            if (s->onda == SIERRA) x[i] = sierra(f[0], a) + sierra(f[1], b);
            else if (s->onda == CUADRADA) x[i] = pulso(f[0], a, .5f) + pulso(f[1], b, .5f);
            else if (s->onda == TRIANGULO) x[i] = 4.0f * (fm_fabsf(f[0] - .5f) + fm_fabsf(f[1] - .5f)) - 2.0f;
            else x[i] = seno(f[0]) + seno(f[1]);
            f[0] += a; if (f[0] >= 1.0f) f[0] -= 1.0f;
            f[1] += b; if (f[1] >= 1.0f) f[1] -= 1.0f;
        }
        break;
    case SUPER:                         /* cinco sierras desafinadas */
        for (i = 0; i < n; i++) x[i] = 0;
        for (k = 0; k < 5; k++) {
            static const float D[5] = {-.018f, -.008f, 0, .008f, .018f};
            float q = f[k];
            a = inc * (1.0f + D[k] * det * 1.2f);
            for (i = 0; i < n; i++) { x[i] += sierra(q, a); q += a; if (q >= 1.0f) q -= 1.0f; }
            f[k] = q;
        }
        break;
    case FM:                            /* una senoidal que mueve a otra; el brillo se apaga con la nota */
        a = inc * (1.0f + .004f * det); b = inc * s->razon;
        for (i = 0; i < n; i++) {
            float m = seno(f[1]) * idx * .16f;
            x[i] = seno(vuelta(f[0] + m + 4.0f)) * 1.4f;
            f[0] += a; if (f[0] >= 1.0f) f[0] -= 1.0f;
            f[1] += b; if (f[1] >= 1.0f) f[1] -= 1.0f;
        }
        break;
    case CAMPANA: case ORGANO: {        /* suma de senos: la campana con parciales que no son múltiplos exactos */
        static const float RC[5] = {1, 2.76f, 5.4f, 8.93f, 0}, AC[5] = {.5f, .32f, .22f, .14f, 0};
        static const float RO[5] = {1, 2, 3, 4, 6}, AO[5] = {.65f, .39f, .21f, .13f, .08f};
        const float *r = s->onda == CAMPANA ? RC : RO, *m = s->onda == CAMPANA ? AC : AO;
        float brillo = 1.0f;
        for (i = 0; i < n; i++) x[i] = 0;
        for (k = 0; k < 5; k++) {
            float q = f[k], g = m[k] * 1.6f * brillo;
            a = inc * r[k];
            if (s->onda == CAMPANA) brillo *= .35f + .65f * z->env;   /* los agudos se apagan antes */
            if (a <= 0 || a > .45f) continue;
            for (i = 0; i < n; i++) { x[i] += seno(q) * g; q += a; if (q >= 1.0f) q -= 1.0f; }
            f[k] = q;
        }
        break; }
    case RUIDO: {                       /* soplido afinado: ruido por un filtro muy angosto */
        float g = fm_tanf(FM_PI * fm_minf(inc, .3f)), q = .055f, a1 = 1.0f / (1.0f + g * (g + q)), a2 = g * a1;
        for (i = 0; i < n; i++) {
            float v3 = ruido() - z->b2, v1 = a1 * z->b1 + a2 * v3, v2 = z->b2 + g * v1;
            z->b1 = 2.0f * v1 - z->b1; z->b2 = 2.0f * v2 - z->b2;
            x[i] = v1 * .42f;
        }
        break; }
    case PULSO:                         /* chip: un pulso que se angosta y se ensancha */
        b = .30f + .16f * seno(f[1]);
        for (i = 0; i < n; i++) { x[i] = pulso(f[0], inc, b) * 1.5f; f[0] += inc; if (f[0] >= 1.0f) f[0] -= 1.0f; }
        f[1] = vuelta(f[1] + .9f * (float)n / FREC);
        break;
    default: {                          /* VOZ: dos sierras por dos formantes, entre la «a» y la «o» */
        float mueve = .5f + .5f * seno(f[2]), g1 = fm_tanf(FM_PI * (480.0f + 260.0f * mueve) / FREC), g2 = fm_tanf(FM_PI * (880.0f + 320.0f * mueve) / FREC);
        float a1 = 1.0f / (1.0f + g1 * (g1 + .16f)), a2 = g1 * a1, c1 = 1.0f / (1.0f + g2 * (g2 + .14f)), c2 = g2 * c1;
        a = inc * (1.0f - .0067f * det); b = inc * (1.0f + .0067f * det);
        for (i = 0; i < n; i++) {
            float e = sierra(f[0], a) + sierra(f[1], b), v3 = e - z->b2, v1 = a1 * z->b1 + a2 * v3, v2 = z->b2 + g1 * v1, w1;
            z->b1 = 2.0f * v1 - z->b1; z->b2 = 2.0f * v2 - z->b2;
            v3 = e - z->c2; w1 = c1 * z->c1 + c2 * v3; v2 = z->c2 + g2 * w1;
            z->c1 = 2.0f * w1 - z->c1; z->c2 = 2.0f * v2 - z->c2;
            x[i] = v1 * .22f + w1 * .13f + e * .05f;
            f[0] += a; if (f[0] >= 1.0f) f[0] -= 1.0f;
            f[1] += b; if (f[1] >= 1.0f) f[1] -= 1.0f;
        }
        f[2] = vuelta(f[2] + .31f * (float)n / FREC);
        break; }
    }
}

static void tocar_voz(voz_t *z, float *d, uint32_t n)
{
    const notas_t *q = &tema.nt[z->pista];
    const sonido_t *s = &SONIDOS[z->snd];
    float x[TROZO], lfo = estado.lfo[z->pista] * uno(q->lfo_amt), nota, fc, k, g0, g1, sos = uno(q->sos), sube, kc, ks, amp = s->nivel * z->vel, res = uno(q->res);
    uint32_t i;
    if (z->queda >= 0 && (z->queda -= (int32_t)n) <= 0) { z->queda = -1; z->etapa = 2; }
    /* tono: glide y vibrato */
    if (q->glide) z->tono += ((float)z->nota - z->tono) * (1.0f - fm_expf(-(float)n / (FREC * (.005f + .25f * uno(q->glide) * uno(q->glide)))));
    else z->tono = (float)z->nota;
    nota = z->tono + (float)(12 * s->oct) + (q->lfo_dst == LFO_TONO ? lfo * lfo * lfo * 12.0f + lfo * .5f : 0.0f);
    voz_onda(z, s, x, n, nota, uno(q->detune), s->indice * (.12f + .88f * z->env * z->env));
    /* envolvente y filtro propios de cada nota */
    sube = 1.0f / (seg_atq((float)q->atq) * FREC); kc = caida(seg_cae((float)q->cae)); ks = caida(seg_cae((float)q->suelta));
    fc = (float)q->corte + (float)q->fenv * .75f * z->fe + (q->lfo_dst == LFO_FILTRO ? lfo * 45.0f : 0.0f) + (nota - 60.0f) * .25f;
    z->fe *= fm_expf(-4.0f * (float)n / (seg_cae((float)q->cae) * FREC));
    g1 = fm_tanf(FM_PI * fm_minf(corte_hz(fm_clampf(fc, 0, 100.0f)), 17000.0f) / FREC);
    if (z->env <= 0) z->g = g1;
    g0 = z->g; z->g = g1; g1 = (g1 - g0) / (float)n;
    k = 2.0f - 1.88f * res; amp *= 1.0f - .35f * res;
    for (i = 0; i < n; i++) {
        float a1, v1, v2, v3;
        if (z->etapa == 0) { z->env += sube; if (z->env >= 1.0f) { z->env = 1.0f; z->etapa = 1; } }
        else if (z->etapa == 1) z->env = sos + (z->env - sos) * kc;
        else z->env *= ks;
        g0 += g1;
        a1 = 1.0f / (1.0f + g0 * (g0 + k));
        v3 = x[i] * z->env - z->ic2; v1 = a1 * (z->ic1 + g0 * v3); v2 = z->ic2 + g0 * v1;
        z->ic1 = 2.0f * v1 - z->ic1; z->ic2 = 2.0f * v2 - z->ic2;
        d[i] += v2 * amp;
    }
    if (z->etapa && z->env < .0005f) z->viva = 0;
}

/* -------------------------------------------------------------- mezcla --- */
static void tambor(int p, float *d, uint32_t n)
{
    tambor_t *t = &tam[p];
    const pieza_t *z = &PIEZAS[p][t->p];
    float ka = 1.0f - fm_expf(-FM_TWO_PI * z->agudo / FREC), kg = 1.0f - fm_expf(-FM_TWO_PI * z->grave / FREC), norma = 1.0f / fm_tanhf(z->duro);
    uint32_t i;
    for (i = 0; i < n; i++) {
        float y = 0, r, x;
        if (t->env > .0004f) {
            t->hz = t->sube + (t->hz - t->sube) * t->baja;
            t->fase += t->hz / FREC; if (t->fase >= 1.0f) t->fase -= 1.0f;
            y = fm_tanhf(seno(t->fase) * z->duro) * norma * t->env;
            t->env *= t->kt;
        }
        if (t->envr > .0004f) {
            float e = t->envr;
            if (z->palmas && t->t < 1300u) e *= 1.0f - (float)(t->t % 430u) * .0021f;   /* palmas: tres golpecitos seguidos */
            r = ruido();
            x = (r + t->l2) * .5f; t->l2 = r;      /* el promedio de dos seguidas apaga lo más agudo: sin chillido metálico */
            t->l += (x - t->l) * ka; r = t->l;
            t->h1 += (r - t->h1) * kg; r -= t->h1;
            t->h2 += (r - t->h2) * kg; r -= t->h2;
            y += r * e;
            if (!z->palmas || t->t >= 860u) t->envr *= t->kr;
        }
        t->t++;
        y = y * t->vel + t->cola; t->cola *= SIN_CLIC;
        d[i] = t->ult = y;
    }
}

static void preparar_sala(void)
{
    int i;
    float seg = .35f * fm_exp2f(uno(tema.sala) * 4.6f);      /* de 0,35 a 8,5 s */
    sala.tam = tema.sala; sala.hel = tema.helado;
    for (i = 0; i < N_LINEAS; i++) sala.g[i] = tema.helado ? 1.0f : fm_expf(-6.9f * (float)LARGO[i] / (seg * FREC * .5f));
}
/* una muestra de la sala (cada dos del audio) */
static void sala_paso(float x)
{
    uint32_t k, base = 0;
    float o[N_LINEAS], s = 0;
    x = tema.helado ? 0.0f : x + 1e-12f;
    for (k = 0; k < 2; k++) {           /* dos difusores: el golpe entra ya desparramado */
        float *m = &dif_m[k ? DIF[0] : 0], v = m[sala.d[k]], w = x + v * .62f;
        m[sala.d[k]] = w; x = v - w * .62f;
        if (++sala.d[k] >= DIF[k]) sala.d[k] = 0;
    }
    for (k = 0; k < N_LINEAS; k++) {
        float v = sala_m[base + sala.i[k]];
        if (!tema.helado) { sala.lp[k] += (v - sala.lp[k]) * .62f; v = sala.lp[k]; }
        o[k] = v * sala.g[k]; s += o[k]; base += LARGO[k];
    }
    s *= 2.0f / (float)N_LINEAS;
    for (base = 0, k = 0; k < N_LINEAS; k++) {
        sala_m[base + sala.i[k]] = o[k] - s + (k & 1u ? -x : x);
        if (++sala.i[k] >= LARGO[k]) sala.i[k] = 0;
        base += LARGO[k];
    }
    sala.pl = sala.sl; sala.pr = sala.sr;
    sala.sl = (o[0] - o[2] + o[4] - o[6]) * .5f; sala.sr = (o[1] - o[3] + o[5] - o[7]) * .5f;
}

/* un trozo de hasta 32 muestras */
static void trozo(int32_t *lr, uint32_t n, float ganancia)
{
    static const float ECO_PASOS[5] = {1, 2, 3, 4, 6};
    float nl[TROZO], nr[TROZO], bl[TROZO], br[TROZO], ee[TROZO], se[TROZO], d[TROZO], inv = 1.0f / (float)n, pico = 0;
    uint32_t i, vivas = 0, v;
    int t;
    for (i = 0; i < n; i++) nl[i] = nr[i] = bl[i] = br[i] = ee[i] = se[i] = 0;
    for (t = 0; t < N_PISTAS; t++) {
        int es_nota = t >= P_N1, activa = 0;
        float vol, pan, a, b, pa, pb, m = 0, env_e = 0, env_r;
        for (i = 0; i < n; i++) d[i] = 0;
        if (es_nota) {
            const notas_t *q = &tema.nt[t - P_N1];
            float f = lfo_f[t - P_N1] + .1f * fm_exp2f(uno(q->lfo_hz) * 6.9f) * (float)n / FREC, l;   /* 0,1 .. 12 Hz */
            if (f >= 1.0f) { f -= 1.0f; lfo_az[t - P_N1] = ruido(); }
            lfo_f[t - P_N1] = f;
            l = q->lfo_forma == 0 ? seno(f) : q->lfo_forma == 1 ? 1.0f - 4.0f * fm_fabsf(f - .5f) : q->lfo_forma == 2 ? (f < .5f ? 1.0f : -1.0f) : lfo_az[t - P_N1];
            estado.lfo[t - P_N1] = l;
            for (v = 0; v < N_VOCES; v++)
                if (voz[v].viva && voz[v].pista == t - P_N1) { tocar_voz(&voz[v], d, n); vivas++; activa = 1; }
            l *= uno(q->lfo_amt);
            vol = uno(q->vol) * 1.25f * (q->lfo_dst == LFO_VOL ? 1.0f - (.5f - .5f * l) * uno(q->lfo_amt) : 1.0f);
            pan = uno(q->pan) + (q->lfo_dst == LFO_PAN ? l * .5f : 0.0f);
            env_e = uno(q->eco) * .85f; env_r = uno(q->rev) * .8f;
        } else {
            const golpe_t *q = &tema.gp[t];
            if (tam[t].env > .0004f || tam[t].envr > .0004f || fm_fabsf(tam[t].cola) > .0004f) { tambor(t, d, n); activa = 1; }
            else tam[t].ult = tam[t].cola = 0;
            vol = uno(q->vol) * 1.25f; pan = uno(q->pan); env_r = uno(q->rev) * .8f;
        }
        pan = fm_clampf(pan, 0, 1.0f);
        a = vol * fm_minf(1.0f, 2.0f - 2.0f * pan); b = vol * fm_minf(1.0f, 2.0f * pan);
        pa = gl[t]; pb = gr[t]; gl[t] = a; gr[t] = b;       /* de un valor al otro en el trozo: sin escalones */
        if (!activa) { estado.nivel[t] = (uint8_t)(estado.nivel[t] * 7u / 8u); continue; }
        a = (a - pa) * inv; b = (b - pb) * inv;
        {
            float *l = es_nota ? nl : bl, *r = es_nota ? nr : br;
            for (i = 0; i < n; i++) {
                float x = d[i], y = fm_fabsf(x), xm;
                pa += a; pb += b;
                l[i] += x * pa; r[i] += x * pb;
                xm = x * (pa + pb) * .5f;
                ee[i] += xm * env_e; se[i] += xm * env_r;
                if (y > m) m = y;
            }
        }
        v = (uint32_t)fm_minf(m * vol * 420.0f, 255.0f);
        estado.nivel[t] = (uint8_t)(v > estado.nivel[t] ? v : (estado.nivel[t] * 15u + v) / 16u);
    }
    estado.voces = (uint8_t)vivas;
    /* DRIVE y CRUSH: solo las notas */
    k_drive += (uno(tema.drive) - k_drive) * .08f;
    if (k_drive > .004f) {
        float g = 1.0f + k_drive * 14.0f, c = 1.0f / (1.0f + k_drive * 3.2f);
        for (i = 0; i < n; i++) { nl[i] = fm_tanhf(nl[i] * g) * c; nr[i] = fm_tanhf(nr[i] * g) * c; }
    }
    if (tema.crush) {                   /* menos muestras y menos escalones: sonido de 8 bits */
        float p = 4.0f + (1.0f - uno(tema.crush)) * 60.0f, q = 1.0f / p;
        uint32_t cada = 1u + tema.crush / 7u;
        for (i = 0; i < n; i++) {
            if (++mant.n >= cada) { mant.n = 0; mant.l = fm_floorf(nl[i] * p + .5f) * q; mant.r = fm_floorf(nr[i] * p + .5f) * q; }
            nl[i] = mant.l; nr[i] = mant.r;
        }
    }
    /* CHORUS: dos copias que se atrasan y se adelantan despacito, una por lado */
    k_chorus += (uno(tema.chorus) - k_chorus) * .08f;
    {
        float p1 = 800.0f + 260.0f * seno(cho_f), p2 = 930.0f - 260.0f * seno(cho_f), w1, w2, f1, f2;
        cho_f = vuelta(cho_f + .7f * (float)n / FREC);
        w1 = 260.0f * (seno(cho_f)) + 800.0f - p1; w2 = 930.0f - 260.0f * seno(cho_f) - p2; w1 *= inv; w2 *= inv;
        for (i = 0; i < n; i++) {
            uint32_t j1 = (uint32_t)p1, j2 = (uint32_t)p2;
            cho[cho_i] = (nl[i] + nr[i]) * .5f;
            f1 = p1 - (float)j1; f2 = p2 - (float)j2;
            if (k_chorus > .004f) {
                float a = cho[(cho_i - j1) & (CHO_MAX - 1u)], b = cho[(cho_i - j2) & (CHO_MAX - 1u)];
                nl[i] += (a + (cho[(cho_i - j1 - 1u) & (CHO_MAX - 1u)] - a) * f1) * k_chorus * .9f;
                nr[i] += (b + (cho[(cho_i - j2 - 1u) & (CHO_MAX - 1u)] - b) * f2) * k_chorus * .9f;
            }
            cho_i = (cho_i + 1u) & (CHO_MAX - 1u); p1 += w1; p2 += w2;
        }
    }
    if (sala.tam != tema.sala || sala.hel != tema.helado) preparar_sala();
    /* eco de lado a lado, sala, PUMP y la salida */
    {
        float largo = largo_paso() * ECO_PASOS[tema.eco_t], rep = uno(tema.repite) * .88f;
        float kd = fm_expf(-1.0f / (largo_paso() * .95f)), pump = uno(tema.pump) * .85f;
        for (i = 0; i < 4u && largo > (float)(ECO_MAX - 4u); i++) largo *= .5f;
        for (i = 0; i < n; i++) {
            float pos, fr, dl, dr, l, r, duckg, en;
            uint32_t j, j2;
            eco_largo += (largo - eco_largo) * .0004f;
            eco_rep += (rep - eco_rep) * .002f;
            pos = (float)eco_i - eco_largo; if (pos < 0) pos += (float)ECO_MAX;
            j = (uint32_t)pos; fr = pos - (float)j; if (j >= ECO_MAX) j -= ECO_MAX;
            j2 = j + 1u < ECO_MAX ? j + 1u : 0u;
            dl = ((float)eco_l[j] + ((float)eco_l[j2] - (float)eco_l[j]) * fr) / 16384.0f;
            dr = ((float)eco_r[j] + ((float)eco_r[j2] - (float)eco_r[j]) * fr) / 16384.0f;
            eco_lp_l += (dl - eco_lp_l) * .45f; eco_lp_r += (dr - eco_lp_r) * .45f;   /* cada vuelta, más oscura */
            eco_l[eco_i] = (int16_t)(fm_clampf(ee[i] + eco_lp_r * eco_rep, -1.95f, 1.95f) * 16384.0f);
            eco_r[eco_i] = (int16_t)(fm_clampf(eco_lp_l * fm_maxf(eco_rep, .35f), -1.95f, 1.95f) * 16384.0f);
            if (++eco_i >= ECO_MAX) eco_i = 0;
            en = se[i] + (dl + dr) * .12f;
            if (sala.media) { sala_paso((sala.ent + en) * .5f); l = (sala.pl + sala.sl) * .5f; r = (sala.pr + sala.sr) * .5f; }
            else { sala.ent = en; l = sala.sl; r = sala.sr; }
            sala.media ^= 1u;
            duck *= kd;
            duckg = 1.0f - pump * (duck > .25f ? (duck - .25f) * 1.333f : 0.0f);
            nl[i] = bl[i] + (nl[i] + dl * .9f + l * .95f) * duckg;
            nr[i] = br[i] + (nr[i] + dr * .9f + r * .95f) * duckg;
            l = fm_fabsf(nl[i]); r = fm_fabsf(nr[i]);
            if (l > pico) pico = l;
            if (r > pico) pico = r;
        }
    }
    /* un compresor suave: todo junto suena pegado y con lugar */
    {
        float quiere = pico > .55f ? .55f / pico : 1.0f, c0 = comp, c1;
        quiere = 1.0f - (1.0f - quiere) * .65f;
        comp += (quiere - comp) * (quiere < comp ? .30f : .004f);
        c1 = (comp - c0) * inv;
        for (i = 0; i < n; i++) {
            float l, r;
            c0 += c1;
            /* parlante: los graves que no puede mover solo lo ensucian. Dos filtros a 150 Hz se los sacan, y 1,5 dB menos le dan aire */
            par_k += ((motor_parlante ? 1.0f : 0.0f) - par_k) * .0005f;
            if (par_k > .001f) {
                const float kp = .02114f;      /* 1 - e^(-2π·150/44100) */
                float hl, hr;
                par_l1 += (nl[i] - par_l1) * kp; hl = nl[i] - par_l1; par_l2 += (hl - par_l2) * kp; hl -= par_l2;
                par_r1 += (nr[i] - par_r1) * kp; hr = nr[i] - par_r1; par_r2 += (hr - par_r2) * kp; hr -= par_r2;
                nl[i] += (hl * .85f - nl[i]) * par_k; nr[i] += (hr * .85f - nr[i]) * par_k;
            }
            gan += (ganancia - gan) * .004f;                                      /* MASTER sin saltos */
            l = fm_tanhf(nl[i] * c0 * 1.05f); r = fm_tanhf(nr[i] * c0 * 1.05f);   /* satura suave, nunca recorta */
            lr[2u * i] = (int32_t)(l * gan * 8000000.0f);
            lr[2u * i + 1u] = (int32_t)(r * gan * 8000000.0f);
            if (!(i & 3u)) { osci[osci_i] = (int16_t)((l + r) * 16000.0f); osci_i++; }
        }
    }
}

void motor_aligerar(void) { if (limite > 4u) limite--; voz[limite].etapa = 2; alivio = 0; }

void motor_render(int32_t *lr, uint32_t n, float ganancia)
{
    uint32_t i;
    if (callar) {
        callar = 0;
        for (i = 0; i < N_VOCES; i++) voz[i].viva = 0;
        for (i = 0; i < N_GOLPES; i++) tam[i].env = tam[i].envr = 0;
        mano.n = mano.sueltas = 0;
        estado.sonando = 0;
    }
    if (limite < N_VOCES && (alivio += n) > 4u * (uint32_t)FREC) { alivio = 0; limite++; }
    eventos();
    while (n) {                         /* los tics caen en su muestra exacta: el trozo se corta ahí */
        uint32_t m = n < TROZO ? n : TROZO;
        if (estado.sonando || mano.n) {
            if (hasta_tic < 1.0f) { tic(); hasta_tic += largo_tic(); }
            if ((float)m > hasta_tic) m = (uint32_t)hasta_tic;
            hasta_tic -= (float)m;
        }
        trozo(lr, m, ganancia);
        lr += 2u * m; n -= m;
    }
}

/* ---------------------------------------------------------------- tema --- */
static void sonido_en(notas_t *q, int s)
{
    const sonido_t *p = &SONIDOS[s];
    q->sonido = (uint8_t)s; q->corte = p->corte; q->res = p->res; q->atq = p->atq; q->cae = p->cae; q->sos = p->sos;
    q->suelta = p->suelta; q->fenv = p->fenv; q->detune = p->detune; q->gate = p->gate; q->eco = p->eco; q->rev = p->rev;
}
void poner_sonido(int t, int s) { sonido_en(&tema.nt[t], s); }
void elegir_patron(int p)
{
    if (estado.sonando) estado.en_cola = (uint8_t)(p == tema.patron ? 255 : p);
    else { tema.patron = (uint8_t)p; estado.en_cola = 255; }
}
/* ---------------------------------------------------------------- STYLE --- */
const char *const NOMBRE_ESTILO[N_ESTILOS] = {"FREE", "AMBIENT", "ACID", "TECHNO", "HOUSE"};
enum { S_LEAD, S_BASS, S_PAD, S_PLUCK, S_ACID, S_SUPER, S_BELL, S_ORGAN, S_STRINGS, S_VOICE, S_KEYS, S_RUBBER, S_GLASS, S_AIR, S_CHIP, S_DEEP };
/* FREE no toca nada; los otros ponen los sonidos de partida, el BPM y los efectos. Los patrones quedan: RANDOM los inventa */
void poner_estilo(int e)
{
    static const uint8_t SON[N_ESTILOS][N_NOTAS] = {{0}, {S_GLASS, S_DEEP, S_AIR}, {S_ACID, S_DEEP, S_PAD}, {S_PLUCK, S_DEEP, S_AIR}, {S_KEYS, S_BASS, S_ORGAN}};
    /*                                       bpm swing escala drive crush chorus pump eco_t repite sala */
    static const uint8_t FX[N_ESTILOS][10] = {{0}, {78, 0, 3, 0, 0, 45, 0, 3, 55, 90}, {128, 8, 2, 40, 0, 0, 10, 2, 30, 20},
                                              {132, 0, 2, 25, 0, 0, 40, 3, 40, 35}, {124, 22, 5, 0, 0, 20, 25, 2, 30, 40}};
    int t;
    if (e <= E_LIBRE || e >= N_ESTILOS) { tema.estilo = E_LIBRE; return; }
    tema.estilo = (uint8_t)e;
    tema.bpm = FX[e][0]; tema.swing = FX[e][1]; tema.escala = FX[e][2]; tema.drive = FX[e][3]; tema.crush = FX[e][4];
    tema.chorus = FX[e][5]; tema.pump = FX[e][6]; tema.eco_t = FX[e][7]; tema.repite = FX[e][8]; tema.sala = FX[e][9]; tema.helado = 0;
    for (t = 0; t < N_NOTAS; t++) {
        notas_t *q = &tema.nt[t];
        sonido_en(q, SON[e][t]);
        q->acorde = AC_OFF; q->arp = ARP_OFF; q->lfo_amt = 0; q->lfo_hz = 55; q->lfo_dst = LFO_FILTRO; q->glide = 0; q->vol = 80; q->pan = 50;
    }
    for (t = 0; t < N_GOLPES; t++) { tema.gp[t].tono = tema.gp[t].largo = tema.gp[t].pan = 50; tema.gp[t].vol = 80; tema.gp[t].rev = t == P_KICK ? 0 : 10; }
    switch (e) {
    case E_AMBIENT:                     /* notas largas que se abren solas, todo lejos */
        tema.nt[1].atq = 40; tema.nt[1].sos = 90; tema.nt[1].suelta = 90;
        tema.nt[2].atq = 70; tema.nt[2].sos = 100; tema.nt[2].suelta = 95; tema.nt[2].acorde = AC_SUS;
        tema.nt[2].lfo_hz = 8; tema.nt[2].lfo_amt = 45; tema.nt[0].rev = 80; tema.nt[0].eco = 50;
        for (t = 0; t < N_GOLPES; t++) { tema.gp[t].vol = 50; tema.gp[t].rev = 60; }
        break;
    case E_ACID:                        /* la 303: resonancia arriba, el filtro cerrado y deslizando */
        tema.nt[0].res = 80; tema.nt[0].fenv = 75; tema.nt[0].corte = 30; tema.nt[0].glide = 35;
        tema.nt[1].vol = 60; tema.nt[2].vol = 40;
        break;
    case E_TECHNO:                      /* bajo que retumba, stabs con eco, un aire que se mueve despacio */
        tema.nt[0].eco = 40; tema.nt[0].rev = 30; tema.nt[2].vol = 50; tema.nt[2].lfo_hz = 12; tema.nt[2].lfo_amt = 35;
        tema.gp[P_KICK].largo = 62;
        break;
    default:                            /* HOUSE: acordes de keys y órgano */
        tema.nt[0].acorde = AC_MIN; tema.nt[0].vol = 70; tema.nt[2].acorde = AC_7; tema.nt[2].vol = 55;
        tema.gp[P_CLAP].rev = 30;
    }
}
static uint8_t paso_de(int vel, int rep, int prob) { return (uint8_t)(vel | rep << 2 | prob << 4); }
static int cien(void) { return (int)(dado() % 100u); }
static int caminar(int n, int paso, int lo, int hi) { n += (int)(dado() % (uint32_t)(2 * paso + 1)) - paso; return n < lo ? lo + 1 : n > hi ? hi - 1 : n; }
/* RANDOM con estilo: la batería de cada género y sus pistas de notas */
static void azar_estilo(patron_t *p, int e)
{
    int t, i, n = 7, r = tema.raiz;
    for (t = 0; t < N_PISTAS; t++) for (i = 0; i < PASOS; i++) p->a[t][i] = 0;
    for (i = 0; i < PASOS; i++) {               /* notas en todos los pasos (las apagadas también: así EDIT tiene de dónde partir) */
        p->n[0][i] = (uint8_t)en_escala(60 + r + 7); p->n[1][i] = (uint8_t)en_escala(36 + r); p->n[2][i] = (uint8_t)en_escala(60 + r);
    }
    if (e == E_AMBIENT) {                       /* casi sin batería: un pulso, aire, y la nota de abajo sosteniendo */
        if (cien() < 60) p->a[P_KICK][0] = paso_de(1, 0, 1);
        for (i = 0; i < PASOS; i++) if (cien() < 12) p->a[P_HAT][i] = paso_de(1, 0, 2);
        if (cien() < 45) p->a[P_OPEN][8 + (int)(dado() % 2u) * 4] = paso_de(1, 0, 1);
        p->a[P_N2][0] = 2; p->a[P_N3][0] = 2;
        if (cien() < 50) { p->a[P_N3][8] = 2; for (i = 8; i < PASOS; i++) p->n[2][i] = (uint8_t)en_escala(60 + r + 5); }
        for (i = 0; i < PASOS; i++) {
            n = caminar(n, 2, 0, 16); p->n[0][i] = (uint8_t)en_escala(72 + r + n);
            if (cien() < 16) p->a[P_N1][i] = paso_de(1 + (int)(dado() % 2u), 0, (int)(dado() % 3u));
        }
    } else if (e == E_ACID) {                   /* cuatro en el piso y la línea de 303: acentos, saltos de octava, repeticiones */
        for (i = 0; i < PASOS; i += 4) p->a[P_KICK][i] = 3;
        for (i = 0; i < PASOS; i++) {
            if (i % 4 == 2) p->a[cien() < 25 ? P_OPEN : P_HAT][i] = 3;
            else if (i % 4 && cien() < 30) p->a[P_HAT][i] = 1;
        }
        if (cien() < 60) { p->a[P_CLAP][4] = 2; p->a[P_CLAP][12] = 2; }
        for (i = 0; i < PASOS; i++) {
            n = caminar(n, 3, 0, 12);
            p->n[0][i] = (uint8_t)en_escala(48 + r + n + (dado() % 5u == 0 ? 12 : 0));
            if (cien() < 72) p->a[P_N1][i] = paso_de(dado() % 3u ? 2 : 3, cien() < 8 ? 1 : 0, 0);
        }
    } else if (e == E_TECHNO) {                 /* bombo firme, hats que corren, bajo que rueda entre los bombos */
        for (i = 0; i < PASOS; i += 4) p->a[P_KICK][i] = 3;
        if (cien() < 20) p->a[P_KICK][14 + (int)(dado() % 2u)] = 1;
        for (i = 0; i < PASOS; i++) {
            if (i % 4 == 2) p->a[P_OPEN][i] = 2;
            else if (cien() < 70) p->a[P_HAT][i] = i % 2 ? 1 : 2;
            if (cien() < 10) p->a[P_TOM][i] = paso_de(1, 0, 2);
            if (i % 4 && cien() < 65) p->a[P_N2][i] = 2;
            if (dado() % 6u == 0) p->n[1][i] = (uint8_t)en_escala(48 + r);
        }
        if (cien() < 60) { p->a[dado() & 1u ? P_CLAP : P_SNARE][4] = 2; p->a[dado() & 1u ? P_CLAP : P_SNARE][12] = 2; }
        { static const uint8_t STAB[5] = {3, 6, 10, 11, 14};
          int nota = en_escala(60 + r + (int)(dado() % 3u) * 3);
          for (i = 0; i < 5; i++) if (cien() < 40) { p->a[P_N1][STAB[i]] = 2; p->n[0][STAB[i]] = (uint8_t)nota; } }
        if (cien() < 60) p->a[P_N3][0] = 1;
    } else {                                    /* HOUSE: bombo en negras, palmas en 2 y 4, hats a contratiempo, bajo sincopado */
        for (i = 0; i < PASOS; i += 4) p->a[P_KICK][i] = 3;
        p->a[P_CLAP][4] = p->a[P_CLAP][12] = 3;
        for (i = 0; i < PASOS; i++) {
            if (i % 4 == 2) p->a[cien() < 40 ? P_OPEN : P_HAT][i] = 3;
            else if (i % 2 && cien() < 25) p->a[P_HAT][i] = 1;
            if (i % 4 && cien() < 8) p->a[P_SNARE][i] = 1;
        }
        { static const uint8_t BAJO[6] = {2, 3, 6, 10, 11, 14}, TECLA[4] = {3, 6, 10, 14};
          for (i = 0; i < 6; i++) if (cien() < 60) {
              p->a[P_N2][BAJO[i]] = cien() < 30 ? 3 : 2;
              p->n[1][BAJO[i]] = (uint8_t)en_escala(36 + r + (dado() % 4u == 0 ? 12 : dado() % 4u == 0 ? 7 : 0));
          }
          n = (int)(dado() % 4u) * 2;
          for (i = 0; i < 4; i++) if (cien() < 55) { p->a[P_N1][TECLA[i]] = 2; p->n[0][TECLA[i]] = (uint8_t)en_escala(60 + r + n); } }
        if (cien() < 40) { p->a[P_N3][0] = 1; p->a[P_N3][8] = 1; }
    }
}
void patron_azar(patron_t *p)
{
    static const uint8_t CHANCE[N_GOLPES][4] = {{95, 8, 30, 12}, {0, 6, 0, 8}, {0, 0, 0, 5}, {35, 60, 85, 60}, {0, 4, 45, 4}, {4, 6, 8, 14}};
    int t, i, n = 5;
    if (tema.estilo > E_LIBRE && tema.estilo < N_ESTILOS) { azar_estilo(p, tema.estilo); return; }
    for (t = 0; t < N_GOLPES; t++)
        for (i = 0; i < PASOS; i++) p->a[t][i] = dado() % 100u < CHANCE[t][i % 4] ? (uint8_t)(i % 4 && dado() % 3u ? 2 : 3) : 0;
    p->a[dado() & 1u ? P_SNARE : P_CLAP][4] = 3; p->a[dado() & 1u ? P_SNARE : P_CLAP][12] = 3;
    if (dado() & 1u) p->a[P_HAT][14] = 2 | 1u << 2;
    for (t = 0; t < N_NOTAS; t++) {
        int base = t == 1 ? 48 : 60, chance = t == 0 ? 38 : t == 1 ? 45 : 0;
        for (i = 0; i < PASOS; i++) {
            n += (int)(dado() % 7u) - 3; if (n < 0) n = 2; if (n > 14) n = 10;
            p->n[t][i] = (uint8_t)en_escala(base + tema.raiz + n);
            p->a[t][i] = (int)(dado() % 100u) < chance || (t == 1 && i == 0) ? (uint8_t)(dado() % 4u ? 3 : 2) : 0;
            if (t == 2 && i % 8 == 0) p->a[t][i] = 2;
        }
    }
}
/* de un renglón como "3..2 ....": la fuerza de cada paso */
static void renglon(patron_t *p, int t, const char *s)
{
    int i = 0;
    for (; *s && i < PASOS; s++) if (*s != ' ') p->a[t][i++] = *s == '.' ? 0 : (uint8_t)(*s - '0');
}
static void demo_house(tema_t *d)
{
    static const uint8_t BAJO[PASOS] = {60, 60, 60, 63, 60, 60, 67, 60, 65, 60, 60, 63, 60, 60, 70, 60};
    static const uint8_t MEL[PASOS] = {72, 72, 75, 72, 79, 72, 77, 75, 72, 72, 70, 72, 67, 72, 70, 72};
    static const uint8_t ACO[4] = {60, 56, 63, 58};
    int i, t, k;
    uint8_t *b = (uint8_t *)d;
    for (i = 0; i < (int)sizeof *d; i++) b[i] = 0;
    d->magia = TEMA_MAGIA;
    d->bpm = 112; d->repite = 35; d->eco_t = 2; d->sala = 45; d->chorus = 15; d->pump = 20;
    sonido_en(&d->nt[0], 0); sonido_en(&d->nt[1], 1); sonido_en(&d->nt[2], 2);
    for (t = 0; t < N_NOTAS; t++) { d->nt[t].vol = 80; d->nt[t].lfo_hz = 55; d->nt[t].arp_vel = 2; }
    d->nt[0].pan = 50; d->nt[1].pan = 50; d->nt[2].pan = 50; d->nt[2].acorde = AC_MIN; d->nt[2].vol = 66;
    for (t = 0; t < N_GOLPES; t++) d->gp[t] = (golpe_t){0, 50, 50, 80, 50, (uint8_t)(t == P_KICK ? 0 : 10)};
    d->gp[P_HAT].pan = 60; d->gp[P_OPEN].pan = 40; d->gp[P_TOM].pan = 35; d->gp[P_CLAP].rev = 30; d->gp[P_HAT].vol = 70; d->gp[P_OPEN].vol = 66;
    for (k = 0; k < N_PATRONES; k++)
        for (i = 0; i < PASOS; i++) { d->pat[k].n[0][i] = MEL[i]; d->pat[k].n[1][i] = BAJO[i]; d->pat[k].n[2][i] = ACO[i / 4]; }
    /* A: el mismo patrón con el que arranca el synth web */
    renglon(&d->pat[0], P_KICK, "3...3...3...3..."); renglon(&d->pat[0], P_SNARE, "....3.......3..."); renglon(&d->pat[0], P_HAT, ".231.231.231.231");
    renglon(&d->pat[0], P_N2, "3..3..3.3..3..3.");
    /* B: entra el pad */
    d->pat[1] = d->pat[0];
    renglon(&d->pat[1], P_CLAP, "....3.......3..2"); renglon(&d->pat[1], P_SNARE, "......1........."); renglon(&d->pat[1], P_OPEN, "..3...3...3...3."); renglon(&d->pat[1], P_N3, "3.......3.......");
    /* C: y la melodía */
    d->pat[2] = d->pat[1];
    renglon(&d->pat[2], P_N1, "3.2.3.23..2.3.2.");
    /* D: el remate, con repeticiones */
    d->pat[3] = d->pat[1];
    renglon(&d->pat[3], P_KICK, "3...3...3.3.3.33"); renglon(&d->pat[3], P_TOM, "..........2.3.3."); renglon(&d->pat[3], P_SNARE, "....3.......3.3.");
    d->pat[3].a[P_SNARE][14] = 2 | 3u << 2; d->pat[3].a[P_HAT][7] = 2 | 2u << 2;
}
/* notas de un renglón: una por paso, o una cada «cada» pasos */
static void notas(patron_t *p, int t, const uint8_t *n, int cada) { int i; for (i = 0; i < PASOS; i++) p->n[t][i] = n[i / cada]; }
static void vaciar(tema_t *d) { int k, t, i; for (k = 0; k < N_PATRONES; k++) for (t = 0; t < N_PISTAS; t++) for (i = 0; i < PASOS; i++) d->pat[k].a[t][i] = 0; }

const char *const NOMBRE_DEMO[N_DEMOS] = {"GATITO", "HOUSE", "ACID", "LOFI", "DREAM", "RANA", "TECHNO", "JINGLE"};
/* con qué estilo abre cada una: RANDOM inventa de ese género (los sonidos son los de la canción) */
static const uint8_t ESTILO_DEMO[N_DEMOS] = {E_LIBRE, E_HOUSE, E_ACID, E_LIBRE, E_AMBIENT, E_LIBRE, E_TECHNO, E_LIBRE};
void tema_demo(tema_t *d, int k)
{
    int i;
    demo_house(d);
    d->estilo = k >= 0 && k < N_DEMOS ? ESTILO_DEMO[k] : E_LIBRE;
    if (k == 1) return;
    vaciar(d);
    if (k == 0) {                       /* GATITO: ocho compases, La menor - Fa - Do - Sol dos veces; primero entra la base, después la melodía */
        static const uint8_t RA[4] = {57, 53, 60, 55};
        static const uint8_t ME[4][16] = {{76, 76, 76, 76, 76, 74, 74, 72, 72, 72, 69, 69, 72, 72, 74, 74}, {72, 72, 72, 72, 72, 69, 69, 72, 72, 72, 74, 74, 76, 76, 76, 76},
                                          {79, 79, 79, 79, 79, 76, 76, 74, 74, 74, 72, 72, 74, 74, 76, 76}, {74, 74, 74, 74, 74, 71, 71, 74, 74, 74, 76, 74, 71, 71, 74, 74}};
        static const char *const RI[4] = {"3..3.2.3..2.3.2.", "3..3.2.3..2.3...", "3..3.2.3..2.3.2.", "3..3.2.3..232.3."};
        d->bpm = 118; d->escala = 2; d->raiz = 9; d->pump = 48; d->chorus = 28; d->cadena = 255; d->sala = 52; d->repite = 42; d->eco_t = 2;
        sonido_en(&d->nt[0], 3); d->nt[0].vol = 84; d->nt[0].eco = 42; d->nt[0].rev = 32; d->nt[0].cae = 80;
        sonido_en(&d->nt[1], 11); d->nt[1].vol = 80; d->nt[1].glide = 12;
        sonido_en(&d->nt[2], 5); d->nt[2].acorde = AC_KEY; d->nt[2].vol = 66; d->nt[2].gate = 52; d->nt[2].rev = 45;
        d->nt[2].lfo_dst = LFO_FILTRO; d->nt[2].lfo_hz = 2; d->nt[2].lfo_amt = 30;
        for (i = 0; i < 8; i++) {
            patron_t *p = &d->pat[i];
            int r = RA[i % 4], s;
            for (s = 0; s < PASOS; s++) { p->n[1][s] = (uint8_t)(s == 6 || s == 14 ? r + 12 : r); p->n[2][s] = (uint8_t)(r + (r < 57 ? 12 : 0)); }
            notas(p, 0, ME[i % 4], 1);
            renglon(p, P_KICK, i == 7 ? "3...3...3...3.23" : "3...3...3...3..."); renglon(p, P_N2, "3..3..2.3..3..2."); renglon(p, P_HAT, i ? "2.312.312.312.31" : "..3...3...3...3.");
            if (i > 0) renglon(p, P_CLAP, "....3.......3...");
            if (i > 1) renglon(p, P_N3, "3..3..2...3.....");
            if (i > 2) renglon(p, P_OPEN, "..3...3...3...3.");
            if (i > 3) { renglon(p, P_N1, RI[i % 4]); renglon(p, P_SNARE, ".......1.1.....1"); renglon(p, P_TOM, i & 1 ? "..............2." : "......2........."); }
        }
        renglon(&d->pat[3], P_SNARE, "........1.1.2.23"); renglon(&d->pat[3], P_TOM, "............2.33"); d->pat[3].a[P_SNARE][15] = 3 | 2u << 2;
        renglon(&d->pat[7], P_SNARE, ".......1.1..2.23"); d->pat[7].a[P_CLAP][15] = 2 | 2u << 2; renglon(&d->pat[7], P_TOM, "..........2.3.33");
    } else if (k == 2) {                       /* ACID: el bajo manda; el filtro se abre y se cierra solo, despacio */
        static const uint8_t B1[16] = {57, 57, 69, 57, 60, 57, 57, 69, 57, 64, 57, 55, 57, 67, 57, 60}, B2[16] = {57, 69, 57, 60, 57, 57, 72, 57, 55, 57, 67, 57, 64, 57, 69, 67};
        static const uint8_t AC[4] = {57, 57, 53, 55};
        d->bpm = 126; d->drive = 34; d->escala = 2; d->raiz = 9; d->pump = 35; d->cadena = 15; d->sala = 35;
        sonido_en(&d->nt[1], 4); d->nt[1].glide = 28; d->nt[1].lfo_dst = LFO_FILTRO; d->nt[1].lfo_hz = 4; d->nt[1].lfo_amt = 45; d->nt[1].eco = 18;
        sonido_en(&d->nt[2], 5); d->nt[2].acorde = AC_KEY; d->nt[2].vol = 60; d->nt[2].gate = 30; d->nt[2].eco = 40;
        sonido_en(&d->nt[0], 14); d->nt[0].eco = 40;
        for (i = 0; i < 4; i++) {
            patron_t *p = &d->pat[i];
            notas(p, 1, i & 1 ? B2 : B1, 1); notas(p, 2, AC, 4);
            renglon(p, P_N2, i & 1 ? "3323.323.33.2332" : "3.3231.23.33.23."); renglon(p, P_KICK, i == 3 ? "3...3...3...3.33" : "3...3...3...3...");
            renglon(p, P_HAT, "2.212.212.212.21"); renglon(p, P_OPEN, "..3...3...3...3."); renglon(p, P_CLAP, "....3.......3...");
            if (i > 1) renglon(p, P_N3, "..3..3....3..2..");
        }
        d->pat[3].a[P_CLAP][14] = 2 | 3u << 2; renglon(&d->pat[3], P_TOM, "..........2.2.33");
    } else if (k == 3) {                /* LOFI: lento, con swing, piano eléctrico y una campanita lejos */
        static const uint8_t AC[4][2] = {{57, 53}, {60, 55}, {57, 53}, {50, 52}}, BA[4][2] = {{57, 53}, {60, 55}, {57, 53}, {50, 52}};
        static const uint8_t ME[16] = {76, 76, 74, 76, 72, 72, 69, 72, 79, 79, 76, 76, 74, 74, 72, 69};
        d->bpm = 78; d->swing = 46; d->escala = 2; d->raiz = 9; d->crush = 12; d->chorus = 35; d->cadena = 15; d->pump = 30; d->sala = 50; d->eco_t = 3;
        sonido_en(&d->nt[2], 10); d->nt[2].acorde = AC_KEY; d->nt[2].gate = 92; d->nt[2].vol = 78; d->nt[2].corte = 58;
        sonido_en(&d->nt[1], 15); d->nt[1].vol = 84;
        sonido_en(&d->nt[0], 6); d->nt[0].vol = 46; d->nt[0].eco = 45; d->nt[0].rev = 60;
        d->gp[P_KICK].kit = 1; d->gp[P_KICK].largo = 34; d->gp[P_SNARE].kit = 3; d->gp[P_HAT].kit = 2; d->gp[P_HAT].vol = 46; d->gp[P_TOM].kit = 1;
        for (i = 0; i < 4; i++) {
            patron_t *p = &d->pat[i];
            notas(p, 2, AC[i], 8); notas(p, 1, BA[i], 8); notas(p, 0, ME, 1);
            renglon(p, P_N3, "3.....2.3......."); renglon(p, P_N2, "3..2..2.3....2.."); renglon(p, P_N1, i & 1 ? "..2...2.....2..." : "........2.2...1.");
            renglon(p, P_KICK, i & 1 ? "3......3..3....2" : "3......3..3....."); renglon(p, P_SNARE, "....3.......3..1"); renglon(p, P_HAT, "3.2.3.213.2.3.22");
        }
        renglon(&d->pat[3], P_TOM, "..........2..2.2");
    } else if (k == 4) {                /* DREAM: cuerdas, vidrio y mucha sala */
        static const uint8_t AC[4] = {60, 57, 65, 55}; static const uint8_t ME[2][16] = {{60, 64, 67, 71, 72, 71, 67, 64, 60, 64, 67, 71, 76, 71, 67, 64}, {60, 65, 69, 72, 76, 72, 69, 65, 59, 62, 67, 71, 74, 71, 67, 62}};
        d->bpm = 92; d->escala = 1; d->chorus = 55; d->cadena = 15; d->pump = 45; d->sala = 78; d->repite = 50; d->eco_t = 2;
        sonido_en(&d->nt[2], 8); d->nt[2].acorde = AC_KEY; d->nt[2].gate = 100; d->nt[2].vol = 74;
        sonido_en(&d->nt[1], 15); d->nt[1].gate = 100;
        sonido_en(&d->nt[0], 3); d->nt[0].vol = 62; d->nt[0].eco = 50; d->nt[0].rev = 45; d->nt[0].lfo_dst = LFO_PAN; d->nt[0].lfo_hz = 25; d->nt[0].lfo_amt = 60;
        d->gp[P_KICK].kit = 1; d->gp[P_KICK].largo = 40; d->gp[P_SNARE].kit = 2; d->gp[P_SNARE].rev = 45; d->gp[P_HAT].kit = 1; d->gp[P_OPEN].kit = 1; d->gp[P_OPEN].vol = 50;
        for (i = 0; i < 4; i++) {
            patron_t *p = &d->pat[i];
            notas(p, 2, &AC[i], 16); notas(p, 1, &AC[i], 16); notas(p, 0, ME[i > 1], 1);
            renglon(p, P_N3, "3...2...2...2..."); renglon(p, P_N2, "3.......2....."); renglon(p, P_N1, "2.1.2.1.2.1.2.1.");
            renglon(p, P_KICK, "3.......3......."); renglon(p, P_HAT, "..1...1...1...11"); if (i & 1) { renglon(p, P_SNARE, "....2.......2..."); renglon(p, P_OPEN, "..........1....."); }
        }
    } else if (k == 5) {                /* RANA: saltarina, 138, Sol menor. Goma que salta, bajo que rebota en octavas, acordes chip
                                         * a contratiempo. Sol menor - Mi bemol / Si bemol - Fa, dos acordes por patrón */
        static const uint8_t RA[2][2] = {{43, 39}, {46, 41}};
        static const uint8_t ME[4][16] = {{74, 74, 79, 79, 77, 77, 74, 74, 72, 72, 74, 74, 70, 70, 67, 67},
                                          {74, 74, 79, 79, 82, 82, 81, 81, 79, 79, 77, 77, 74, 74, 72, 72},
                                          {67, 67, 70, 70, 72, 72, 70, 70, 74, 74, 77, 77, 79, 79, 74, 74},
                                          {77, 77, 74, 74, 72, 72, 70, 70, 69, 69, 70, 70, 74, 74, 67, 67}};
        static const char *const RI[4] = {"3.23..3.2.3.32..", "3.23..3.3.2.3.2.", "2.3.2.3.3.23..3.", "3.2.3.2.3.3.2.3."};
        d->bpm = 138; d->escala = 2; d->raiz = 7; d->cadena = 255; d->pump = 30; d->drive = 15; d->chorus = 10; d->sala = 30; d->eco_t = 1; d->repite = 25;
        sonido_en(&d->nt[0], 11); d->nt[0].vol = 82; d->nt[0].gate = 45; d->nt[0].glide = 8; d->nt[0].eco = 25; d->nt[0].rev = 20;
        sonido_en(&d->nt[1], 1); d->nt[1].vol = 82;
        sonido_en(&d->nt[2], 14); d->nt[2].acorde = AC_KEY; d->nt[2].vol = 52; d->nt[2].gate = 30; d->nt[2].eco = 30;
        d->gp[P_CLAP].rev = 25; d->gp[P_OPEN].vol = 64; d->gp[P_TOM].kit = 2;
        for (i = 0; i < 8; i++) {
            patron_t *p = &d->pat[i];
            int s, m = i < 2 ? 0 : i < 6 ? i - 2 : i - 6;
            for (s = 0; s < PASOS; s++) {
                int r = RA[i & 1][s / 8];
                p->n[1][s] = (uint8_t)((s / 2) & 1 ? r + 12 : r); p->n[2][s] = (uint8_t)(r + 24);
            }
            notas(p, 0, ME[m], 1);
            if (i != 6) renglon(p, P_KICK, i == 7 ? "3...3...3...3.33" : "3...3...3...3...");
            renglon(p, P_N2, "3.2.3.2.3.2.3.2."); renglon(p, P_HAT, i ? "2.3.2.3.2.3.2.3." : "..3...3...3...3.");
            if (i > 0) { renglon(p, P_CLAP, "....3.......3..."); renglon(p, P_N3, "..2...2...2...2."); }
            if (i > 1) renglon(p, P_N1, RI[m]);
            if (i > 3) renglon(p, P_OPEN, "..2...2...2...2.");
        }
        renglon(&d->pat[5], P_TOM, "..........2.3.33"); d->pat[5].a[P_SNARE][15] = 2 | 2u << 2;
        renglon(&d->pat[7], P_TOM, "............2.33"); d->pat[7].a[P_CLAP][15] = 2 | 3u << 2;
    } else if (k == 6) {                /* TECHNO: 132, La menor. Bombo firme y un bajo que retumba entre medio; entran los hats, las
                                         * palmas, el aire y los stabs con eco; un corte sin bombo y vuelve todo */
        d->bpm = 132; d->escala = 2; d->raiz = 9; d->cadena = 255; d->pump = 40; d->drive = 25; d->sala = 40; d->eco_t = 3; d->repite = 45;
        sonido_en(&d->nt[0], 3); d->nt[0].acorde = AC_MIN; d->nt[0].vol = 62; d->nt[0].eco = 50; d->nt[0].rev = 30; d->nt[0].gate = 25;
        sonido_en(&d->nt[1], 15); d->nt[1].vol = 84; d->nt[1].gate = 40;
        sonido_en(&d->nt[2], 13); d->nt[2].acorde = AC_SUS; d->nt[2].vol = 50; d->nt[2].gate = 100; d->nt[2].lfo_dst = LFO_FILTRO; d->nt[2].lfo_hz = 10; d->nt[2].lfo_amt = 40;
        d->gp[P_KICK].largo = 62; d->gp[P_HAT].vol = 62; d->gp[P_OPEN].vol = 58; d->gp[P_CLAP].rev = 30; d->gp[P_TOM].kit = 1; d->gp[P_TOM].vol = 60;
        for (i = 0; i < 8; i++) {
            patron_t *p = &d->pat[i];
            int s;
            for (s = 0; s < PASOS; s++) { p->n[1][s] = (uint8_t)(s == 14 ? 57 : 45); p->n[2][s] = 57; p->n[0][s] = (uint8_t)(i & 1 && s > 8 ? 72 : 69); }
            if (i != 6) renglon(p, P_KICK, i == 7 ? "3...3...3...3.2." : "3...3...3...3...");
            renglon(p, P_N2, i == 6 ? "2..............." : "..22..22..22..23");
            if (i > 0) { renglon(p, P_HAT, "1.2.1.2.1.2.1.2."); renglon(p, P_OPEN, "..3...3...3...3."); }
            if (i > 1) { renglon(p, P_CLAP, "....3.......3..."); renglon(p, P_N3, "3..............."); }
            if (i > 2) renglon(p, P_N1, i & 1 ? "...2..2...2..2.." : "...2..2...2.....");
            if (i > 3) { renglon(p, P_TOM, "......1.......1."); renglon(p, P_HAT, "1222122212221222"); }
        }
        renglon(&d->pat[6], P_SNARE, "........1.1.2223"); d->pat[6].a[P_SNARE][15] = 3 | 3u << 2;
    } else if (k == 7) {                /* JINGLE: Jingle Bells (James Lord Pierpont, 1857, dominio público), el estribillo en Sol mayor:
                                         * un compás por patrón, con el segundo final para que la cadena cierre en Sol. Campanita en la
                                         * melodía, cascabeles en los hats, bajo um-pa y acordes en 2 y 4 */
        static const uint8_t RA[8] = {43, 43, 43, 43, 48, 43, 50, 43};
        static const uint8_t ME[8][4] = {{71, 71, 71, 71}, {71, 71, 71, 71}, {71, 74, 67, 69}, {71, 71, 71, 71},
                                         {72, 72, 72, 72}, {72, 71, 71, 71}, {74, 74, 72, 69}, {67, 67, 67, 67}};
        static const char *const RI[8] = {"3...3...3.......", "3...3...3.......", "3...3...3.....2.", "3...............",
                                          "3...3...3.....2.", "3...3...3...2.2.", "3...3...3...3...", "3..............."};
        d->bpm = 132; d->swing = 15; d->escala = 1; d->raiz = 7; d->cadena = 255; d->chorus = 20; d->sala = 45; d->eco_t = 1; d->repite = 20; d->pump = 15;
        sonido_en(&d->nt[0], 6); d->nt[0].vol = 84; d->nt[0].rev = 35; d->nt[0].eco = 20;
        sonido_en(&d->nt[1], 1); d->nt[1].vol = 78;
        sonido_en(&d->nt[2], 10); d->nt[2].acorde = AC_KEY; d->nt[2].vol = 58; d->nt[2].gate = 35;
        d->gp[P_HAT].kit = 1; d->gp[P_HAT].vol = 62; d->gp[P_HAT].tono = 70; d->gp[P_OPEN].vol = 50; d->gp[P_SNARE].vol = 60; d->gp[P_SNARE].rev = 30;
        for (i = 0; i < 8; i++) {
            patron_t *p = &d->pat[i];
            int s, r = RA[i];
            for (s = 0; s < PASOS; s++) {
                p->n[0][s] = ME[i][s / 4]; p->n[1][s] = (uint8_t)(s % 8 ? r + 7 : r); p->n[2][s] = (uint8_t)(r + 24);
            }
            if (i == 2) { p->n[0][8] = p->n[0][12] = 67; p->n[0][14] = 69; }      /* jin-gle all the way: la del final, corta */
            if (i == 4) p->n[0][14] = 72;
            if (i == 5) { p->n[0][12] = p->n[0][14] = 71; }
            renglon(p, P_N1, RI[i]); renglon(p, P_N2, "3...2...3...2..."); renglon(p, P_N3, "....2.......2...");
            renglon(p, P_KICK, "3.......3......."); renglon(p, P_SNARE, "....2.......2..."); renglon(p, P_HAT, "2121212121212121");
            if (i == 3 || i == 7) renglon(p, P_OPEN, "..........2.2.2.");
        }
        renglon(&d->pat[7], P_TOM, "..........2.2.33");
    }
}
int tema_valido(const tema_t *t)
{
    int i, k;
    if (t->magia != TEMA_MAGIA || t->bpm < BPM_MIN || t->bpm > BPM_MAX || t->swing > 100 || t->escala >= N_ESCALAS || t->raiz > 11
        || t->patron >= N_PATRONES || t->drive > 100 || t->crush > 100 || t->chorus > 100 || t->pump > 100 || t->eco_t > 4 || t->repite > 100
        || t->sala > 100 || t->helado > 1 || t->hold > 1 || t->octava < -2 || t->octava > 2) return 0;
    for (i = 0; i < N_NOTAS; i++) {
        const notas_t *q = &t->nt[i];
        const uint8_t *b = (const uint8_t *)q;
        for (k = 0; k < (int)sizeof *q; k++) if (b[k] > 100) return 0;
        if (q->sonido >= N_SONIDOS || q->lfo_dst >= N_LFO_DST || q->lfo_forma > 3 || q->acorde >= N_ACORDES || q->arp >= N_ARP || q->arp_vel > 4 || q->arp_oct > 2) return 0;
    }
    for (i = 0; i < N_GOLPES; i++) {
        const uint8_t *b = (const uint8_t *)&t->gp[i];
        for (k = 0; k < (int)sizeof t->gp[i]; k++) if (b[k] > 100) return 0;
        if (t->gp[i].kit >= N_KITS) return 0;
    }
    for (k = 0; k < N_PATRONES; k++) for (i = 0; i < N_NOTAS * PASOS; i++) if (t->pat[k].n[i / PASOS][i % PASOS] > 127) return 0;
    return 1;
}
void motor_inicio(void)
{
    int i;
    for (i = 0; i <= 512; i++) seno_t[i] = fm_sinf((float)i * FM_TWO_PI / 512.0f);
    eco_largo = largo_paso() * 3.0f; estado.en_cola = 255; limite = N_VOCES;
    preparar_sala();
}
