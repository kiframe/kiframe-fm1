/* SPDX-License-Identifier: MPL-2.0 · Copyright (C) 2026 Kiframe */
/* KIFRAME para el FM-1, versión 2: controles y pantalla.
 *   SELECT elige la pista · PRESET su sonido (o su kit) · ALGO el BPM · K1..K4 lo que dice la pantalla
 *   HOME  tocar            SEQ  los 16 pasos, en las 16 teclas blancas      EDIT  fuerza, repeticiones y probabilidad
 *   FX ENV LFO ARP GLO     una página cada uno; con otro toque, la segunda  SEL   el mezclador
 *   HOME otra vez         la banda; otra más, los visuales           SAVE  las canciones: SELECT elige, PLAY abre, SAVE guarda
 *   PLAY · REC (con PLAY andando, lo que tocás queda en la pista) · OCT- / OCT+ */
#include <stddef.h>
#include "motor.h"
#include "dibujo.h"

static const char *const PISTA[N_PISTAS] = {"KICK", "SNARE", "CLAP", "HAT", "OPEN", "TOM", "NOTE 1", "NOTE 2", "NOTE 3"};
static const uint8_t BLANCAS[16] = PLAT_WHITE_KEYS, NEGRAS[11] = PLAT_BLACK_KEYS;
enum { PG_HOME, PG_SEQ, PG_FX, PG_ENV, PG_LFO, PG_ARP, PG_SEL, PG_EDIT, PG_GLO, PG_SONG, N_PG };
#define N_CANCIONES 8
#define NINGUNA 255
#define LUGARES (N_CANCIONES + N_DEMOS + 1)     /* las 8 tuyas, las de fábrica y la nueva (esa, con SELECT: no le queda tecla) */

static struct {
    uint32_t teclas, botones;
    uint8_t nota_de[NKEYS], pista_de[NKEYS];    /* con qué nota y en qué pista se apretó: pueden cambiar en el medio */
    uint8_t sonando_tecla[NKEYS];
    uint8_t pg, sub, pista, np, paso;           /* página y subpágina; pista elegida; última pista de notas; paso de EDIT */
    uint8_t rec, sucio, ultima[N_NOTAS];
    char aviso[2][16];
    uint32_t aviso_hasta, tocada[4], saludo, movido;
    uint8_t cab, med, sec, per;                 /* qué parte hay que volver a dibujar */
    uint8_t hay_copia, hay_antes;
    uint8_t banda;                              /* HOME: 0 la onda, 1 los animalitos, 2 los visuales */
    uint8_t cancion, cursor, bpm_de[N_CANCIONES];       /* la que suena (desde 8, de fábrica o nueva); dónde está SELECT; BPM, 0 = libre */
    uint8_t dudosa; uint32_t duda;              /* lo que pide un segundo toque, y hasta cuándo */
} ui;
static patron_t copia, antes;                   /* COPY / PASTE y UNDO */
static tema_t otra;                             /* la canción que se está por poner */

static void copiar(char *d, const char *s, uint32_t n)
{
    uint32_t i;
    for (i = 0; i + 1u < n && s && s[i]; i++) d[i] = s[i];
    d[i] = 0;
}
static void numero(int32_t v, char *b)
{
    char t[8]; int n = 0;
    if (v < 0) { *b++ = '-'; v = -v; }
    do t[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 7);
    while (n) *b++ = t[--n];
    *b = 0;
}
void app_say(const char *a, const char *b)
{
    copiar(ui.aviso[0], a, 16); copiar(ui.aviso[1], b, 16);
    ui.aviso_hasta = plat_ms() + 1200u;
    ann_say(a, b && *b ? b : 0, ANN_NOW);       /* y al lector de pantalla */
}
static int es_nota(void) { return ui.pista >= P_N1; }
static void todo(void) { ui.cab = ui.med = ui.sec = ui.per = 1; }

/* ----------------------------------------------------------- canciones --- */
static uint32_t objeto(uint32_t i) { return i ? OBJ_CANCION2 + i - 1u : OBJ_SETTINGS; }
static uint16_t orden_mayor;
static uint32_t mirar_canciones(void)           /* cuáles hay; devuelve la última que se guardó */
{
    uint32_t i, cual = NINGUNA;
    struct { uint32_t magia; uint8_t b[sizeof(uint32_t) * 5]; } c;      /* el principio de tema_t, hasta «orden» */
    _Static_assert(offsetof(tema_t, orden) + 2u == sizeof c, "el principio de tema_t");
    for (orden_mayor = 0, i = 0; i < N_CANCIONES; i++) {
        uint16_t o;
        ui.bpm_de[i] = 0;
        if (plat_store_size(objeto(i)) != (int)sizeof(tema_t) || plat_store_head(objeto(i), &c, sizeof c) != (int)sizeof c || c.magia != TEMA_MAGIA) continue;
        ui.bpm_de[i] = c.b[offsetof(tema_t, bpm) - 4u];
        o = (uint16_t)(c.b[offsetof(tema_t, orden) - 4u] | c.b[offsetof(tema_t, orden) - 3u] << 8);
        if (cual == NINGUNA || o > orden_mayor) { cual = i; orden_mayor = o; }
    }
    return cual;
}
static int leer_cancion(uint32_t i) { return plat_store_load(objeto(i), &otra, sizeof otra) == (int)sizeof otra && tema_valido(&otra); }

/* ------------------------------------------------------------ contrato --- */
void app_init(void)
{
    uint32_t i;
    i = mirar_canciones();
    if (i == NINGUNA || !leer_cancion(i)) { tema_demo(&otra, 1); i = N_CANCIONES + 1; }
    tema = otra; ui.cancion = ui.cursor = (uint8_t)i;
    motor_inicio();
    ui.pista = P_N1;
    for (i = 0; i < N_NOTAS; i++) ui.ultima[i] = i == 1 ? 48 : 60;
}
void app_panic(void) { motor_silencio(); }
void app_overload(void) { motor_aligerar(); }
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static const uint8_t GM[16] = {36, P_KICK, 38, P_SNARE, 39, P_CLAP, 42, P_HAT, 46, P_OPEN, 45, P_TOM, 35, P_KICK, 40, P_SNARE};
    uint32_t pkt; int puerto;
    while (plat_midi_in(&pkt, &puerto)) {       /* MIDI de afuera: canal 10, la batería; los demás, la pista de notas elegida */
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24, i;
        if ((st & 0xF0u) == 0x90u && d2) {
            if ((st & 15u) == 9u) { for (i = 0; i < 16u; i += 2u) if (GM[i] == d1) golpe_audio(GM[i + 1u], (int)d2); }
            else nota_on_audio(ui.np, (int)d1, (int)d2);
        } else if (((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) && (st & 15u) != 9u)
            for (i = 0; i < N_NOTAS; i++) nota_off_audio((int)i, (int)d1);
    }
    motor_render(lr, n, (float)master_q12 / 4096.0f);
}

