/* Motor de sonido. Los valores (ondas, ataques, cortes, batería, patrón de arranque) salen del synth de kiframe.xyz
 * (juegos.js); aquí cada muestra se calcula a mano, en float, sin libm. */
#include "motor.h"
#include "plat.h"
#include "fastmath.h"

#define TROZO 32u                       /* los parámetros se recalculan cada 32 muestras (0,7 ms) */
#define ECO_MAX 33280u                  /* 0,75 s: el eco más largo, a 60 BPM */

enum { SIERRA, CUADRADA, TRIANGULO, SENO };
typedef struct {
    uint8_t onda;
    int8_t oct;
    float at, cae, sos, suelta;         /* ataque (s), caída (s), sostén 0..1, soltar (s) */
    float nivel, pasos;                 /* volumen, y cuántos pasos dura en el secuenciador */
    uint8_t corte;                      /* dónde arranca el filtro, 0..100 */
} sonido_t;

const char *const NOMBRE_SONIDO[N_SONIDOS] = {"LEAD", "BASS", "PAD", "PLUCK"};
static const sonido_t SONIDOS[N_SONIDOS] = {
    {SIERRA,    0, .010f, .50f, .55f,  .22f, .200f,  .9f, 62},   /* ~2200 Hz */
    {CUADRADA, -1, .005f, .35f, .60f,  .10f, .240f,  .9f, 43},   /* ~700 Hz */
    {TRIANGULO, 0, .250f, .60f, .85f, 1.40f, .115f, 3.0f, 67},   /* ~3000 Hz */
    {SENO,      1, .002f, .45f, .00f,  .30f, .340f,  .9f, 80},   /* ~6000 Hz */
};

tema_t tema;
estado_t estado;
int16_t osci[256];
volatile uint8_t osci_i;

typedef struct {
    uint8_t viva, etapa, bus, snd;      /* etapa: 0 ataque, 1 caída y sostén, 2 soltar */
    int16_t nota;
    uint32_t edad;
    int32_t queda;                      /* muestras hasta soltar (secuenciador), -1 = hasta que sueltes la tecla */
    float f1, f2, inc1, inc2, env, vel;
} voz_t;
static voz_t voz[N_VOCES];
static uint32_t reloj_voz;

typedef struct { float ic1, ic2, g; } filtro_t;
static filtro_t fil[N_BUSES];

typedef struct { float fase, hz, env; } bombo_t;
static bombo_t bombo;
static struct { float env, cuerpo, fase, lp1, lp2; } caja;
static struct { float env, lp1, lp2; } hat;

static int16_t eco_l[ECO_MAX] PLAT_POOL, eco_r[ECO_MAX] PLAT_POOL;
static uint32_t eco_i;
static float eco_largo, eco_lp_l, eco_lp_r, eco_env, eco_rep;
static float gan, hasta_paso;           /* muestras hasta el próximo paso */
static uint32_t azar = 0x1234567u;
static float seno_t[513];

/* cola de eventos: escribe la pantalla, lee el audio */
typedef struct { uint8_t que, a, b; } evento_t;
enum { EV_ON, EV_OFF, EV_GOLPE, EV_PLAY, EV_STOP };
static evento_t cola[64];
static volatile uint32_t cola_w, cola_r;
static volatile uint8_t callar;

static void encolar(uint8_t que, int a, int b)
{
    if (cola_w - cola_r >= 64u)
        return;
    cola[cola_w & 63u] = (evento_t){que, (uint8_t)a, (uint8_t)b};
    __asm__ volatile("" ::: "memory");  /* el evento entero antes que el índice */
    cola_w++;
}
void nota_on(int nota, int vel) { encolar(EV_ON, nota, vel); }
void nota_off(int nota) { encolar(EV_OFF, nota, 0); }
void tocar_golpe(int pista) { encolar(EV_GOLPE, pista, 0); }
void pedir_play(int on) { encolar(on ? EV_PLAY : EV_STOP, 0, 0); }
void motor_silencio(void) { callar = 1; }

