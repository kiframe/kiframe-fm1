/* Kiframe Synth para el FM-1: controles y pantalla.
 *   teclas      tocan · PRESET cambia el sonido · K1 filtro · K2 resonancia · K3 eco · K4 repeticiones
 *   ALGO        BPM · OCT- / OCT+ octava · PLAY arranca y para · SAVE guarda · HOME vuelve a tocar
 *   SEQ         las 16 teclas blancas son los 16 pasos; SELECT (o las 4 primeras negras) elige la pista
 *   REC         con PLAY andando, lo que tocás queda en la pista de notas */
#include "motor.h"
#include "dibujo.h"

static const char *const PISTA[N_PISTAS] = {"KICK", "SNARE", "HAT", "NOTE"};
static const uint8_t BLANCAS[16] = PLAT_WHITE_KEYS, NEGRAS[11] = PLAT_BLACK_KEYS;

static struct {
    uint32_t teclas, botones;
    uint8_t nota_de[NKEYS];             /* la nota con que se apretó cada tecla: la octava puede cambiar en el medio */
    uint8_t sonando_tecla[NKEYS];
    uint8_t seq, pista, rec, sucio;
    uint8_t ultima;                     /* última nota tocada: la que escribe un paso nuevo de NOTE */
    char aviso[2][16];
    uint32_t aviso_hasta, quieto_desde, tocada[4];
    uint8_t cab, sec, per;              /* qué parte hay que volver a dibujar */
} ui;

static void copiar(char *d, const char *s, uint32_t n)
{
    uint32_t i;
    for (i = 0; i + 1u < n && s && s[i]; i++) d[i] = s[i];
    d[i] = 0;
}
static void numero(int32_t v, char *b)
{
    char t[8]; int n = 0;
    do t[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 7);
    while (n) *b++ = t[--n];
    *b = 0;
}
void app_say(const char *a, const char *b)
{
    copiar(ui.aviso[0], a, 16); copiar(ui.aviso[1], b, 16);
    ui.aviso_hasta = plat_ms() + 1200u;
}
static int bus_editado(void) { return ui.seq ? SEC : VIVO; }

/* ------------------------------------------------------------ contrato --- */
void app_init(void)
{
    if (plat_store_load(OBJ_SETTINGS, &tema, sizeof tema) != (int)sizeof tema || !tema_valido(&tema))
        tema_de_fabrica();
    motor_inicio();
    ui.ultima = 60;
}
void app_panic(void) { motor_silencio(); }
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt; int puerto;
    while (plat_midi_in(&pkt, &puerto)) {   /* MIDI de afuera: notas al sonido en vivo */
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        if (st == 0x90u && d2) nota_on_audio((int)d1, (int)d2);
        else if (st == 0x80u || st == 0x90u) nota_off_audio((int)d1);
    }
    motor_render(lr, n, (float)master_q12 / 4096.0f);
}

/* ------------------------------------------------------------ controles --- */
static void girar(uint8_t *v, int32_t d, int32_t lo, int32_t hi) { *v = (uint8_t)clamp(*v + d, lo, hi); ui.sucio = 1; }

static void soltar_todo(void)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        if (ui.sonando_tecla[k]) { nota_off(ui.nota_de[k]); ui.sonando_tecla[k] = 0; }
}
static void elegir_pista(int p) { ui.pista = (uint8_t)p; ui.cab = ui.sec = 1; }

static void tecla_abajo(uint32_t k)
{
    uint32_t i;
    if (ui.seq) {
        for (i = 0; i < 16; i++)
            if (BLANCAS[i] == k) {
                if (ui.pista == P_NOTA) tema.nota[i] = tema.nota[i] >= 0 ? -1 : (int8_t)ui.ultima;
                else tema.golpe[ui.pista][i] ^= 1u;
                ui.sucio = ui.sec = 1;
            }
        for (i = 0; i < N_PISTAS; i++)
            if (NEGRAS[i] == k) { elegir_pista((int)i); if (i < P_NOTA) tocar_golpe((int)i); }
        return;
    }
    i = (uint32_t)(53 + (int32_t)k + 12 * tema.octava);     /* la primera tecla es un fa (MIDI 53) */
    ui.nota_de[k] = ui.ultima = (uint8_t)i; ui.sonando_tecla[k] = 1;
    nota_on((int)i, 100);
    plat_midi_out(0x09u | 0x90u << 8 | i << 16 | 100u << 24);
    if (ui.rec && estado.sonando) { tema.nota[paso_mas_cercano()] = (int8_t)i; ui.sucio = ui.sec = 1; }
}
static void tecla_arriba(uint32_t k)
{
    if (!ui.sonando_tecla[k]) return;
    ui.sonando_tecla[k] = 0;
    nota_off(ui.nota_de[k]);
    plat_midi_out(0x08u | 0x80u << 8 | (uint32_t)ui.nota_de[k] << 16);
}

