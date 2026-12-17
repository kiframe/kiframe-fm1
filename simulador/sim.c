/* SPDX-License-Identifier: MPL-2.0 · Copyright (C) 2026 Kiframe */
/* Simulador propio: corre la app entera en la Mac, sin FM-1. Lee un guion con los mismos comandos básicos que el de
 * fm1-base (wait, tap, press, release, key, turn, master, midi, shot, wav, wavstop, expect, reboot), guarda la pantalla
 * en PPM y el sonido en WAV.   Uso: sim GUION CARPETA */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "app.h"

/* la pantalla y los dibujos básicos: mismas funciones que device/gfx.c */
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static uint16_t lcd[240 * 240], cv_px[240 * 144];
static int32_t cv_w, cv_h;
static void lcd_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{ for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) lcd[j * 240 + i] = c; }
static void cv_begin(uint32_t w, uint32_t h, uint16_t c)
{ if (w * h > 240 * 144) { fprintf(stderr, "lienzo demasiado alto\n"); exit(1); } cv_w = (int32_t)w; cv_h = (int32_t)h; for (uint32_t i = 0; i < w * h; i++) cv_px[i] = c; }
static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{ for (int j = y < 0 ? 0 : y; j < y + h && j < cv_h; j++) for (int i = x < 0 ? 0 : x; i < x + w && i < cv_w; i++) cv_px[j * cv_w + i] = c; }
static void cv_blit(uint32_t x, uint32_t y)
{ if (x + cv_w > 240 || y + cv_h > 240) { fprintf(stderr, "fuera de la pantalla\n"); exit(1); } for (int j = 0; j < cv_h; j++) memcpy(&lcd[(y + j) * 240 + x], &cv_px[j * cv_w], (size_t)cv_w * 2); }

/* el lector de pantalla: con LECTOR=1 se escribe lo que diría */
#define ANN_NOW 1u
static int lector_on(void) { static int v = -1; if (v < 0) v = getenv("LECTOR") != 0; return v; }
static int ann_on(void) { return lector_on(); }
static int ann_where(void) { return 0; }
static void ann_say(const char *a, const char *b, uint32_t f) { (void)f; if (lector_on()) printf("dice: %s %s\n", a, b ? b : ""); }
static void ann_later(const char *s, uint32_t f, uint32_t q, uint32_t n) { (void)q; (void)n; ann_say(s, 0, f); }
static void ann_tick(uint32_t n) { (void)n; }
#include "../app/app.c"

static uint64_t ms_x256;                 /* el reloj sale del audio: 256 muestras por bloque */
static uint32_t teclas, botones, leds_b, leds_k, master = 3000;
static int32_t enc[NE];
static uint8_t flash[OBJ_NOBJ][3840]; static int flash_n[OBJ_NOBJ];
static uint32_t midi_cola[64], midi_w, midi_r, midi_sal;
uint32_t plat_ms(void) { return (uint32_t)(ms_x256 * 256000u / 44100u); }
uint32_t plat_buttons(void) { return botones; }
uint32_t plat_keys(void) { return teclas; }
int32_t plat_enc(int r) { int32_t v = enc[r]; enc[r] = 0; return v; }
uint32_t plat_master(void) { return master; }
void plat_leds(uint32_t b, uint32_t k) { leds_b = b; leds_k = k; }
uint32_t plat_cpu_pct(void) { return 0; }        /* en la Mac no se mide */
uint32_t plat_xruns(void) { return 0; }
static int enchufe = -1;
int plat_headphones(void) { return enchufe; }       /* el guion lo cambia con «jack 0» (parlante) o «jack 1» */
int plat_battery(void) { return 2; }              /* dos rayas, para ver el dibujo */
void plat_glow(int on) { (void)on; }
void plat_midi_out(uint32_t p) { (void)p; midi_sal++; }
int plat_midi_in(uint32_t *p, int *q) { if (midi_r == midi_w) return 0; *p = midi_cola[midi_r++ & 63u]; if (q) *q = PORT_USB; return 1; }
int plat_store_load(uint32_t o, void *d, uint32_t m) { if (!flash_n[o] || (uint32_t)flash_n[o] > m) return -1; memcpy(d, flash[o], (size_t)flash_n[o]); return flash_n[o]; }
int plat_store_size(uint32_t o) { return flash_n[o] ? flash_n[o] : -1; }
int plat_store_head(uint32_t o, void *d, uint32_t n) { if ((uint32_t)flash_n[o] < n || !n) return -1; memcpy(d, flash[o], n); return (int)n; }
int plat_store_save(uint32_t o, const void *s, uint32_t n) { if (n > 3840) return -1; memcpy(flash[o], s, n); flash_n[o] = (int)n; return 0; }

