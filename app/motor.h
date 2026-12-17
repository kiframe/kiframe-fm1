/* Motor de sonido del Kiframe Synth para el FM-1: 8 voces, batería, secuenciador de 16 pasos, filtro y eco.
 * No sabe nada de la pantalla ni del aparato: recibe eventos y entrega audio. */
#pragma once
#include <stdint.h>

enum { LEAD, BASS, PAD, PLUCK, N_SONIDOS };
enum { P_KICK, P_SNARE, P_HAT, P_NOTA, N_PISTAS };
enum { VIVO, SEC, N_BUSES };            /* lo que tocás con las teclas, y la pista de notas */
#define PASOS 16
#define N_VOCES 8
#define FREC 44100.0f
#define BPM_MIN 60
#define BPM_MAX 200

/* todo lo que se guarda con SAVE */
typedef struct {
    uint32_t magia;
    uint8_t sonido[N_BUSES];            /* LEAD, BASS… de cada bus */
    uint8_t corte[N_BUSES];             /* filtro 0..100 */
    uint8_t res;                        /* resonancia 0..100 */
    uint8_t eco, repite;                /* cuánto eco entra y cuánto se repite, 0..100 */
    uint8_t bpm;
    int8_t octava;
    uint8_t golpe[3][PASOS];            /* bombo, caja, hat: 0 o 1 */
    int8_t nota[PASOS];                 /* nota MIDI, -1 = vacío */
} tema_t;

typedef struct {
    volatile uint8_t sonando, paso;     /* la pantalla los lee */
    volatile uint32_t golpes;           /* cuenta de negras desde PLAY: el gatito la sigue */
    volatile uint8_t voces;             /* voces sonando ahora */
} estado_t;

extern tema_t tema;
extern estado_t estado;
extern const char *const NOMBRE_SONIDO[N_SONIDOS];
extern int16_t osci[256];               /* últimas muestras, para el osciloscopio */
extern volatile uint8_t osci_i;

void motor_inicio(void);                /* a cero, sin tocar el tema */
void tema_de_fabrica(void);
int tema_valido(const tema_t *t);
void poner_sonido(int bus, int sonido); /* cambia el sonido y lleva el filtro a su punto */
/* desde la pantalla: entran en una cola y el audio los toca */
void nota_on(int nota, int vel);
void nota_off(int nota);
void tocar_golpe(int pista);
void pedir_play(int on);
void motor_silencio(void);
/* desde el audio */
void nota_on_audio(int nota, int vel);
void nota_off_audio(int nota);
void motor_render(int32_t *lr, uint32_t n, float ganancia);
int paso_mas_cercano(void);             /* para grabar en vivo */