/* ---------------------------------------------- qué mueve cada perilla --- */
static const char *const T_ECO[] = {"1/16", "1/8", "1/8.", "1/4", "1/4."}, *const T_SI[] = {"OFF", "ON"};
static const char *const T_DST[] = {"FILT", "TUNE", "VOL", "PAN"}, *const T_FORMA[] = {"SINE", "TRI", "SQR", "RAND"};
static const char *const T_ARP[] = {"OFF", "UP", "DOWN", "UPDN", "RAND"}, *const T_VEL[] = {"1/8", "1/8T", "1/16", "16T", "1/32"};
static const char *const T_OCT[] = {"1", "2", "3"}, *const T_AC[] = {"OFF", "MAJ", "MIN", "7TH", "SUS", "OCT", "KEY"};
static const char *const T_ESC[] = {"CHRO", "MAJ", "MIN", "PENT", "BLUE", "DORI", "JAPN"};
static const char *const T_RAIZ[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const T_FUERZA[] = {"OFF", "LOW", "MID", "HIGH"}, *const T_REP[] = {"X1", "X2", "X3", "X4"};
static const char *const T_PROB[] = {"100%", "75%", "50%", "25%"};
static const char *const T_ESTILO[N_ESTILOS] = {"FREE", "AMBI", "ACID", "TECH", "HOUS"};      /* (entera, en el aviso) */

/* G: de todo el tema · N: de la pista de notas · D: de la pieza de batería · E: del paso (bits) · A: la altura del paso · M: mudo
 * S: STYLE (queda al final del tema, lejos para un desplazamiento de un byte) */
typedef struct { const char *nombre; char donde; uint8_t lugar, max; const char *const *lista; } perilla_t;
#define G(n, c, m, l) {n, 'G', (uint8_t)offsetof(tema_t, c), m, l}
#define N(n, c, m, l) {n, 'N', (uint8_t)offsetof(notas_t, c), m, l}
#define D(n, c, m, l) {n, 'D', (uint8_t)offsetof(golpe_t, c), m, l}
static const perilla_t K_TOCAR[4] = {N("FILT", corte, 100, 0), N("RES", res, 100, 0), N("ECHO", eco, 100, 0), N("VERB", rev, 100, 0)};
static const perilla_t K_GOLPE[4] = {D("TUNE", tono, 100, 0), D("DEC", largo, 100, 0), D("VERB", rev, 100, 0), D("VOL", vol, 100, 0)};
static const perilla_t K_FX[2][4] = {{G("DRIV", drive, 100, 0), G("CRSH", crush, 100, 0), G("CHOR", chorus, 100, 0), G("PUMP", pump, 100, 0)},
                                     {G("TIME", eco_t, 4, T_ECO), G("FDBK", repite, 100, 0), G("ROOM", sala, 100, 0), G("FRZE", helado, 1, T_SI)}};
static const perilla_t K_ENV[2][4] = {{N("ATK", atq, 100, 0), N("DEC", cae, 100, 0), N("SUS", sos, 100, 0), N("REL", suelta, 100, 0)},
                                      {N("F.EN", fenv, 100, 0), N("GLID", glide, 100, 0), N("FAT", detune, 100, 0), N("GATE", gate, 100, 0)}};
static const perilla_t K_LFO[4] = {N("RATE", lfo_hz, 100, 0), N("AMT", lfo_amt, 100, 0), N("DEST", lfo_dst, N_LFO_DST - 1, T_DST), N("WAVE", lfo_forma, 3, T_FORMA)};
static const perilla_t K_ARP[2][4] = {{N("ARP", arp, N_ARP - 1, T_ARP), N("RATE", arp_vel, 4, T_VEL), N("OCTS", arp_oct, 2, T_OCT), N("CHRD", acorde, N_ACORDES - 1, T_AC)},
                                      {G("HOLD", hold, 1, T_SI), N("GATE", gate, 100, 0), G("SCAL", escala, N_ESCALAS - 1, T_ESC), G("KEY", raiz, 11, T_RAIZ)}};
static const perilla_t K_MEZCLA[2][4] = {{D("VOL", vol, 100, 0), D("PAN", pan, 100, 0), D("VERB", rev, 100, 0), {"MUTE", 'M', 0, 1, T_SI}},
                                         {N("VOL", vol, 100, 0), N("PAN", pan, 100, 0), N("VERB", rev, 100, 0), {"MUTE", 'M', 0, 1, T_SI}}};
static const perilla_t K_EDIT[4] = {{"HIT", 'E', 0, 3, T_FUERZA}, {"RPT", 'E', 2, 3, T_REP}, {"PROB", 'E', 4, 3, T_PROB}, {"NOTE", 'A', 0, 127, 0}};
static const perilla_t K_GLO[4] = {G("SCAL", escala, N_ESCALAS - 1, T_ESC), G("KEY", raiz, 11, T_RAIZ), G("SWNG", swing, 100, 0), {"STYL", 'S', 0, N_ESTILOS - 1, T_ESTILO}};    /* (PUMP sigue en FX) */

static const perilla_t *perillas(void)
{
    switch (ui.pg) {
    case PG_FX: return K_FX[ui.sub];
    case PG_ENV: return K_ENV[ui.sub];
    case PG_LFO: return K_LFO;
    case PG_ARP: return K_ARP[ui.sub];
    case PG_SEL: return K_MEZCLA[es_nota()];
    case PG_EDIT: return K_EDIT;
    case PG_GLO: return K_GLO;
    default: return es_nota() ? K_TOCAR : K_GOLPE;
    }
}
static uint8_t *atributo(void) { return &tema.pat[tema.patron].a[ui.pista][ui.paso]; }
static int leer(const perilla_t *k)
{
    switch (k->donde) {
    case 'G': return ((uint8_t *)&tema)[k->lugar];
    case 'N': return ((uint8_t *)&tema.nt[ui.np])[k->lugar];
    case 'D': return ((uint8_t *)&tema.gp[ui.pista < N_GOLPES ? ui.pista : 0])[k->lugar];
    case 'E': return *atributo() >> k->lugar & 3;
    case 'M': return tema.mudas >> ui.pista & 1;
    case 'S': return tema.estilo < N_ESTILOS ? tema.estilo : 0;
    default: return es_nota() ? tema.pat[tema.patron].n[ui.np][ui.paso] : -1;
    }
}
static void silenciar(int p);
static void mover(const perilla_t *k, int32_t e)
{
    int v = leer(k), nuevo = clamp(v + (k->max > 20 && k->donde != 'A' ? e * 2 : e), 0, k->max);
    if (v < 0 || nuevo == v) return;
    switch (k->donde) {
    case 'G': ((uint8_t *)&tema)[k->lugar] = (uint8_t)nuevo; break;
    case 'N': ((uint8_t *)&tema.nt[ui.np])[k->lugar] = (uint8_t)nuevo; break;
    case 'D': ((uint8_t *)&tema.gp[ui.pista])[k->lugar] = (uint8_t)nuevo; break;
    case 'E': *atributo() = (uint8_t)((*atributo() & ~(3 << k->lugar)) | nuevo << k->lugar); break;
    case 'M': silenciar(ui.pista); break;
    case 'S': {                                 /* cambia sonidos, BPM y efectos: se ve en el aviso y en la cabecera */
        char b[12]; int i;
        poner_estilo(nuevo);
        numero(tema.bpm, b); for (i = 0; b[i]; i++) {}
        copiar(b + i, " BPM", 8);
        app_say(NOMBRE_ESTILO[nuevo], nuevo ? b : "");
        todo();
        break;
    }
    default:
        nuevo = clamp(nuevo, 24, 108);
        if (tema.escala) { int d = e > 0 ? 1 : -1, q = nuevo; while (en_escala(q) != q && q > 24 && q < 108) q += d; nuevo = q; }
        tema.pat[tema.patron].n[ui.np][ui.paso] = ui.ultima[ui.np] = (uint8_t)nuevo;
        if (!estado.sonando) { nota_on(ui.np, nuevo, 90); nota_off(ui.np, nuevo); }
    }
    ui.sucio = ui.med = ui.sec = 1;
}

/* ------------------------------------------------------------ controles --- */
static void soltar_todo(void)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        if (ui.sonando_tecla[k]) { nota_off(ui.pista_de[k], ui.nota_de[k]); ui.sonando_tecla[k] = 0; }
}
static void elegir_pista(int p)
{
    ui.pista = (uint8_t)p;
    if (p >= P_N1) ui.np = (uint8_t)(p - P_N1);
    todo();
}
static void ir_a(int pg, int dos)               /* otro toque en el mismo botón: la segunda página, o volver a tocar */
{
    if (ui.pg != pg) { ui.pg = (uint8_t)pg; ui.sub = 0; }
    else if (dos) ui.sub ^= 1u;
    else { ui.pg = PG_HOME; ui.sub = 0; }
    ui.cursor = ui.cancion;
    if ((pg == PG_ENV || pg == PG_LFO || pg == PG_ARP) && !es_nota()) elegir_pista(P_N1 + ui.np);
    soltar_todo(); todo();
}
static void guardar_antes(void) { antes = tema.pat[tema.patron]; ui.hay_antes = 1; }
static void accion(int i)                       /* GLO: las teclas blancas 9 a 13 */
{
    patron_t *p = &tema.pat[tema.patron];
    int t, k;
    if (i == 0) { copia = *p; ui.hay_copia = 1; app_say("COPIED", ""); return; }
    if (i == 1 && ui.hay_copia) { guardar_antes(); *p = copia; app_say("PASTED", ""); }
    else if (i == 2) { guardar_antes(); for (t = 0; t < N_PISTAS; t++) for (k = 0; k < PASOS; k++) p->a[t][k] = 0; app_say("CLEARED", ""); }
    else if (i == 3) { guardar_antes(); patron_azar(p); app_say("RANDOM", ""); }
    else if (i == 4 && ui.hay_antes) { patron_t x = *p; *p = antes; antes = x; app_say("UNDO", ""); }
    else return;
    ui.sucio = ui.sec = ui.med = 1;
}

static void silenciar(int p)                    /* prende o apaga una pista; avisa cómo quedó, y si no tiene ningún paso */
{
    int i, pasos = 0;
    tema.mudas = (uint16_t)(tema.mudas ^ 1u << p);
    for (i = 0; i < PASOS; i++) pasos |= PASO_VEL(tema.pat[tema.patron].a[p][i]);
    app_say(PISTA[p], tema.mudas >> p & 1 ? "OFF" : pasos ? "ON" : "EMPTY");
    ui.sucio = ui.per = ui.sec = ui.med = 1;
}
static int seguro(int que, const char *aviso)   /* lo que pisa algo pide el mismo toque dos veces */
{
    if (ui.dudosa == que && plat_ms() < ui.duda) { ui.duda = 0; return 1; }
    ui.dudosa = (uint8_t)que; ui.duda = plat_ms() + 2500u;
    app_say(aviso, "AGAIN?");
    return 0;
}
static void poner_cancion(int lugar)            /* la que está en «otra»; si suena, sigue sonando con la nueva */
{
    soltar_todo();
    tema = otra; estado.en_cola = 255; ui.cancion = ui.cursor = (uint8_t)lugar; ui.sucio = 0; ui.hay_antes = 0;
    todo();
}
static void guardar_cancion(int i)
{
    if (i >= N_CANCIONES) for (i = 0; i < N_CANCIONES && ui.bpm_de[i]; i++) {}      /* nueva: al primer lugar libre */
    if (i >= N_CANCIONES) { app_say("FULL", "PICK ONE"); return; }
    tema.orden = (uint16_t)(orden_mayor + 1u);
    if (plat_store_save(objeto((uint32_t)i), &tema, sizeof tema) == 0) {
        char n[2] = {(char)('1' + i), 0};
        orden_mayor = tema.orden; ui.bpm_de[i] = tema.bpm; ui.cancion = ui.cursor = (uint8_t)i; ui.sucio = 0; ui.saludo = plat_ms() + 1500u;
        app_say("SAVED", n);
    } else app_say("NOT SAVED", "");
    ui.cab = ui.per = 1;
}
static void guardar_en(int n)                   /* pisar otra canción pide dos toques */
{
    if (n >= N_CANCIONES || !ui.bpm_de[n] || n == ui.cancion || seguro(32 + n, "REPLACE")) guardar_cancion(n);
}
static int abrir_cancion(int b)                 /* 0..7 las tuyas, después las de fábrica y la nueva; 1 = abierta */
{
    char s[2] = {(char)('1' + b), 0};
    ui.cursor = (uint8_t)b;
    if (b < N_CANCIONES && !ui.bpm_de[b]) { app_say("EMPTY", s); return 0; }
    if (ui.sucio && !seguro(b, "NOT SAVED")) return 0;
    if (b < N_CANCIONES) {
        if (!leer_cancion((uint32_t)b)) { app_say("CAN'T OPEN", ""); return 0; }
        app_say("SONG", s);
    } else {
        tema_demo(&otra, b - N_CANCIONES < N_DEMOS ? b - N_CANCIONES : -1);
        app_say(b - N_CANCIONES < N_DEMOS ? NOMBRE_DEMO[b - N_CANCIONES] : "NEW SONG", "");
    }
    poner_cancion(b);
    return 1;
}