static FILE *video; static uint32_t video_n;
static FILE *wav; static uint32_t wav_n; static int32_t pico; static double audio_s; static const char *dir; static int fallos, linea;
static void wav_cab(void)
{ uint32_t d = wav_n * 4, r = d + 36, t = 16, sr = 44100, br = sr * 4; uint16_t f = 1, c = 2, al = 4, bi = 16;
  fseek(wav, 0, SEEK_SET); fwrite("RIFF", 1, 4, wav); fwrite(&r, 4, 1, wav); fwrite("WAVEfmt ", 1, 8, wav); fwrite(&t, 4, 1, wav); fwrite(&f, 2, 1, wav);
  fwrite(&c, 2, 1, wav); fwrite(&sr, 4, 1, wav); fwrite(&br, 4, 1, wav); fwrite(&al, 2, 1, wav); fwrite(&bi, 2, 1, wav); fwrite("data", 1, 4, wav); fwrite(&d, 4, 1, wav); }
static void bloque(void)
{
    static int cuadro; int32_t lr[512]; clock_t t = clock();
    app_render(lr, 256, master); audio_s += (double)(clock() - t) / CLOCKS_PER_SEC;
    for (int i = 0; i < 512; i++) {
        int32_t v = lr[i]; int16_t s = (int16_t)(v >> 8);
        if (v > 8388607 || v < -8388608) { fprintf(stderr, "el audio se pasa de 24 bits\n"); exit(1); }
        if (abs(v) > pico) pico = abs(v);
        if (wav) fwrite(&s, 2, 1, wav);
    }
    if (wav) wav_n += 256;
    ms_x256++;
    if (++cuadro % 3 == 0) app_frame(); else app_input_only();   /* ~57 cuadros por segundo */
    while (video && (uint64_t)video_n * 44100u < (uint64_t)wav_n * 30u) {   /* 30 cuadros por segundo de audio grabado */
        uint8_t px[240 * 240 * 3];
        for (int i = 0; i < 57600; i++) { uint16_t v = lcd[i]; px[i * 3] = (uint8_t)((v >> 11) * 255 / 31); px[i * 3 + 1] = (uint8_t)((v >> 5 & 63) * 255 / 63); px[i * 3 + 2] = (uint8_t)((v & 31) * 255 / 31); }
        fwrite(px, 1, sizeof px, video); video_n++;
    }
}
static void esperar(double ms) { static double debe; debe += ms * 44.1 / 256; while (debe >= 1) { bloque(); debe -= 1; } }
static int cual(const char *s, const char *const *n, int k) { for (int i = 0; i < k; i++) if (!strcmp(s, n[i])) return i; fprintf(stderr, "línea %d: no conozco %s\n", linea, s); exit(1); }
int main(int ac, char **av)
{
    static const char *const BN[] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC", "OCT-", "OCT+"};
    static const char *const EN[] = {"SELECT", "ALGO", "PRESET", "K1", "K2", "K3", "K4"};
    char l[256], c[32], a[64], b[64], d[64], ruta[1024]; FILE *f;
    if (ac < 3 || !(f = fopen(av[1], "r"))) return fprintf(stderr, "uso: sim GUION CARPETA\n"), 1;
    dir = av[2]; app_init(); app_ui_init();
    while (fgets(l, sizeof l, f)) {
        linea++; a[0] = b[0] = d[0] = 0;
        if (sscanf(l, "%31s %63s %63s %63s", c, a, b, d) < 1 || c[0] == '#') continue;
        if (!strcmp(c, "wait")) esperar(atof(a));
        else if (!strcmp(c, "press")) botones |= 1u << cual(a, BN, NB);
        else if (!strcmp(c, "release")) botones &= ~(1u << cual(a, BN, NB));
        else if (!strcmp(c, "tap")) { uint32_t m = 1u << cual(a, BN, NB); botones |= m; esperar(30); botones &= ~m; esperar(20); }
        else if (!strcmp(c, "key") || !strcmp(c, "tapkey")) {
            int k = a[0] == 'w' ? BLANCAS[atoi(a + 1) % 16] : a[0] == 'b' ? NEGRAS[atoi(a + 1) % 11] : atoi(a) % NKEYS;
            if (!strcmp(c, "tapkey")) { teclas |= 1u << k; esperar(40); teclas &= ~(1u << k); esperar(20); }
            else if (!strcmp(b, "down")) teclas |= 1u << k; else teclas &= ~(1u << k);
        } else if (!strcmp(c, "turn")) { int e = cual(a, EN, NE), n = atoi(b); double ms = d[0] ? atof(d) : 80; for (int i = 0; i < abs(n); i++) { enc[e] += n < 0 ? -1 : 1; esperar(ms); } }
        else if (!strcmp(c, "master")) { master = (uint32_t)atoi(a); esperar(40); }
        else if (!strcmp(c, "midi")) { uint32_t s = (uint32_t)strtoul(a, 0, 16); midi_cola[midi_w++ & 63u] = s >> 4 | s << 8 | (uint32_t)strtoul(b, 0, 16) << 16 | (uint32_t)strtoul(d, 0, 16) << 24; }
        else if (!strcmp(c, "shot")) {
            snprintf(ruta, sizeof ruta, "%s/%s", dir, a); FILE *p = fopen(ruta, "wb"); if (!p) return 1;
            fprintf(p, "P6 240 240 255\n"); for (int i = 0; i < 57600; i++) { uint16_t v = lcd[i]; fputc((v >> 11) * 255 / 31, p); fputc((v >> 5 & 63) * 255 / 63, p); fputc((v & 31) * 255 / 31, p); } fclose(p);
        } else if (!strcmp(c, "wav")) { snprintf(ruta, sizeof ruta, "%s/%s", dir, a); wav = fopen(ruta, "wb"); if (!wav) return 1; wav_n = 0; wav_cab(); }
        else if (!strcmp(c, "video")) { snprintf(ruta, sizeof ruta, "%s/%s", dir, a); video = fopen(ruta, "wb"); if (!video) return 1; video_n = 0; }   /* junto con wav */
        else if (!strcmp(c, "wavstop")) { wav_cab(); fclose(wav); wav = 0; if (video) { fclose(video); video = 0; } }
        else if (!strcmp(c, "reboot")) { memset(&tema, 0, sizeof tema); memset(&ui, 0, sizeof ui); app_panic(); bloque(); app_init(); app_ui_init(); }
        else if (!strcmp(c, "pico0")) pico = 0;
        else if (!strcmp(c, "jack")) enchufe = atoi(a);
        else if (!strcmp(c, "expect")) {
            int v; int q = atoi(b + (b[0] == '<' || b[0] == '>'));
            if (!strcmp(a, "pico")) v = pico * 100 / 8388607; else if (!strcmp(a, "midi_out")) v = (int)midi_sal;
            else if (!strcmp(a, "led")) v = (int)leds_b; else if (!app_expect(a, &v)) return fprintf(stderr, "línea %d: expect %s?\n", linea, a), 1;
            if (b[0] == '<' ? v >= q : b[0] == '>' ? v <= q : v != q) { printf("MAL línea %d: %s es %d, esperaba %s\n", linea, a, v, b); fallos++; }
        } else return fprintf(stderr, "línea %d: %s?\n", linea, c), 1;
    }
    printf("%s: %d fallos · %.1f s simulados · audio: %.2f %% de un núcleo de esta Mac\n", av[1], fallos, plat_ms() / 1000.0, audio_s * 100000.0 / plat_ms());
    return fallos != 0;
}