static void boton(uint32_t b)
{
    char t[4];
    switch (b) {
    case B_PLAY:
        pedir_play(!estado.sonando); ui.sec = 1;
        if (estado.sonando) ui.rec = 0;
        break;
    case B_REC: ui.rec ^= 1u; app_say(ui.rec ? "REC ON" : "REC OFF", ""); break;
    case B_SEQ: ui.seq ^= 1u; soltar_todo(); ui.cab = ui.sec = ui.per = 1; break;
    case B_HOME: ui.seq = 0; ui.cab = ui.sec = ui.per = 1; break;
    case B_OCTDN: case B_OCTUP:
        tema.octava = (int8_t)clamp(tema.octava + (b == B_OCTUP ? 1 : -1), -2, 2);
        t[0] = tema.octava < 0 ? '-' : '+'; t[1] = (char)('0' + (tema.octava < 0 ? -tema.octava : tema.octava)); t[2] = 0;
        app_say("OCT", t); ui.sucio = 1;
        break;
    case B_SAVE:
        if (plat_store_save(OBJ_SETTINGS, &tema, sizeof tema) == 0) { ui.sucio = 0; app_say("SAVED", ""); }
        else app_say("NOT SAVED", "");
        break;
    default: break;                     /* FX, ENV, LFO, EDIT, GLO, ARP, SEL: todavía sin función */
    }
}

static void controles(void)
{
    uint32_t t = plat_keys(), b = plat_buttons(), k, i, luces = 0, lt;
    int32_t e; int bus;
    if (t != ui.teclas || b != ui.botones) ui.quieto_desde = plat_ms();
    for (k = 0; k < NKEYS; k++) {
        if ((t & ~ui.teclas) >> k & 1u) tecla_abajo(k);
        if ((ui.teclas & ~t) >> k & 1u) tecla_arriba(k);
    }
    for (k = 0; k < NB; k++)
        if ((b & ~ui.botones) >> k & 1u) boton(k);
    ui.teclas = t; ui.botones = b;
    bus = bus_editado();
    if ((e = plat_enc(EN_PRESET)) != 0) {
        poner_sonido(bus, (int)((tema.sonido[bus] + (e % N_SONIDOS) + N_SONIDOS) % N_SONIDOS));
        ui.cab = ui.per = ui.sucio = 1;
    }
    if ((e = plat_enc(EN_SELECT)) != 0 && ui.seq) elegir_pista(clamp(ui.pista + e, 0, N_PISTAS - 1));
    if ((e = plat_enc(EN_ALGO)) != 0) { girar(&tema.bpm, e, BPM_MIN, BPM_MAX); ui.cab = 1; }
    for (i = 0; i < 4u; i++) {
        uint8_t *v = i == 0 ? &tema.corte[bus] : i == 1 ? &tema.res : i == 2 ? &tema.eco : &tema.repite;
        if ((e = plat_enc((int)(EN_K1 + i))) == 0) continue;
        girar(v, e * 2, 0, 100);
        ui.tocada[i] = plat_ms() + 900u; ui.per = 1;
    }
    /* luces: en SEQ, las blancas muestran los pasos de la pista y el que suena parpadea */
    luces = (estado.sonando ? 1u << B_PLAY : 0u) | (ui.seq ? 1u << B_SEQ : 0u) | (ui.rec ? 1u << B_REC : 0u) | (ui.sucio ? 1u << B_SAVE : 0u);
    lt = t;
    if (ui.seq) {
        lt = 1u << NEGRAS[ui.pista];
        for (i = 0; i < 16u; i++) {
            int on = ui.pista == P_NOTA ? tema.nota[i] >= 0 : tema.golpe[ui.pista][i];
            if (estado.sonando && estado.paso == i) on = !on;
            if (on) lt |= 1u << BLANCAS[i];
        }
    }
    plat_glow(1);
    plat_leds(luces, lt);
}
void app_input_only(void) { controles(); }