static void tecla_abajo(uint32_t k)
{
    int32_t i, b = -1, n = -1;
    patron_t *p = &tema.pat[tema.patron];
    for (i = 0; i < 16; i++) if (BLANCAS[i] == k) b = i;
    for (i = 0; i < 11; i++) if (NEGRAS[i] == k) n = i;
    ui.med = 1;
    switch (ui.pg) {
    case PG_SEQ:
        if (n >= 0) { if (n < N_PISTAS) { elegir_pista(n); if (n < N_GOLPES) tocar_golpe(n, 110); } return; }
        if (PASO_VEL(p->a[ui.pista][b])) p->a[ui.pista][b] = 0;
        else {
            p->a[ui.pista][b] = 3;
            if (es_nota()) p->n[ui.np][b] = ui.ultima[ui.np];
        }
        ui.paso = (uint8_t)b; ui.sucio = ui.sec = 1;
        return;
    case PG_EDIT:
        if (n >= 0) { if (n < N_PISTAS) elegir_pista(n); return; }
        ui.paso = (uint8_t)b; ui.per = ui.sec = 1;
        return;
    case PG_SEL:
        if (n >= 0) { if (n < N_PISTAS) silenciar(n); return; }
        if (b < N_PISTAS) { elegir_pista(b); if (b < N_GOLPES) tocar_golpe(b, 110); }
        return;
    case PG_GLO:
        if (n >= 0) { if (n < N_PATRONES) { tema.cadena ^= (uint8_t)(1u << n); ui.sucio = 1; } return; }
        if (b < N_PATRONES) { elegir_patron(b); ui.cab = ui.sec = 1; } else accion(b - N_PATRONES);
        return;
    case PG_SONG:                               /* blancas: abrir; negras: guardar ahí */
        if (n >= 0) { if (n < N_CANCIONES) guardar_en(n); }
        else if (b < LUGARES) abrir_cancion(b);
        return;
    default: break;
    }
    if (!es_nota()) {                           /* con una pieza elegida, las teclas son la batería */
        i = (b >= 0 ? b : n) % N_GOLPES;
        tocar_golpe(i, 110);
        if (ui.rec && estado.sonando) { p->a[i][paso_para_grabar(i)] = 3; ui.sucio = ui.sec = 1; }
        return;
    }
    i = clamp(53 + (int32_t)k + 12 * tema.octava, 0, 127);      /* la primera tecla es un fa (MIDI 53) */
    if (tema.escala) i = en_escala(i);
    ui.nota_de[k] = ui.ultima[ui.np] = (uint8_t)i; ui.pista_de[k] = ui.np; ui.sonando_tecla[k] = 1;
    nota_on(ui.np, i, 100);
    plat_midi_out(0x09u | 0x90u << 8 | (uint32_t)i << 16 | 100u << 24);
    if (ui.rec && estado.sonando && !tema.nt[ui.np].arp) {
        int s = paso_para_grabar(P_N1 + ui.np);
        p->n[ui.np][s] = (uint8_t)i; p->a[P_N1 + ui.np][s] = 3; ui.sucio = ui.sec = 1;
    }
}
static void tecla_arriba(uint32_t k)
{
    if (!ui.sonando_tecla[k]) return;
    ui.sonando_tecla[k] = 0;
    nota_off(ui.pista_de[k], ui.nota_de[k]);
    plat_midi_out(0x08u | 0x80u << 8 | (uint32_t)ui.nota_de[k] << 16);
}

static void boton(uint32_t b)
{
    char t[4];
    switch (b) {
    case B_PLAY:
        if (ui.pg == PG_SONG && ui.cursor != ui.cancion) {      /* SONGS: abre la del cursor y la hace sonar */
            if (abrir_cancion(ui.cursor) && !estado.sonando) pedir_play(1);
            break;
        }
        pedir_play(!estado.sonando); ui.sec = 1;
        if (estado.sonando) ui.rec = 0;
        break;
    case B_REC: ui.rec ^= 1u; app_say(ui.rec ? "REC ON" : "REC OFF", ""); break;
    case B_HOME:                                /* otro toque: de la onda a la banda, a los visuales, y de vuelta */
        if (ui.pg == PG_HOME) ui.banda = (uint8_t)((ui.banda + 1u) % 3u);
        else soltar_todo();
        ui.pg = PG_HOME; ui.sub = 0; todo(); break;
    case B_SEQ: ir_a(PG_SEQ, 0); break;
    case B_FX: ir_a(PG_FX, 1); break;
    case B_ENV: ir_a(PG_ENV, 1); break;
    case B_LFO: ir_a(PG_LFO, 0); break;
    case B_ARP: ir_a(PG_ARP, 1); break;
    case B_SEL: ir_a(PG_SEL, 0); break;
    case B_EDIT: ir_a(PG_EDIT, 0); break;
    case B_GLO: ir_a(PG_GLO, 0); break;
    case B_OCTDN: case B_OCTUP:
        tema.octava = (int8_t)clamp(tema.octava + (b == B_OCTUP ? 1 : -1), -2, 2);
        t[0] = tema.octava < 0 ? '-' : '+'; t[1] = (char)('0' + (tema.octava < 0 ? -tema.octava : tema.octava)); t[2] = 0;
        app_say("OCT", t); ui.sucio = 1;
        break;
    case B_SAVE:                                /* las canciones; otro toque: guardar la que suena en su lugar, y a tocar */
        if (ui.pg != PG_SONG) { ir_a(PG_SONG, 0); break; }
        guardar_en(ui.cursor);
        if (ui.saludo > plat_ms()) { ui.pg = PG_HOME; todo(); }
        break;
    default: break;
    }
}

static void luces(void)
{
    static const uint8_t DE_PG[N_PG] = {B_HOME, B_SEQ, B_FX, B_ENV, B_LFO, B_ARP, B_SEL, B_EDIT, B_GLO, B_SAVE};
    const patron_t *p = &tema.pat[tema.patron];
    uint32_t b = (estado.sonando ? 1u << B_PLAY : 0u) | (ui.rec ? 1u << B_REC : 0u) | (ui.sucio ? 1u << B_SAVE : 0u), k = ui.teclas, i, b2 = 0;
    if (ui.pg != PG_HOME) b |= 1u << DE_PG[ui.pg];
    if (ui.pg == PG_SEQ || ui.pg == PG_EDIT) {  /* los pasos de la pista; el que suena parpadea */
        k = 1u << NEGRAS[ui.pista];
        for (i = 0; i < 16u; i++) {
            int on = PASO_VEL(p->a[ui.pista][i]) != 0;
            if (estado.sonando && estado.paso == i) on = !on;
            if (ui.pg == PG_EDIT && i == ui.paso) on = (plat_ms() / 160u) & 1u;
            if (on) k |= 1u << BLANCAS[i];
        }
    } else if (ui.pg == PG_SEL) {               /* blancas: la elegida; negras: las que suenan */
        k = 1u << BLANCAS[ui.pista];
        for (i = 0; i < N_PISTAS; i++) if (!(tema.mudas >> i & 1)) k |= 1u << NEGRAS[i];
    } else if (ui.pg == PG_GLO) {               /* blancas: el patrón; negras: los de la cadena */
        k = 1u << BLANCAS[tema.patron];
        if (estado.en_cola < N_PATRONES && (plat_ms() / 160u) & 1u) k |= 1u << BLANCAS[estado.en_cola];
        for (i = 0; i < N_PATRONES; i++) if (tema.cadena >> i & 1) k |= 1u << NEGRAS[i];
    }
    else if (ui.pg == PG_SONG) {                /* blancas: la que suena y las de fábrica; negras: los lugares ocupados */
        k = (((1u << (LUGARES - N_CANCIONES)) - 1u) << N_CANCIONES) & 0xFFFFu; k |= 1u << ui.cancion;      /* (la nueva, ya sin tecla) */
        if ((plat_ms() / 160u) & 1u) k ^= 1u << ui.cursor;                      /* la del cursor parpadea */
        for (i = 0; i < 16u; i++) if (k >> i & 1u) b2 |= 1u << BLANCAS[i];
        for (k = b2, i = 0; i < N_CANCIONES; i++) if (ui.bpm_de[i]) k |= 1u << NEGRAS[i];
    }
    plat_glow(1);
    plat_leds(b, k);
}

