/* SPDX-License-Identifier: MPL-2.0 · Copyright (C) 2026 Kiframe */
/* Kiframe Synth para el M-VAVE FM-1: la mitad del contrato que le toca a la app (ver base/fm1-base/template/app.h). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "KIFRAME"
#define APP_SPLASH_RGB RGB(230, 255, 0)
#define APP_BLOCK 256u                  /* 5,8 ms a 44,1 kHz */

/* la canción 1 es OBJ_SETTINGS (la única que había antes); las otras siete van después. Nunca cambiar estos números */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_CANCION2, OBJ_NOBJ = OBJ_CANCION2 + 7 };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xC0000u, 0xC2000u, 0xC4000u, 0xC6000u, 0xC8000u, 0xCA000u, 0xCC000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
#define APP_OVERLOAD                    /* el render pasó el 90 % de su tiempo */
void app_overload(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
