/*
 * pgl/pgl.h - pgl control functions (the GL calls themselves are in
 * <GL/gl.h>). pgl is a small OpenGL 1.1 subset drawn by the V3D GPU; see
 * docs/graphics-pgl.md for what is supported.
 *
 *     pgl_init(1280, 720);        // render size; the HVS scales it to the screen
 *     for (;;) { ...GL calls...; pgl_swap(); }   // pgl_swap presents (vsync)
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 The Pinstant SDK authors
 */
#ifndef PGL_PGL_H
#define PGL_PGL_H

#ifdef __cplusplus
extern "C" {
#endif

void pgl_init(int width, int height);   /* allocates GPU buffers; logs on failure */
void pgl_swap(void);                    /* end of frame: submit, wait, present at vsync */
void pgl_shutdown(void);                /* free all textures + GPU memory */
int  pgl_width(void);
int  pgl_height(void);

struct pgl_stats { unsigned draws, verts, flushes_state, frames, dropped; };
extern struct pgl_stats pgl_stats;
/* One line of GPU stats, refreshed every frame: gpu/cpu ms, draws, pool. */
extern char pgl_hud[160];
/* Called with each finished frame (XRGB8888, non-cacheable GPU memory)
 * just before it is shown: draw an overlay (FPS counter...) here. */
extern void (*pgl_present_hook)(void *pixels, int w, int h, int pitch);
/* Scaling filter for the frame plane: PIN_FILTER_* (pin_abi.h). */
extern int pgl_filter;

#ifdef __cplusplus
}
#endif
#endif