static void controles(void)
{
    uint32_t t = plat_keys(), b = plat_buttons(), k, i;
    int32_t e;
    if (t != ui.teclas || b != ui.botones) ui.movido = plat_ms();
    for (k = 0; k < NB; k++)
        if ((b & ~ui.botones) >> k & 1u) boton(k);
    for (k = 0; k < NKEYS; k++) {
        if ((t & ~ui.teclas) >> k & 1u) tecla_abajo(k);
        if ((ui.teclas & ~t) >> k & 1u) tecla_arriba(k);
    }
    ui.teclas = t; ui.botones = b;
    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (es_nota()) poner_sonido(ui.np, (int)((tema.nt[ui.np].sonido + e % N_SONIDOS + N_SONIDOS) % N_SONIDOS));
        else {
            golpe_t *g = &tema.gp[ui.pista];
            g->kit = (uint8_t)((g->kit + e % N_KITS + N_KITS) % N_KITS);
            if (!estado.sonando) tocar_golpe(ui.pista, 110);
        }
        ui.cab = ui.per = ui.med = ui.sucio = 1;
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (ui.pg == PG_EDIT) { ui.paso = (uint8_t)clamp(ui.paso + e, 0, PASOS - 1); ui.med = ui.sec = ui.per = 1; }
        else if (ui.pg == PG_SONG) { ui.cursor = (uint8_t)clamp(ui.cursor + e, 0, LUGARES - 1); ui.duda = 0; ui.med = 1; }
        else if (ui.pg == PG_GLO) { elegir_patron(clamp((estado.en_cola < N_PATRONES ? estado.en_cola : tema.patron) + e, 0, N_PATRONES - 1)); todo(); }
        else if (ui.pg == PG_ENV || ui.pg == PG_LFO || ui.pg == PG_ARP) elegir_pista(clamp(ui.pista + e, P_N1, N_PISTAS - 1));
        else elegir_pista(clamp(ui.pista + e, 0, N_PISTAS - 1));
    }
    if ((e = plat_enc(EN_ALGO)) != 0) { tema.bpm = (uint8_t)clamp(tema.bpm + e, BPM_MIN, BPM_MAX); ui.cab = ui.sucio = 1; }
    for (i = 0; i < 4u; i++) {
        if ((e = plat_enc((int)(EN_K1 + i))) == 0) continue;
        mover(&perillas()[i], e);
        ui.tocada[i] = plat_ms() + 900u; ui.per = 1;
    }
    grabando = ui.rec;
    luces();
}
void app_input_only(void) { controles(); }

/* ------------------------------------------------------------- pantalla --- */
/* 0 cabecera (46) · 46 el centro de cada página (68) · 114 las nueve pistas (80) · 194 perillas (46) */
static const char *const TITULO[N_PG] = {0, 0, "FX", "ENV", "LFO", "ARP", "MIX", "EDIT", "GLO", "SONGS"};
static const uint8_t DOS[N_PG] = {0, 0, 1, 1, 0, 1, 0, 0, 0, 0};

/* la batería: tres rayas; con el USB enchufado, en lima. Sin dato (el emulador), nada. Arriba solo si entra; en GLO, siempre */
static void pila(int32_t x, int32_t y, int32_t libre)
{
    int b = plat_battery(), i;
    if (b < 0 || x < libre) return;
    cv_rect(x, y, 16, 10, b == 4 ? K_LIMA : K_GRIS); cv_rect(x + 1, y + 1, 14, 8, K_NEGRO); cv_rect(x + 16, y + 3, 2, 4, b == 4 ? K_LIMA : K_GRIS);
    for (i = 0; i < (b == 4 ? 3 : b); i++) cv_rect(x + 2 + i * 4, y + 2, 3, 6, b == 4 ? K_LIMA : b <= 1 ? K_CORAL : K_BLANCO);
    if (b == 0) cv_rect(x + 2, y + 2, 2, 6, K_CORAL);
}

static void dibujar_cabecera(void)
{
    char t[8];
    int32_t x, a, i;
    const char *s = es_nota() ? NOMBRE_SONIDO[tema.nt[ui.np].sonido] : NOMBRE_KIT[ui.pista][tema.gp[ui.pista].kit];
    const char *n = ui.pg == PG_HOME ? s : ui.pg == PG_SEQ ? PISTA[ui.pista] : TITULO[ui.pg];
    cv_begin(240, 46, K_NEGRO);
    a = ancho(n, 5) <= 150 ? 5 : 4;
    x = letras(10, 8, n, a, a - 1, K_LIMA);
    if (DOS[ui.pg]) for (i = 0; i < 2; i++) punto(x + 10, 10 + i * 12, 6, i == ui.sub ? K_LIMA : K_LINEA2);
    numero(tema.bpm, t);
    letras(230 - ancho(t, 3), 6, t, 3, 2, K_BLANCO);
    pila(230 - ancho(t, 3) - 26, 12, x + (DOS[ui.pg] ? 26 : 8));
    if (ui.pg == PG_HOME || ui.pg == PG_GLO || ui.pg == PG_FX || ui.pg == PG_SONG) {
        letras(230 - ancho("BPM", 2), 31, "BPM", 2, 2, K_GRIS);
        t[0] = (char)('A' + tema.patron); t[1] = 0;
        letras(230 - ancho("BPM", 2) - 18, 31, t, 2, 2, K_LIMA);
    } else {                                    /* en las demás, con qué sonido estás trabajando */
        i = ancho(s, 2);
        if (x + 24 + i > 230) s = "";
        letras(230 - i, 31, s, 2, 2, K_LIMA);
    }
    cv_blit(0, 0);
}

static void aviso(uint32_t ahora)
{
    if (ahora < ui.aviso_hasta) {
        int32_t x, w = ancho(ui.aviso[0], 2) + (ui.aviso[1][0] ? 12 + ancho(ui.aviso[1], 2) : 0);
        cv_rect(6, 0, w + 12, 22, K_LIMA);
        x = letras(12, 4, ui.aviso[0], 2, 2, K_NEGRO);
        if (ui.aviso[1][0]) letras(x + 12, 4, ui.aviso[1], 2, 2, K_NEGRO);
    } else if (ui.rec) {
        punto(10, 4, 8, (ahora / 400u) & 1u ? K_CORAL : K_LINEA2);
        if (ui.pg == PG_HOME) letras(24, 2, "REC", 2, 2, K_CORAL);
    }
}

/* duerme hecho un ovillo si nadie toca; con una tecla abre los ojos, con las notas canta, con PLAY baila a tempo, salta
 * con el bombo y cada tanto pestañea; al guardar, saluda */
static void mascota(uint32_t ahora, int32_t x, int32_t piso, int32_t e)
{
    static uint32_t bombo_visto, salto_t;
    const char *const *c = GATO_DUERME;
    int32_t y = piso - GATO_H * e;
    uint32_t k, tocando = 0;
    for (k = 0; k < NKEYS; k++) tocando |= ui.sonando_tecla[k];
    if (estado.bombos != bombo_visto) { bombo_visto = estado.bombos; salto_t = ahora; }
    if (ahora < ui.saludo) c = (ahora / 180u) & 1u ? GATO_SALUDA : GATO_PESTANEA;
    else if (tocando || (estado.arpeando && estado.voces)) c = (ahora / 220u) & 1u || !estado.sonando ? GATO_CANTA : GATO_BAILA;
    else if (estado.sonando) {
        c = ahora % 3700u < 140u ? GATO_PESTANEA : estado.golpes % 8u >= 4u ? (estado.golpes & 1u ? GATO_BAILA : GATO_SENTADO) : estado.golpes & 1u ? GATO_SENTADO : GATO_COLA;
    } else if (ui.movido && ahora - ui.movido < 4000u) c = ahora % 1900u < 140u ? GATO_PESTANEA : (ahora / 500u) & 1u ? GATO_SENTADO : GATO_COLA;
    if (c != GATO_DUERME && ahora - salto_t < 110u) y -= e;
    gato(c, x, y, e);
    if (c == GATO_DUERME) {
        uint32_t f = (ahora / 700u) % 3u;
        if (e > 2) {
            letras(x + 26, y - 2, "Z", 2, 2, K_GRIS);
            if (f) letras(x + 38, y - 16, "Z", 2, 2, f == 2 ? K_GRIS : K_LINEA2);
        } else
            letras(x + 16, y - 2 - (int32_t)f, "Z", 1, 1, K_GRIS);
    }
    cv_rect(x, piso, 12 * e, 1, K_LINEA2);
}

static void centro_onda(void)
{
    int32_t x, y, medio = 34, ini, i, pico = 0;
    uint8_t base = (uint8_t)(osci_i - 200u);
    ini = base;                                 /* la onda arranca siempre en un cruce por cero: así se queda quieta */
    for (i = 0; i < 100; i++)
        if (osci[(uint8_t)(base + i)] < 0 && osci[(uint8_t)(base + i + 1)] >= 0) { ini = base + i; break; }
    for (x = 0; x < 42; x++) {                  /* una columna de puntos cada 4 píxeles */
        int32_t v = osci[(uint8_t)(ini + x * 2)], a = v < 0 ? -v : v;
        if (a > pico) pico = a;
        y = clamp(medio - (v * 30) / 13000, 4, 64) / 4 * 4 + 2;
        if (y != medio) {                       /* el rastro, hasta la línea del medio */
            int32_t q = y < medio ? y + 4 : medio, h = y < medio ? medio : y - 4;
            for (; q <= h; q += 4) cv_rect(10 + x * 4, q, 2, 2, K_LIMA2);
        }
        punto(10 + x * 4, y, 3, pico > 300 || a > 300 ? K_LIMA : K_LINEA2);
    }
}