static inline float ruido(void)
{
    azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5;
    return (float)(int32_t)azar * 4.6566e-10f;
}
static inline float seno(float f)       /* f 0..1 */
{
    float x = f * 512.0f;
    int32_t i = (int32_t)x;
    return seno_t[i] + (seno_t[i + 1] - seno_t[i]) * (x - (float)i);
}
/* suaviza los saltos de la sierra y la cuadrada, para que los agudos no chillen (polyBLEP) */
static inline float blep(float f, float inc)
{
    if (f < inc) { f /= inc; return f + f - f * f - 1.0f; }
    if (f > 1.0f - inc) { f = (f - 1.0f) / inc; return f * f + f + f + 1.0f; }
    return 0.0f;
}
static inline float onda(int o, float f, float inc)
{
    float g;
    switch (o) {
    case SIERRA: return 2.0f * f - 1.0f - blep(f, inc);
    case CUADRADA:
        g = f + .5f; if (g >= 1.0f) g -= 1.0f;
        return (f < .5f ? 1.0f : -1.0f) + blep(f, inc) - blep(g, inc);
    case TRIANGULO: return 4.0f * fm_fabsf(f - .5f) - 1.0f;
    default: return seno(f);
    }
}
static inline float hz_de(float nota) { return 440.0f * fm_exp2f((nota - 69.0f) / 12.0f); }
static inline float corte_hz(float v) { return 60.0f * fm_exp2f(v * .0838f); }   /* 0..100 → 60 Hz .. 20 kHz */
static inline float caida(float seg) { return fm_expf(-6.9f / (seg * FREC)); }       /* llega a -60 dB en «seg» */

static void tocar(int nota, int vel, int bus, int32_t dura)
{
    const sonido_t *s = &SONIDOS[tema.sonido[bus]];
    int i, v = 0;
    uint32_t mejor = 0;
    for (i = 0; i < N_VOCES; i++) {     /* una libre; si no hay, la que se está soltando; si no, la más vieja */
        uint32_t p = !voz[i].viva ? 0xFFFFFFFFu : (reloj_voz - voz[i].edad) + (voz[i].etapa == 2 ? 0x40000000u : 0u);
        if (p > mejor) { mejor = p; v = i; }
    }
    voz_t *z = &voz[v];
    if (!z->viva) { z->env = 0; z->f1 = 0; z->f2 = .37f; }   /* robada: sigue desde donde estaba, sin clic */
    z->viva = 1; z->etapa = 0; z->bus = (uint8_t)bus; z->snd = tema.sonido[bus];
    z->nota = (int16_t)nota; z->edad = reloj_voz++; z->queda = dura; z->vel = (float)vel / 127.0f;
    z->inc1 = fm_minf(hz_de((float)(nota + 12 * s->oct)) / FREC, .45f) * .998f;
    z->inc2 = z->inc1 * 1.004f;         /* dos ondas apenas desafinadas, una para cada lado: más gordo */
}
void nota_on_audio(int nota, int vel) { tocar(nota, vel, VIVO, -1); }
void nota_off_audio(int nota)
{
    int i;
    for (i = 0; i < N_VOCES; i++)
        if (voz[i].viva && voz[i].bus == VIVO && voz[i].nota == nota && voz[i].etapa != 2)
            voz[i].etapa = 2;
}

static void golpear(int p)
{
    if (p == P_KICK) { bombo.fase = 0; bombo.hz = 140; bombo.env = .9f; }
    else if (p == P_SNARE) { caja.env = .42f; caja.cuerpo = .34f; caja.fase = 0; }
    else if (p == P_HAT) hat.env = .20f;
}

static float largo_paso(void) { return FREC * 15.0f / (float)tema.bpm; }

static void tocar_paso(int p)
{
    int i;
    for (i = 0; i < 3; i++)
        if (tema.golpe[i][p])
            golpear(i);
    if (tema.nota[p] >= 0)
        tocar(tema.nota[p], 100, SEC, (int32_t)(largo_paso() * SONIDOS[tema.sonido[SEC]].pasos));
    estado.paso = (uint8_t)p;
    if (p % 4 == 0)
        estado.golpes++;
}

int paso_mas_cercano(void)
{
    int p = estado.paso;
    return hasta_paso < largo_paso() * .5f ? (p + 1) % PASOS : p;
}

static void eventos(void)
{
    while (cola_r != cola_w) {
        evento_t e = cola[cola_r & 63u];
        cola_r++;
        if (e.que == EV_ON) nota_on_audio(e.a, e.b);
        else if (e.que == EV_OFF) nota_off_audio(e.a);
        else if (e.que == EV_GOLPE) golpear(e.a);
        else if (e.que == EV_PLAY) { estado.golpes = 0; estado.paso = PASOS - 1; hasta_paso = 0; estado.sonando = 1; }
        else estado.sonando = 0;
    }
}