/* ------------------------------------------------------------- pantalla --- */
/* 0 cabecera · 50 onda y gatito · 132 secuenciador · 196 perillas */
static void dibujar_cabecera(void)
{
    char t[8];
    const char *n = ui.seq ? PISTA[ui.pista] : NOMBRE_SONIDO[tema.sonido[VIVO]];
    cv_begin(240, 50, K_NEGRO);
    letras(10, 10, n, 5, 4, K_LIMA);
    numero(tema.bpm, t);
    letras(230 - ancho(t, 3), 10, t, 3, 2, K_BLANCO);
    if (ui.seq && ui.pista == P_NOTA) {  /* en la pista de notas, con qué sonido toca */
        n = NOMBRE_SONIDO[tema.sonido[SEC]];
        letras(230 - ancho(n, 2), 34, n, 2, 2, K_LIMA);
    } else
        letras(230 - ancho("BPM", 2), 34, "BPM", 2, 2, K_GRIS);
    cv_blit(0, 0);
}

static void dibujar_onda(uint32_t ahora)
{
    int32_t x, y, medio = 40, ini, i, pico = 0;
    uint8_t base = (uint8_t)(osci_i - 200u);
    int despierto = estado.sonando, salto = 0;
    const char *const *cuadro = GATO_DUERME;
    cv_begin(240, 80, K_NEGRO);
    /* la onda arranca siempre en un cruce por cero: así se queda quieta */
    ini = base;
    for (i = 0; i < 100; i++)
        if (osci[(uint8_t)(base + i)] < 0 && osci[(uint8_t)(base + i + 1)] >= 0) { ini = base + i; break; }
    for (x = 0; x < 43; x++) {          /* una columna de puntos cada 4 píxeles */
        int32_t v = osci[(uint8_t)(ini + x * 2)], a = v < 0 ? -v : v;
        if (a > pico) pico = a;
        y = medio - (v * 34) / 13000;
        y = clamp(y, 2, 76) / 4 * 4;
        if (y != medio) {               /* el rastro, hasta la línea del medio */
            int32_t q = y < medio ? y + 4 : medio, h = y < medio ? medio : y - 4;
            for (; q <= h; q += 4) cv_rect(10 + x * 4, q, 2, 2, K_LIMA2);
        }
        punto(10 + x * 4, y, 3, pico > 300 || a > 300 ? K_LIMA : K_LINEA2);
    }
    if (ahora < ui.aviso_hasta) {
        int32_t w = ancho(ui.aviso[0], 2) + (ui.aviso[1][0] ? 12 + ancho(ui.aviso[1], 2) : 0);
        cv_rect(6, 2, w + 12, 22, K_LIMA);
        x = letras(12, 6, ui.aviso[0], 2, 2, K_NEGRO);
        if (ui.aviso[1][0]) letras(x + 12, 6, ui.aviso[1], 2, 2, K_NEGRO);
    } else if (ui.rec) {
        punto(10, 6, 8, (ahora / 400u) & 1u ? K_CORAL : K_LINEA2);
        letras(24, 4, "REC", 2, 2, K_CORAL);
    }
    /* parado, duerme hecho un ovillo; con PLAY se despierta, mueve la cola a tempo y cada tanto pestañea */
    if (despierto) {
        cuadro = estado.golpes & 1u ? GATO_SENTADO : GATO_COLA;
        if (ahora % 3700u < 140u) cuadro = GATO_PESTANEA;
        salto = estado.paso % 4 == 0 ? 3 : 0;
    }
    gato(cuadro, 186, 39 - salto, 4);
    if (!despierto) {
        uint32_t f = (ahora / 700u) % 3u;
        letras(212, 36, "Z", 2, 2, K_GRIS);
        if (f) letras(224, 22 , "Z", 2, 2, f == 2 ? K_GRIS : K_LINEA2);
    }
    cv_rect(186, 79, 46, 1, K_LINEA);
    cv_blit(0, 50);
}