/* SEQ y EDIT: los 16 pasos en grande, en el mismo orden que las teclas; el gatito camina encima del que suena */
static void centro_pasos(uint32_t ahora)
{
    const patron_t *p = &tema.pat[tema.patron];
    int32_t i, r;
    for (i = 0; i < PASOS; i++) {
        uint8_t a = p->a[ui.pista][i];
        int32_t x = 2 + i * 15, v = PASO_VEL(a), aqui = estado.sonando && estado.paso == i, alto = v ? 8 + v * 9 : 35, y;
        uint16_t c = aqui ? K_CORAL : PASO_PROB(a) ? K_LIMA2 : K_LIMA;
        if (!v) cv_rect(x, 29, 12, 35, aqui ? K_CORAL : i % 4 ? K_LINEA : K_LINEA2);
        else {
            cv_rect(x, 29, 12, 35, K_LINEA);
            if (es_nota()) {                    /* la altura de la nota */
                y = 60 - clamp((p->n[ui.np][i] - 36) * 31 / 60, 0, 31);
                cv_rect(x, 29, 12, 35, K_LIMA2);
                cv_rect(x, y, 12, 1 + v, aqui ? K_CORAL : PASO_PROB(a) ? K_GRIS : K_LIMA);
            } else cv_rect(x, 64 - alto, 12, alto, c);
            for (r = 0; r < (int32_t)PASO_REP(a); r++)      /* las repeticiones: cortes */
                cv_rect(x + 12 * (r + 1) / ((int32_t)PASO_REP(a) + 1), 29, 1, 35, K_NEGRO);
        }
        if (ui.pg == PG_EDIT && i == ui.paso) cv_rect(x, 66, 12, 2, K_BLANCO);
    }
    i = estado.sonando ? 2 + estado.paso * 15 - 6 : 212;
    mascota(ahora, clamp(i, 0, 214), 27, 2);
}

static void centro_fx(void)
{
    int32_t i, x, y;
    if (!ui.sub) {                              /* cómo queda la onda después de DRIVE y CRUSH */
        int32_t d = tema.drive, c = tema.crush;
        for (i = 0; i < 48; i++) {
            float f = (float)(i % 24) / 24.0f * 6.2832f, s = f < 3.1416f ? f * (3.1416f - f) * .405f : -(f - 3.1416f) * (6.2832f - f) * .405f;
            s *= 1.0f + (float)d * .06f; s = s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s;
            y = (int32_t)(s * 26.0f);
            if (c) { int32_t q = 2 + c / 7; y = y / q * q; }
            punto(10 + i * 4, 34 - y, 3, K_LIMA);
        }
    } else {                                    /* los ecos que se apagan, y la sala detrás */
        int32_t h = 56, n;
        for (i = 0; i < 48; i++) {
            n = tema.helado ? 30 : (48 - i) * 30 / 48 - (100 - tema.sala) * i / 60;
            for (y = 0; y < n; y += 4) cv_rect(10 + i * 4, 62 - y, 2, 2, tema.helado ? K_GRIS : K_LINEA2);
        }
        static const uint8_t DIST[5] = {12, 20, 28, 36, 48};
        for (x = 10, n = 0; x < 200 && h > 3; x += DIST[tema.eco_t], n++) { cv_rect(x, 64 - h, 5, h, n & 1 ? K_BLANCO : K_LIMA); h = h * (tema.repite * 88 / 100 + (n ? 0 : 20)) / 100; }
    }
}

static void recta(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    int32_t x;
    for (x = x0; x < x1; x += 4) punto(x, y0 + (y1 - y0) * (x - x0) / (x1 - x0 ? x1 - x0 : 1), 3, K_LIMA);
}
static void centro_env(void)
{
    const notas_t *q = &tema.nt[ui.np];
    if (!ui.sub) {
        int32_t a = 10 + q->atq * 44 / 100, b = a + 4 + q->cae * 44 / 100, c = b + 30, d = c + 4 + q->suelta * 52 / 100, s = 62 - q->sos * 54 / 100;
        recta(10, 62, a, 8); recta(a, 8, b, s); recta(b, s, c, s); recta(c, s, d, 62);
    } else {                                    /* cuánto abre el filtro cada nota */
        int32_t i, b = 60 - q->corte * 40 / 100, h = q->fenv * 48 / 100;
        for (i = 0; i < 48; i++) {
            int32_t y = clamp(b - h * (48 - i) * (48 - i) / 2304, 4, 62), z;
            for (z = y; z < 64; z += 4) cv_rect(10 + i * 4, z, 2, 2, K_LIMA2);
            punto(10 + i * 4, y, 3, K_LIMA);
        }
    }
}
static void centro_lfo(void)
{
    static uint8_t rastro[48], r; static uint32_t t;
    int32_t i;
    if (plat_ms() - t > 30u) { t = plat_ms(); rastro[r] = (uint8_t)(34 - (int32_t)(estado.lfo[ui.np] * (float)(4 + tema.nt[ui.np].lfo_amt) * .25f)); r = (uint8_t)((r + 1) % 48); }
    for (i = 0; i < 48; i++) { uint8_t y = rastro[(r + i) % 48]; punto(10 + i * 4, y ? y : 34, i == 47 ? 6 : 3, i == 47 ? K_BLANCO : K_LIMA); }
}
static void centro_arp(uint32_t ahora)
{
    const notas_t *q = &tema.nt[ui.np];
    static const uint8_t V[N_ACORDES][4] = {{0, 0, 0, 0}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 10}, {0, 5, 7, 12}, {0, 12, 0, 12}, {0, 3, 7, 12}};
    static const uint8_t MS[5] = {24, 16, 12, 8, 6};
    int32_t i, n = 4 * (q->arp_oct + 1), aqui = (int32_t)(ahora / (15000u / tema.bpm * MS[q->arp_vel] / 12u + 1u)) % 16;
    for (i = 0; i < 16; i++) {
        int32_t k = q->arp == ARP_DOWN ? n - 1 - i % n : q->arp == ARP_UPDN ? (i % (2 * n - 2) < n ? i % (2 * n - 2) : 2 * n - 2 - i % (2 * n - 2)) : q->arp == ARP_RAND ? (i * 7 + 3) % n : i % n;
        int32_t y = 58 - (V[q->acorde][k % 4] + 12 * (k / 4)) * 48 / 36;
        cv_rect(10 + i * 12, y, 9, 5, !q->arp ? K_LINEA2 : estado.arpeando && i == aqui ? K_BLANCO : K_LIMA);
    }
}
static void centro_mezcla(void)
{
    static const char *const L[N_PISTAS] = {"K", "S", "C", "H", "O", "T", "1", "2", "3"};
    int32_t i, y;
    for (i = 0; i < N_PISTAS; i++) {
        int32_t v = i < N_GOLPES ? tema.gp[i].vol : tema.nt[i - N_GOLPES].vol, x = 10 + i * 22, n = estado.sonando || estado.voces ? estado.nivel[i] : 0, mudo = tema.mudas >> i & 1;
        for (y = 0; y < 11; y++)
            cv_rect(x, 44 - y * 4, 14, 3, y * 23 < n && !mudo ? K_LIMA : y * 10 < v ? (mudo ? K_LINEA : K_LINEA2) : K_NEGRO);
        letras(x + 2, 52, L[i], 2, 2, mudo ? K_LINEA2 : i == ui.pista ? K_LIMA : K_GRIS);
        if (mudo) cv_rect(x, 58, 14, 2, K_CORAL);
    }
}
static void centro_patrones(uint32_t ahora)
{
    int32_t i, t, k;
    char s[12];
    for (i = 0; i < N_PATRONES; i++) {          /* A..H: lleno si tiene algo, raya blanca si está en la cadena */
        int32_t x = 10 + i * 23, lleno = 0, es = i == tema.patron, va = estado.en_cola == i && (ahora / 160u) & 1u;
        for (t = 0; t < N_PISTAS; t++) for (k = 0; k < PASOS; k++) lleno |= PASO_VEL(tema.pat[i].a[t][k]);
        cv_rect(x, 0, 20, 22, es || va ? K_LIMA : lleno ? K_LINEA2 : K_LINEA);
        s[0] = (char)('A' + i); s[1] = 0;
        letras(x + 5, 4, s, 2, 2, es || va ? K_NEGRO : lleno ? K_BLANCO : K_GRIS);
        if (tema.cadena >> i & 1) cv_rect(x, 24, 20, 3, K_BLANCO);
    }
    letras(10, 33, "9COPY 10PASTE 11CLEAR", 1, 1, K_GRIS);
    letras(10, 45, "12RANDOM 13UNDO", 1, 1, K_GRIS);
    letras(10, 57, "BLACK KEYS: CHAIN", 1, 1, tema.cadena ? K_LIMA : K_GRIS);
    copiar(s, "CPU ", 12); numero((int32_t)plat_cpu_pct(), s + 4);
    for (i = 0; s[i]; i++) {}
    s[i] = '%'; s[i + 1] = 0;
    letras(150, 45, s, 1, 1, K_BLANCO);
    pila(124, 43, 0);
    copiar(s, "DROPS ", 12); numero((int32_t)plat_xruns(), s + 6);     /* las veces que el sonido no llegó a tiempo: tendría que ser 0 */
    letras(150, 57, s, 1, 1, plat_xruns() ? K_CORAL : K_GRIS);
}

