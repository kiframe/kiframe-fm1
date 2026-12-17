/* Letras de puntos (5x7, como la Doto del BPM de la web), el gatito y los colores. Se apoya en cv_rect / cv_pset. */
#pragma once
#define K_NEGRO RGB(5, 5, 6)
#define K_LIMA RGB(230, 255, 0)
#define K_LIMA2 RGB(92, 102, 0)
#define K_BLANCO RGB(244, 244, 245)
#define K_GRIS RGB(138, 138, 144)
#define K_LINEA RGB(36, 36, 41)
#define K_LINEA2 RGB(58, 58, 64)
#define K_CORAL RGB(255, 75, 43)
#define K_ROSA RGB(255, 143, 184)

static const char LETRAS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+-#.!%/:<>";
static const uint8_t PUNTOS[][7] = {    /* una fila por byte, el bit 4 es la columna izquierda */
    {0,0,0,0,0,0,0}, {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16}, {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,2,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30},
    {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4}, {17,17,17,21,21,27,17}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {31,2,4,2,1,17,14}, {2,6,10,18,31,2,2},
    {31,16,30,1,1,17,14}, {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12},
    {0,4,4,31,4,4,0}, {0,0,0,31,0,0,0}, {10,10,31,10,31,10,10}, {0,0,0,0,0,12,12}, {4,4,4,4,4,0,4},
    {25,26,2,4,8,11,19}, {1,1,2,4,8,16,16}, {0,4,4,0,4,4,0}, {2,4,8,16,8,4,2}, {8,4,2,1,2,4,8},
};

static void punto(int32_t x, int32_t y, int32_t d, uint16_t c)
{
    if (d >= 4) {                       /* redondo: sin las esquinas */
        cv_rect(x + 1, y, d - 2, d, c);
        cv_rect(x, y + 1, d, d - 2, c);
    } else
        cv_rect(x, y, d, d, c);
}
/* paso = píxeles entre puntos, d = tamaño del punto; devuelve dónde termina */
static int32_t letras(int32_t x, int32_t y, const char *s, int32_t paso, int32_t d, uint16_t c)
{
    for (; *s; s++, x += 6 * paso) {
        int32_t k, f, col;
        for (k = 0; LETRAS[k] && LETRAS[k] != *s; k++) {}
        if (!LETRAS[k]) k = 0;
        for (f = 0; f < 7; f++)
            for (col = 0; col < 5; col++)
                if (PUNTOS[k][f] >> (4 - col) & 1)
                    punto(x + col * paso, y + f * paso, d, c);
    }
    return x - paso;
}
static int32_t ancho(const char *s, int32_t paso)
{
    int32_t n = 0;
    while (s[n]) n++;
    return n ? (n * 6 - 1) * paso : 0;
}

/* los mismos cuadros que la mascota de kiframe.xyz (app.js): # cuerpo · o ojo · - ojo cerrado · n nariz */
#define GATO_W 12
#define GATO_H 10
static const char *const GATO_DUERME[GATO_H] = {
    "............", "............", "............", "............", ".#..#.......",
    "######......", "#-##-######.", "###n#######.", "############", ".##########."};
static const char *const GATO_SENTADO[GATO_H] = {
    ".#......#...", ".##....##...", ".########...", ".#o####o#...", ".###n####...",
    "..######....", ".########.#.", ".########.#.", ".########.#.", ".##.##.####."};
static const char *const GATO_COLA[GATO_H] = {
    ".#......#...", ".##....##...", ".########...", ".#o####o#...", ".###n####...",
    "..######....", ".########..#", ".########.#.", ".########.#.", ".##.##.###.."};
static const char *const GATO_PESTANEA[GATO_H] = {
    ".#......#...", ".##....##...", ".########...", ".#-####-#...", ".###n####...",
    "..######....", ".########.#.", ".########.#.", ".########.#.", ".##.##.####."};

/* y cuadros nuevos: canta cuando tocás, baila de lado a lado, saluda al guardar, duerme la cola congelada */
static const char *const GATO_CANTA[GATO_H] = {
    ".#......#...", ".##....##...", ".########...", ".#o####o#...", ".###bb###...",
    "..##bb##....", ".########..#", ".########.#.", ".########.#.", ".##.##.###.."};
static const char *const GATO_BAILA[GATO_H] = {
    "..#......#..", "..##....##..", "..########..", "..#o####o#..", "..####n###..",
    "...######...", ".########.#.", ".########.#.", ".########.#.", ".##.##.####."};
static const char *const GATO_SALUDA[GATO_H] = {
    ".#......#...", ".##....##.##", ".########.##", ".#-####-#.#.", ".###n######.",
    "..######.#..", ".########...", ".########.#.", ".########.#.", ".##.##.####."};

static void gato(const char *const *cuadro, int32_t x, int32_t y, int32_t e)
{
    int32_t f, c;
    for (f = 0; f < GATO_H; f++)
        for (c = 0; c < GATO_W; c++) {
            char p = cuadro[f][c];
            if (p != '.')
            {
                cv_rect(x + c * e, y + f * e, e, e, p == 'n' ? K_ROSA : p == 'b' ? K_CORAL : p == 'o' ? RGB(26, 26, 30) : K_BLANCO);
                if (p == '-' && e > 2)  /* ojo cerrado: una rayita */
                    cv_rect(x + c * e - 1, y + f * e + e / 2, e + 2, e / 2, RGB(26, 26, 30));
                else if (p == '-')
                    cv_rect(x + c * e, y + f * e + 1, e, 1, RGB(26, 26, 30));
            }
        }
}