/* un trozo de hasta 32 muestras */
static void trozo(int32_t *lr, uint32_t n, float ganancia)
{
    float bus[N_BUSES][TROZO], bat[TROZO];
    uint32_t i, vivas = 0;
    int b, v;
    for (b = 0; b < N_BUSES; b++)
        for (i = 0; i < n; i++) bus[b][i] = 0;
    for (v = 0; v < N_VOCES; v++) {
        voz_t *z = &voz[v];
        const sonido_t *s = &SONIDOS[z->snd];
        float sube, kc, ks, *d = bus[z->bus], amp = s->nivel * z->vel;
        if (!z->viva) continue;
        vivas++;
        if (z->queda >= 0 && (z->queda -= (int32_t)n) <= 0) { z->queda = -1; z->etapa = 2; }
        sube = 1.0f / (s->at * FREC); kc = caida(s->cae * 2.0f); ks = caida(s->suelta);
        for (i = 0; i < n; i++) {
            if (z->etapa == 0) { z->env += sube; if (z->env >= 1.0f) { z->env = 1.0f; z->etapa = 1; } }
            else if (z->etapa == 1) z->env = s->sos + (z->env - s->sos) * kc;
            else z->env *= ks;
            d[i] += (onda(s->onda, z->f1, z->inc1) + onda(s->onda, z->f2, z->inc2)) * z->env * amp;
            z->f1 += z->inc1; if (z->f1 >= 1.0f) z->f1 -= 1.0f;
            z->f2 += z->inc2; if (z->f2 >= 1.0f) z->f2 -= 1.0f;
        }
        if (z->etapa && z->env < .0005f) z->viva = 0;
    }
    estado.voces = (uint8_t)vivas;
    /* filtro pasa bajos de cada bus (variable de estado), con el corte deslizándose hasta la perilla */
    for (b = 0; b < N_BUSES; b++) {
        filtro_t *f = &fil[b];
        float g, k = 2.0f - 1.88f * (float)tema.res / 100.0f, a1, a2, a3, comp = 1.0f - .35f * (float)tema.res / 100.0f;
        f->g += ((float)tema.corte[b] - f->g) * .06f;
        g = fm_tanf(FM_PI * fm_minf(corte_hz(f->g), 18000.0f) / FREC);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        for (i = 0; i < n; i++) {
            float v3 = bus[b][i] - f->ic2, v1 = a1 * f->ic1 + a2 * v3, v2 = f->ic2 + a2 * f->ic1 + a3 * v3;
            f->ic1 = 2.0f * v1 - f->ic1; f->ic2 = 2.0f * v2 - f->ic2;
            bus[b][i] = v2 * comp;
        }
    }
    /* batería: bombo PUNCH (140 → 42 Hz), caja (ruido sin graves + un golpe de cuerpo) y hat cerrado */
    {
        float kh = fm_expf(-1.0f / (.045f * FREC)), kb = caida(.32f), kc = caida(.17f), kq = caida(.11f), kt = caida(.055f);
        for (i = 0; i < n; i++) {
            float r = ruido(), x, y;
            bombo.hz = 42.0f + (bombo.hz - 42.0f) * kh;
            bombo.fase += bombo.hz / FREC; if (bombo.fase >= 1.0f) bombo.fase -= 1.0f;
            x = seno(bombo.fase) * bombo.env; bombo.env *= kb;
            caja.lp1 += (r - caja.lp1) * .157f; y = r - caja.lp1;                 /* pasa altos ~1200 Hz */
            caja.fase += 190.0f / FREC; if (caja.fase >= 1.0f) caja.fase -= 1.0f;
            x += y * caja.env + seno(caja.fase) * caja.cuerpo; caja.env *= kc; caja.cuerpo *= kq;
            hat.lp1 += (r - hat.lp1) * .63f; y = r - hat.lp1;                     /* dos pasa altos ~7 kHz */
            hat.lp2 += (y - hat.lp2) * .63f; y -= hat.lp2;
            x += y * hat.env * 2.2f; hat.env *= kt;
            bat[i] = x;
        }
    }
    /* eco de lado a lado a 3/4 de negra, y la mezcla */
    {
        float largo = fm_minf(FREC * 45.0f / (float)tema.bpm, (float)(ECO_MAX - 4u));
        float env = (float)tema.eco / 100.0f * .8f, rep = (float)tema.repite / 100.0f * .88f;
        for (i = 0; i < n; i++) {
            float seco = bus[VIVO][i] + bus[SEC][i], pos, fr, dl, dr, l, r;
            uint32_t j, j2;
            eco_largo += (largo - eco_largo) * .0004f;
            eco_env += (env - eco_env) * .002f; eco_rep += (rep - eco_rep) * .002f;
            pos = (float)eco_i - eco_largo; if (pos < 0) pos += (float)ECO_MAX;
            j = (uint32_t)pos; fr = pos - (float)j; if (j >= ECO_MAX) j -= ECO_MAX;
            j2 = j + 1u < ECO_MAX ? j + 1u : 0u;
            dl = ((float)eco_l[j] + ((float)eco_l[j2] - (float)eco_l[j]) * fr) / 16384.0f;
            dr = ((float)eco_r[j] + ((float)eco_r[j2] - (float)eco_r[j]) * fr) / 16384.0f;
            eco_lp_l += (dl - eco_lp_l) * .45f; eco_lp_r += (dr - eco_lp_r) * .45f;   /* cada vuelta, más oscura */
            eco_l[eco_i] = (int16_t)(fm_clampf(seco * eco_env + eco_lp_r * eco_rep, -1.95f, 1.95f) * 16384.0f);
            eco_r[eco_i] = (int16_t)(fm_clampf(eco_lp_l * fm_maxf(eco_rep, .35f), -1.95f, 1.95f) * 16384.0f);
            if (++eco_i >= ECO_MAX) eco_i = 0;
            gan += (ganancia - gan) * .004f;                                          /* MASTER sin saltos */
            l = fm_tanhf((bat[i] + seco + dl * .9f) * .95f);                          /* satura suave, nunca recorta */
            r = fm_tanhf((bat[i] + seco + dr * .9f) * .95f);
            lr[2u * i] = (int32_t)(l * gan * 8000000.0f);
            lr[2u * i + 1u] = (int32_t)(r * gan * 8000000.0f);
            if (!(i & 3u)) { osci[osci_i] = (int16_t)((l + r) * 16000.0f); osci_i++; }
        }
    }
}