static void centro_canciones(uint32_t ahora)    /* arriba las 8 tuyas, abajo las de fábrica y la nueva; el marco blanco es SELECT */
{
    int32_t i, k = ui.cursor;
    char s[16];
    for (i = 0; i < LUGARES; i++) {
        int32_t x = 10 + (i < N_CANCIONES ? i : i - N_CANCIONES) * 23, y = i < N_CANCIONES ? 1 : 21, es = i == ui.cancion, hay = i >= N_CANCIONES || ui.bpm_de[i];
        if (i == k) cv_rect(x - 2, y - 1, 24, 20, (ahora / 250u) & 1u ? K_BLANCO : K_GRIS);
        if (i == k) cv_rect(x - 1, y, 22, 18, K_NEGRO);
        cv_rect(x, y + 1, 20, 16, es ? K_LIMA : hay ? K_LINEA2 : K_LINEA);
        s[0] = i < N_CANCIONES ? (char)('1' + i) : i < N_CANCIONES + N_DEMOS ? NOMBRE_DEMO[i - N_CANCIONES][0] : '+'; s[1] = 0;
        letras(x + 5, y + 2, s, 2, 2, es ? K_NEGRO : hay ? K_BLANCO : K_GRIS);
    }
    if (k < N_CANCIONES) { copiar(s, "SONG 0", 16); s[5] = (char)('1' + k); }
    else copiar(s, k < N_CANCIONES + N_DEMOS ? NOMBRE_DEMO[k - N_CANCIONES] : "NEW SONG", 16);
    i = letras(10, 42, s, 2, 2, K_LIMA);
    if (k < N_CANCIONES) { if (ui.bpm_de[k]) numero(ui.bpm_de[k], s); letras(i + 14, 42, ui.bpm_de[k] ? s : "EMPTY", 2, 2, K_GRIS); }
    letras(10, 60, k == ui.cancion ? (ui.sucio ? "SAVE: KEEP YOUR CHANGES" : estado.sonando ? "PLAY: STOP" : "PLAY: START")
                   : k < N_CANCIONES && !ui.bpm_de[k] ? "SAVE: KEEP IT HERE" : "PLAY: OPEN AND START", 1, 1, K_BLANCO);
}

/* HOME, segunda vista: la banda del synth web. Cada pista tiene su músico: salta cuando suena lo suyo (los de las notas,
 * más alto cuanto más aguda), se duerme si no tiene nada que tocar en este patrón y se apaga si está silenciado */
static void dibujar_banda(uint32_t ahora)
{
    static uint8_t visto[N_PISTAS]; static uint32_t cuando[N_PISTAS];
    const patron_t *q = &tema.pat[tema.patron];
    int32_t i, k, x, y, ini, pico = 0, antes_y = -1;
    uint8_t base = (uint8_t)(osci_i - 250u);
    cv_begin(240, 144, K_NEGRO);
    for (i = 0; i < PASOS; i++) pixel3(1 + i * 5, 0, 3, estado.sonando && estado.paso == i ? K_LIMA : K_LINEA2);
    for (ini = base, i = 0; i < 80; i++)        /* la onda, detrás de todos */
        if (osci[(uint8_t)(base + i)] < 0 && osci[(uint8_t)(base + i + 1)] >= 0) { ini = base + i; break; }
    for (i = 0; i < 160; i++) { k = osci[(uint8_t)(ini + i)]; if (k < 0) k = -k; if (k > pico) pico = k; }
    if (pico > 250)
        for (x = 0; x < 80; x++) {
            y = clamp(12 - osci[(uint8_t)(ini + x * 2)] * 9 / (pico > 9000 ? pico : 9000), 2, 22);
            if (antes_y < 0) antes_y = y;
            cv_rect(x * 3, (antes_y < y ? antes_y : y) * 3, 3, ((antes_y < y ? y - antes_y : antes_y - y) + 1) * 3, RGB(116, 128, 0));
            antes_y = y;
        }
    for (k = 0; k < N_PISTAS; k++) {
        static const uint8_t ORDEN[N_PISTAS] = {P_CLAP, P_OPEN, P_TOM, P_N2, P_KICK, P_SNARE, P_HAT, P_N1, P_N3};
        int32_t p = ORDEN[k], mudo = tema.mudas >> p & 1, pasos = 0, salto, activo, duerme, r;
        const musico_t *m = &BANDA[p];
        uint16_t c = mudo ? K_LINEA2 : K_LIMA;
        uint32_t hace;
        if (visto[p] != estado.toques[p]) { visto[p] = estado.toques[p]; cuando[p] = ahora; }
        hace = ahora - cuando[p]; activo = cuando[p] && hace < 140u;
        for (i = 0; i < PASOS; i++) pasos |= PASO_VEL(q->a[p][i]);
        duerme = !activo && (mudo || !pasos || !estado.sonando) && !(cuando[p] && hace < 1500u);
        salto = !activo ? 0 : p < P_N1 ? 2 : 2 + (estado.altura[p] % 24) / 6;
        if (!activo && !duerme && (ahora / 600u + (uint32_t)p * 3u) % 5u == 0) salto = 1;       /* respiran, cada uno a su ritmo */
        x = m->x; y = (m->fila ? 36 : 19) - salto;
        for (i = 0; i < 10; i++) cv_rect(x * 3, (y + i) * 3, 30, 3, K_NEGRO);   /* la onda pasa por detrás */
        musico(m->cuerpo, 10, x, y, activo || duerme || (ahora + (uint32_t)p * 1300u) % 4000u < 140u, c);
        musico(m->inst, 6, x + 10 + (activo ? 1 : 0), (m->fila ? 40 : 23), 0, mudo ? K_LINEA2 : K_BLANCO);
        if (activo) {                           /* el instrumento suelta ondas de sonido */
            r = 1 + (int32_t)hace / 45; i = m->fila ? 40 : 23;
            if (x + 14 + r < 80) pixel3(x + 14 + r, i - r, 1, K_BLANCO);
            pixel3(x + 13, i - 2 - r, 1, K_BLANCO); pixel3(x + 11, i - 1 - r, 1, K_BLANCO);
        }
        if (duerme && !mudo && (ahora / 700u + (uint32_t)p) & 1u) { pixel3(x + 9, y - 1, 1, K_GRIS); pixel3(x + 11, y - 3, 1, K_GRIS); }
        if (ui.pista == p) pixel3(x + 3, m->fila ? 47 : 30, 3, K_BLANCO);       /* la pista elegida */
    }
    aviso(ahora);
    cv_blit(0, 48);
}

/* HOME, tercera vista: visuales a pantalla completa, para filmar. Cada pista dispara lo suyo: el bombo un anillo que
 * crece desde el centro y hace latir el fondo, caja y palmas una explosión de chispas, los hats destellos sueltos, el tom
 * un anillo coral, y las notas bloques que cruzan de derecha a izquierda a la altura de su nota, cada pista con su color.
 * Detrás, la onda; abajo, el gatito. El lienzo no llega a 240 x 240: se dibuja dos veces, la mitad de arriba y la de abajo */
#define N_VIS 72
enum { V_ANILLO, V_CHISPA, V_BLOQUE, V_DESTELLO };
typedef struct { int16_t x, y, vx, vy; uint16_t vida, dura, c; uint8_t tipo, tam; } vis_t;      /* x, y en 1/16 de píxel */
static vis_t vis[N_VIS];
static int32_t vis_oy;                          /* qué mitad se está dibujando */
static uint32_t vis_azar = 0x9E3779B9u;
static const int8_t CIRCULO[32][2] = {
    {64, 0}, {63, 12}, {59, 24}, {53, 36}, {45, 45}, {36, 53}, {24, 59}, {12, 63}, {0, 64}, {-12, 63}, {-24, 59},
    {-36, 53}, {-45, 45}, {-53, 36}, {-59, 24}, {-63, 12}, {-64, 0}, {-63, -12}, {-59, -24}, {-53, -36}, {-45, -45},
    {-36, -53}, {-24, -59}, {-12, -63}, {0, -64}, {12, -63}, {24, -59}, {36, -53}, {45, -45}, {53, -36}, {59, -24}, {63, -12}};