static void dibujar_secuencia(void)
{
    int32_t f, p;
    cv_begin(240, 62, K_NEGRO);
    for (f = 0; f < N_PISTAS; f++) {
        int mia = ui.seq && ui.pista == f;
        int32_t y = 2 + f * 15;
        inicial(10, y, f, mia ? K_LIMA : K_GRIS);
        for (p = 0; p < PASOS; p++) {
            int on = f == P_NOTA ? tema.nota[p] >= 0 : tema.golpe[f][p], aqui = estado.sonando && estado.paso == p;
            int32_t x = 28 + p * 12 + (p / 4) * 4;
            uint16_t c = on ? (aqui ? K_BLANCO : f == P_NOTA ? K_LIMA : mia ? K_LIMA : K_GRIS) : aqui ? K_CORAL : mia ? K_LINEA2 : K_LINEA;
            if (on && f == P_NOTA) {    /* la altura de la nota, como una rayita que sube y baja */
                int32_t h = clamp((tema.nota[p] % 12) * 8 / 11, 0, 8);
                cv_rect(x, y, 10, 11, aqui ? K_CORAL : K_LIMA2);
                cv_rect(x, y + 8 - h, 10, 3, c);
            } else
                cv_rect(x, y, 10, 11, c);
        }
    }
    cv_blit(0, 132);
}

static void dibujar_perillas(uint32_t ahora)
{
    static const char *const N[4] = {"FILT", "RES", "ECHO", "FDBK"};
    uint8_t v[4] = {tema.corte[bus_editado()], tema.res, tema.eco, tema.repite};
    int32_t i, k;
    cv_begin(240, 46, K_NEGRO);
    for (i = 0; i < 4; i++) {
        int32_t x = 10 + i * 57, viva = ahora < ui.tocada[i];
        char t[8];
        numero(v[i], t);
        letras(x, 4, viva ? t : N[i], 2, 2, viva ? K_LIMA : K_GRIS);
        for (k = 0; k < 12; k++)        /* el valor, en doce rayitas */
            cv_rect(x + k * 4, 24, 2, 14, k * 100 < v[i] * 12 ? (viva ? K_LIMA : K_BLANCO) : K_LINEA);
    }
    cv_blit(0, 194);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, K_NEGRO);
    ui.cab = ui.sec = ui.per = 1;
    ui.quieto_desde = plat_ms();
}

void app_frame(void)
{
    static uint32_t onda_t, paso_visto, viva_antes;
    uint32_t ahora = plat_ms(), i, p = estado.sonando ? estado.paso : 99u, viva = 0;
    controles();
    if (p != paso_visto) { paso_visto = p; ui.sec = 1; }
    for (i = 0; i < 4u; i++) if (ahora < ui.tocada[i]) viva |= 1u << i;
    if (viva != viva_antes) { viva_antes = viva; ui.per = 1; }
    if (ui.cab) { ui.cab = 0; dibujar_cabecera(); }
    if (ui.sec) { ui.sec = 0; dibujar_secuencia(); }
    if (ui.per) { ui.per = 0; dibujar_perillas(ahora); }
    if (ahora - onda_t >= 33u) { onda_t = ahora; dibujar_onda(ahora); }
}

#ifdef PLAT_HOST
int app_expect(const char *que, int *v)
{
    if (!strcmp(que, "sonando")) *v = estado.sonando;
    else if (!strcmp(que, "paso")) *v = estado.paso;
    else if (!strcmp(que, "voces")) *v = estado.voces;
    else if (!strcmp(que, "sonido")) *v = tema.sonido[VIVO];
    else if (!strcmp(que, "sonido_sec")) *v = tema.sonido[SEC];
    else if (!strcmp(que, "bpm")) *v = tema.bpm;
    else if (!strcmp(que, "corte")) *v = tema.corte[VIVO];
    else if (!strcmp(que, "octava")) *v = tema.octava;
    else if (!strcmp(que, "sucio")) *v = ui.sucio;
    else if (!strncmp(que, "nota", 4)) *v = tema.nota[atoi(que + 4) % PASOS];
    else if (!strncmp(que, "kick", 4)) *v = tema.golpe[P_KICK][atoi(que + 4) % PASOS];
    else if (!strncmp(que, "hat", 3)) *v = tema.golpe[P_HAT][atoi(que + 3) % PASOS];
    else return 0;
    return 1;
}
#endif