void motor_render(int32_t *lr, uint32_t n, float ganancia)
{
    if (callar) {
        int i;
        callar = 0;
        for (i = 0; i < N_VOCES; i++) voz[i].viva = 0;
        bombo.env = caja.env = caja.cuerpo = hat.env = 0;
        estado.sonando = 0;
    }
    eventos();
    while (n) {                         /* los pasos caen en su muestra exacta: el trozo se corta ahí */
        uint32_t m = n < TROZO ? n : TROZO;
        if (estado.sonando) {
            if (hasta_paso < 1.0f) { tocar_paso((estado.paso + 1) % PASOS); hasta_paso += largo_paso(); }
            if ((float)m > hasta_paso) m = (uint32_t)hasta_paso;
            hasta_paso -= (float)m;
        }
        trozo(lr, m, ganancia);
        lr += 2u * m; n -= m;
    }
}

void poner_sonido(int bus, int s)
{
    tema.sonido[bus] = (uint8_t)s;
    tema.corte[bus] = SONIDOS[s].corte;
}

void tema_de_fabrica(void)
{
    static const int8_t N[PASOS] = {60, -1, -1, 63, -1, -1, 67, -1, 65, -1, -1, 63, -1, -1, 70, -1};
    int i;
    tema.magia = 0x31464B46u;           /* "FKF1" */
    poner_sonido(VIVO, LEAD); poner_sonido(SEC, BASS);
    tema.res = 25; tema.eco = 25; tema.repite = 35; tema.bpm = 112; tema.octava = 0;
    for (i = 0; i < PASOS; i++) {       /* el mismo patrón con el que arranca el synth web */
        tema.golpe[P_KICK][i] = i % 4 == 0;
        tema.golpe[P_SNARE][i] = i == 4 || i == 12;
        tema.golpe[P_HAT][i] = i % 4 != 0;
        tema.nota[i] = N[i];
    }
}
int tema_valido(const tema_t *t)
{
    int i, b;
    if (t->magia != 0x31464B46u || t->bpm < BPM_MIN || t->bpm > BPM_MAX || t->res > 100 || t->eco > 100 || t->repite > 100
        || t->octava < -2 || t->octava > 2) return 0;
    for (b = 0; b < N_BUSES; b++) if (t->sonido[b] >= N_SONIDOS || t->corte[b] > 100) return 0;
    for (i = 0; i < PASOS; i++) if (t->nota[i] < -1) return 0;
    return 1;
}
void motor_inicio(void)
{
    int i;
    for (i = 0; i <= 512; i++) seno_t[i] = fm_sinf((float)i * FM_TWO_PI / 512.0f);
    for (i = 0; i < N_BUSES; i++) fil[i].g = (float)tema.corte[i];
    eco_largo = FREC * 45.0f / (float)tema.bpm;
}