static uint32_t vis_dado(uint32_t n) { vis_azar ^= vis_azar << 13; vis_azar ^= vis_azar >> 17; vis_azar ^= vis_azar << 5; return vis_azar % n; }
static void vr(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { cv_rect(x, y - vis_oy, w, h, c); }
static uint16_t tenue(uint16_t c)               /* el mismo color, apagándose */
{
    return c == K_LIMA ? K_LIMA2 : c == K_CORAL ? RGB(112, 34, 20) : c == K_ROSA ? RGB(112, 62, 82) : c == K_BLANCO ? K_GRIS : K_LINEA;
}
static void vis_poner(int tipo, int32_t x, int32_t y, int32_t vx, int32_t vy, uint32_t dura, uint16_t c, int32_t tam)
{
    int32_t i, k = 0;
    for (i = 0; i < N_VIS; i++) {               /* un lugar libre, o el que menos vida le queda */
        if (!vis[i].dura) { k = i; break; }
        if (vis[i].dura - vis[i].vida < vis[k].dura - vis[k].vida) k = i;
    }
    vis[k].tipo = (uint8_t)tipo; vis[k].x = (int16_t)(x * 16); vis[k].y = (int16_t)(y * 16);
    vis[k].vx = (int16_t)vx; vis[k].vy = (int16_t)vy; vis[k].vida = 0; vis[k].dura = (uint16_t)dura; vis[k].c = c; vis[k].tam = (uint8_t)tam;
}
static void vis_estallido(int32_t x, int32_t y, int32_t n, int32_t vel, uint32_t dura, uint16_t c, int32_t tam)
{
    int32_t i;
    for (i = 0; i < n; i++) {
        int32_t d = (int32_t)((uint32_t)(i * 32 / n) + vis_dado(3)) & 31, v = vel / 2 + (int32_t)vis_dado((uint32_t)vel);
        vis_poner(V_CHISPA, x, y, CIRCULO[d][0] * v / 64, CIRCULO[d][1] * v / 64, dura, c, tam);
    }
}
static void dibujar_visuales(uint32_t ahora)
{
    static uint8_t visto[N_PISTAS]; static uint32_t antes, latido, ultimo, quieto;
    static int8_t onda_y[80];
    static const uint16_t COLOR_NOTA[N_NOTAS] = {K_LIMA, K_CORAL, K_ROSA};
    uint32_t dt = antes && ahora - antes < 200u ? ahora - antes : 33u;
    int32_t i, k, p, mitad;
    antes = ahora;
    for (p = 0; p < N_PISTAS; p++) {            /* lo que sonó desde el cuadro anterior */
        int32_t n = (uint8_t)(estado.toques[p] - visto[p]);
        visto[p] = estado.toques[p];
        if (!n || n > 8) continue;              /* (más de 8: recién llegamos, no es un golpe) */
        ultimo = ahora;
        switch (p) {
        case P_KICK: vis_poner(V_ANILLO, 120, 120, 0, 0, 520, K_LIMA, 118); latido = ahora; break;
        case P_SNARE: vis_estallido(120, 120, 16, 64, 480, K_BLANCO, 6); break;
        case P_CLAP: vis_estallido(60 + (int32_t)vis_dado(120), 60 + (int32_t)vis_dado(120), 12, 48, 400, K_CORAL, 5); break;
        case P_HAT: for (i = 0; i < 2; i++) vis_poner(V_DESTELLO, 12 + (int32_t)vis_dado(216), 12 + (int32_t)vis_dado(216), 0, 0, 130, K_BLANCO, 2); break;
        case P_OPEN: for (i = 0; i < 5; i++) vis_poner(V_DESTELLO, 12 + (int32_t)vis_dado(216), 12 + (int32_t)vis_dado(216), 0, 0, 380, K_LIMA, 3); break;
        case P_TOM: vis_poner(V_ANILLO, 60 + (int32_t)vis_dado(120), 60 + (int32_t)vis_dado(120), 0, 0, 420, K_CORAL, 56); break;
        default:                                /* las notas: más arriba cuanto más aguda; un acorde, apilado */
            for (i = 0; i < n && i < 3; i++) {
                int32_t y = 204 - (estado.altura[p] % 36) * 5 - i * 10;
                vis_poner(V_BLOQUE, 240, y, -40 - (int32_t)tema.bpm / 4, 0, 2600, COLOR_NOTA[p - P_N1], 0);
                vis_poner(V_DESTELLO, 228, y + 3, 0, 0, 200, K_BLANCO, 3);
            }
        }
    }
    if (!estado.sonando && ahora - ultimo > 2500u && ahora - quieto > 1600u) {      /* quieto: respira despacio */
        quieto = ahora; vis_poner(V_ANILLO, 120, 120, 0, 0, 1500, K_LINEA2, 70);
    }
    for (i = 0; i < N_VIS; i++) {               /* moverlos */
        vis_t *v = &vis[i];
        if (!v->dura) continue;
        v->vida = (uint16_t)(v->vida + dt);
        if (v->vida >= v->dura) { v->dura = 0; continue; }
        v->x = (int16_t)(v->x + v->vx * (int32_t)dt / 16); v->y = (int16_t)(v->y + v->vy * (int32_t)dt / 16);
        if (v->tipo == V_CHISPA) { v->vx = (int16_t)(v->vx * 15 / 16); v->vy = (int16_t)(v->vy * 15 / 16 + 1); }
        if (v->tipo == V_BLOQUE && v->x < -40 * 16) v->dura = 0;
    }
    {                                           /* la onda, una vez por cuadro */
        uint8_t base = (uint8_t)(osci_i - 250u), ini = base;
        int32_t pico = 0;
        for (i = 0; i < 80; i++)
            if (osci[(uint8_t)(base + i)] < 0 && osci[(uint8_t)(base + i + 1)] >= 0) { ini = (uint8_t)(base + i); break; }
        for (i = 0; i < 160; i++) { k = osci[(uint8_t)(ini + i)]; if (k < 0) k = -k; if (k > pico) pico = k; }
        for (i = 0; i < 80; i++) onda_y[i] = (int8_t)(pico > 250 ? clamp(-osci[(uint8_t)(ini + i * 2)] * 13 / (pico > 9000 ? pico : 9000), -13, 13) : 0);
    }
    for (mitad = 0; mitad < 2; mitad++) {
        uint32_t desde = ahora - latido;
        vis_oy = mitad * 120;
        cv_begin(240, 120, latido && desde < 90u ? RGB(24, 28, 0) : K_NEGRO);
        for (i = 0; i < 80; i++) {
            int32_t a = onda_y[i ? i - 1 : 0], b = onda_y[i];
            vr(i * 3, 120 + (a < b ? a : b) * 3, 3, ((a < b ? b - a : a - b) + 2) * 3, RGB(64, 74, 0));
        }
        k = latido && desde < 200u ? 14 - (int32_t)desde * 10 / 200 : 4;      /* el corazón: late con el bombo */
        vr(120 - k / 2, 120 - k / 2, k, k, latido && desde < 200u ? K_LIMA : K_LINEA2);
        for (i = 0; i < N_VIS; i++) {
            const vis_t *v = &vis[i];
            int32_t x, y, t, d, r;
            uint16_t c;
            if (!v->dura) continue;
            x = v->x / 16; y = v->y / 16; t = v->vida * 100 / v->dura;
            c = t > 60 ? tenue(v->c) : v->c;
            switch (v->tipo) {
            case V_ANILLO:                      /* crece rápido y frena; los puntos se achican */
                r = v->tam * (100 * 100 - (100 - t) * (100 - t)) / 10000;
                d = 9 - t * 6 / 100;
                for (k = 0; k < 32; k++) vr(x + CIRCULO[k][0] * r / 64 - d / 2, y + CIRCULO[k][1] * r / 64 - d / 2, d, d, c);
                break;
            case V_CHISPA: vr(x, y, v->tam, v->tam, c); break;
            case V_DESTELLO:                    /* una crucecita */
                d = t < 50 ? v->tam * 2 : v->tam;
                vr(x - d, y, d * 2 + 2, 2, c); vr(x, y - d, 2, d * 2 + 2, c);
                break;
            default:                            /* bloque con su estela */
                vr(x, y, 24, 9, c); vr(x + 24, y + 2, 16, 5, tenue(v->c)); vr(x + 40, y + 3, 12, 3, K_LINEA2);
            }
        }
        if (mitad) {
            if (!estado.sonando && ahora - ultimo > 2500u) letras(120 - ancho("PRESS PLAY", 1) / 2, 34, "PRESS PLAY", 1, 1, K_GRIS);
            mascota(ahora, 108, 114, 2);
        } else aviso(ahora);
        cv_blit(0, (uint32_t)vis_oy);
    }
}

static void dibujar_centro(uint32_t ahora)
{
    cv_begin(240, 68, K_NEGRO);
    switch (ui.pg) {
    case PG_HOME: centro_onda(); mascota(ahora, 186, 66, 4); break;
    case PG_SEQ: case PG_EDIT: centro_pasos(ahora); break;
    case PG_FX: centro_fx(); break;
    case PG_ENV: centro_env(); break;
    case PG_LFO: centro_lfo(); break;
    case PG_ARP: centro_arp(ahora); break;
    case PG_SEL: centro_mezcla(); break;
    case PG_SONG: centro_canciones(ahora); break;
    default: centro_patrones(ahora); break;
    }
    if (ui.pg != PG_HOME && ui.pg != PG_SEQ && ui.pg != PG_EDIT) mascota(ahora, 211, 64, 2);
    aviso(ahora);
    cv_blit(0, 46);
}

static void dibujar_secuencia(void)
{
    const patron_t *q = &tema.pat[tema.patron];
    int32_t f, p;
    cv_begin(240, 80, K_NEGRO);
    for (f = 0; f < N_PISTAS; f++) {
        int mia = ui.pista == f, mudo = tema.mudas >> f & 1;
        int32_t y = 2 + f * 8 + (f >= N_GOLPES ? 4 : 0);
        if (mia) cv_rect(10, y, 6, 6, K_LIMA);
        else cv_rect(12, y + 2, 2, 2, mudo ? K_CORAL : K_LINEA2);
        for (p = 0; p < PASOS; p++) {
            uint8_t a = q->a[f][p];
            int32_t v = PASO_VEL(a), x = 24 + p * 12 + (p / 4) * 4;
            int aqui = estado.sonando && estado.paso == p;
            uint16_t c = v ? (mudo ? RGB(150, 56, 40) : aqui ? K_BLANCO : mia || f >= N_GOLPES ? (v > 1 ? K_LIMA : K_LIMA2) : v > 1 ? K_GRIS : K_LINEA2)
                           : aqui ? (mia ? K_CORAL : RGB(96, 34, 24)) : mia ? K_LINEA2 : K_LINEA;
            cv_rect(x, y, 10, 6, c);
            if (v && PASO_REP(a)) cv_rect(x + 5, y, 1, 6, K_NEGRO);
        }
    }
    cv_blit(0, 114);
}

static void dibujar_perillas(uint32_t ahora)
{
    const perilla_t *p = perillas();
    int32_t i, k;
    cv_begin(240, 46, K_NEGRO);
    for (i = 0; i < 4; i++) {
        int32_t x = 10 + i * 57, viva = ahora < ui.tocada[i], v = leer(&p[i]);
        char t[8];
        if (v < 0) continue;                    /* la altura de un paso de batería: no hay */
        if (p[i].lista || p[i].donde == 'A') {  /* una lista: el nombre arriba y lo elegido abajo */
            letras(x, 4, p[i].nombre, 2, 2, K_GRIS);
            if (p[i].lista) copiar(t, p[i].lista[v], 8);
            else { copiar(t, T_RAIZ[v % 12], 8); for (k = 0; t[k]; k++) {} t[k] = (char)('0' + clamp(v / 12 - 1, 0, 9)); t[k + 1] = 0; }
            letras(x, 24, t, 2, 2, viva ? K_LIMA : K_BLANCO);
            continue;
        }
        numero(v, t);
        letras(x, 4, viva ? t : p[i].nombre, 2, 2, viva ? K_LIMA : K_GRIS);
        for (k = 0; k < 12; k++)                /* el valor, en doce rayitas */
            cv_rect(x + k * 4, 24, 2, 14, k * p[i].max < v * 12 ? (viva ? K_LIMA : K_BLANCO) : K_LINEA);
    }
    cv_blit(0, 194);
}

/* Lector de pantalla (announce.c de fm1-base): una computadora que escucha por USB dice en voz alta la página, la pista,
 * su sonido, la perilla que se mueve y PLAY. Si nadie escucha, no hace nada */
static void pegar(char *d, const char *s, uint32_t n)
{
    uint32_t i = 0;
    while (d[i]) i++;
    if (i && i + 2u < n) { d[i++] = ' '; d[i] = 0; }
    copiar(d + i, s, n - i);
}
static void valor(const perilla_t *k, char *t)
{
    int v = leer(k), i;
    if (v < 0) copiar(t, "NONE", 8);
    else if (k->lista) copiar(t, k->lista[v], 8);
    else if (k->donde == 'A') { copiar(t, T_RAIZ[v % 12], 8); for (i = 0; t[i]; i++) {} t[i] = (char)('0' + clamp(v / 12 - 1, 0, 9)); t[i + 1] = 0; }
    else numero(v, t);
}
static void lector(uint32_t ahora)
{
    static uint8_t antes[10];
    static int16_t vals[4];
    static const char *const PAGINA[N_PG] = {"HOME", "SEQ", "FX", "ENV", "LFO", "ARP", "MIX", "EDIT", "GLO", "SONGS"};
    const perilla_t *k = perillas();
    char s[96], v[8];
    uint32_t i, donde;
    int nueva;
    if (!ann_on()) { antes[9] = 0; return; }
    donde = (uint32_t)ann_where() | !antes[9];
    {
        const uint8_t hoy[10] = {(uint8_t)(ui.pg * 2 + ui.sub), ui.pista, (uint8_t)(es_nota() ? tema.nt[ui.np].sonido : tema.gp[ui.pista].kit),
                                 ui.pg == PG_EDIT ? ui.paso : 0, ui.pg == PG_SONG ? ui.cursor : 0, tema.patron, estado.sonando, tema.bpm, 0, 1};
        s[0] = 0;
        nueva = donde || hoy[0] != antes[0] || hoy[1] != antes[1];
        if (donde || hoy[0] != antes[0]) { pegar(s, PAGINA[ui.pg], sizeof s); if (ui.sub) pegar(s, "2", sizeof s); }
        if (donde || hoy[1] != antes[1]) pegar(s, PISTA[ui.pista], sizeof s);
        if (nueva || hoy[2] != antes[2]) pegar(s, es_nota() ? NOMBRE_SONIDO[tema.nt[ui.np].sonido] : NOMBRE_KIT[ui.pista][tema.gp[ui.pista].kit], sizeof s);
        if (ui.pg == PG_EDIT && (nueva || hoy[3] != antes[3])) { pegar(s, "STEP", sizeof s); numero(ui.paso + 1, v); pegar(s, v, sizeof s); }
        if (ui.pg == PG_SONG && (nueva || hoy[4] != antes[4])) {
            if (ui.cursor < N_CANCIONES) { pegar(s, "SONG", sizeof s); numero(ui.cursor + 1, v); pegar(s, v, sizeof s); if (!ui.bpm_de[ui.cursor]) pegar(s, "EMPTY", sizeof s); }
            else pegar(s, ui.cursor < N_CANCIONES + N_DEMOS ? NOMBRE_DEMO[ui.cursor - N_CANCIONES] : "NEW SONG", sizeof s);
        }
        if (donde || (!tema.cadena && hoy[5] != antes[5])) { pegar(s, "PATTERN", sizeof s); v[0] = (char)('A' + tema.patron); v[1] = 0; pegar(s, v, sizeof s); }
        if (donde || hoy[6] != antes[6]) pegar(s, estado.sonando ? "PLAY" : "STOP", sizeof s);
        if (donde || hoy[7] != antes[7]) { numero(tema.bpm, v); pegar(s, v, sizeof s); pegar(s, "BPM", sizeof s); }
        for (i = 0; i < 10u; i++) antes[i] = hoy[i];
    }
    for (i = 0; i < 4u; i++) {                  /* las perillas: la que se movió, o las cuatro en una página nueva */
        int x = leer(&k[i]);
        if (nueva || x != vals[i]) { valor(&k[i], v); pegar(s, k[i].nombre, sizeof s); pegar(s, v, sizeof s); }
        vals[i] = (int16_t)x;
    }
    if (s[0]) { if (nueva) ann_say(s, 0, ANN_NOW); else ann_later(s, ANN_NOW, 150, ahora); }
    ann_tick(ahora);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, K_NEGRO);
    todo();
}

void app_frame(void)
{
    static uint32_t centro_t, paso_visto, viva_antes; static uint8_t patron_visto = 255, en_vista;
    uint32_t ahora = plat_ms(), i, p = estado.sonando ? estado.paso : 99u, viva = 0;
    controles();
    if (p != paso_visto) { paso_visto = p; ui.sec = 1; }
    if (tema.patron != patron_visto) { patron_visto = tema.patron; ui.cab = ui.sec = ui.per = 1; }
    for (i = 0; i < 4u; i++) if (ahora < ui.tocada[i]) viva |= 1u << i;
    if (viva != viva_antes) { viva_antes = viva; ui.per = 1; }
    motor_parlante = plat_headphones() == 0;      /* sin auriculares: el parlante (-1, sin dato: como con auriculares) */
    { static int pila_antes = -2; int b = plat_battery(); if (b != pila_antes) { pila_antes = b; ui.cab = 1; } }
    {                                           /* 0 las páginas, 1 la banda, 2 los visuales (toda la pantalla) */
        uint8_t vista = ui.pg == PG_HOME ? ui.banda : 0;
        if (vista != en_vista) {
            if (vista == 2 || en_vista == 2) { lcd_fill(0, 0, 240, 240, K_NEGRO); todo(); }
            else lcd_fill(0, 46, 240, 148, K_NEGRO);
            en_vista = vista; centro_t = 0;
        }
    }
    if (en_vista) ui.sec = 0;
    if (en_vista == 2) ui.cab = ui.per = 0;
    if (ui.cab) { ui.cab = 0; dibujar_cabecera(); }
    if (ui.sec) { ui.sec = 0; dibujar_secuencia(); }
    if (ui.per) { ui.per = 0; dibujar_perillas(ahora); }
    lector(ahora);
    if (ahora - centro_t >= (en_vista == 2 ? 40u : 33u)) {
        centro_t = ahora; ui.med = 0;
        if (en_vista == 2) dibujar_visuales(ahora); else if (en_vista) dibujar_banda(ahora); else dibujar_centro(ahora);
    }
}

#ifdef PLAT_HOST
int app_expect(const char *que, int *v)
{
    const patron_t *p = &tema.pat[tema.patron];
    int i, t = 0, k = 0;
    if (!strcmp(que, "sonando")) *v = estado.sonando;
    else if (!strcmp(que, "paso")) *v = estado.paso;
    else if (!strcmp(que, "voces")) *v = estado.voces;
    else if (!strcmp(que, "arpeando")) *v = estado.arpeando;
    else if (!strcmp(que, "bombos")) *v = (int)estado.bombos;
    else if (!strcmp(que, "pista")) *v = ui.pista;
    else if (!strcmp(que, "pagina")) *v = ui.pg * 10 + ui.sub;
    else if (!strcmp(que, "patron")) *v = tema.patron;
    else if (!strcmp(que, "cadena")) *v = tema.cadena;
    else if (!strcmp(que, "mudas")) *v = tema.mudas;
    else if (!strcmp(que, "sucio")) *v = ui.sucio;
    else if (!strcmp(que, "cancion")) *v = ui.cancion;
    else if (!strcmp(que, "cursor")) *v = ui.cursor;
    else if (!strcmp(que, "banda")) *v = ui.banda;
    else if (!strcmp(que, "estilo")) *v = tema.estilo;
    else if (!strcmp(que, "swing")) *v = tema.swing;
    else if (sscanf(que, "fuerza%d.%d", &t, &k) == 2) *v = PASO_VEL(p->a[t % N_PISTAS][k % PASOS]);
    else if (sscanf(que, "toques%d", &i) == 1) *v = estado.toques[i % N_PISTAS];
    else if (sscanf(que, "bpm_de%d", &i) == 1) *v = ui.bpm_de[(i - 1) & 7];
    else if (!strcmp(que, "bpm")) *v = tema.bpm;
    else if (!strcmp(que, "octava")) *v = tema.octava;
    else if (!strcmp(que, "bytes")) *v = (int)sizeof tema;
    else if (sscanf(que, "perilla%d", &i) == 1) *v = leer(&perillas()[(i - 1) & 3]);
    else if (sscanf(que, "sonido%d", &i) == 1) *v = tema.nt[(i - 1) % 3].sonido;
    else if (sscanf(que, "kit%d", &i) == 1) *v = tema.gp[i % N_GOLPES].kit;
    else if (sscanf(que, "nota%d.%d", &t, &k) == 2) *v = p->n[(t - 1) % 3][k % PASOS];
    else if (sscanf(que, "a%d.%d", &t, &k) == 2) *v = p->a[t % N_PISTAS][k % PASOS];
    else if (!strcmp(que, "llenos")) { for (*v = 0, t = 0; t < N_PISTAS; t++) for (k = 0; k < PASOS; k++) *v += PASO_VEL(p->a[t][k]) != 0; }
    else return 0;
    return 1;
}
#endif
