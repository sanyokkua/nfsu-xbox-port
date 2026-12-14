/*
 * mtl_renderer.h -- the Metal back end of the NV2A pushbuffer executor.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 sanyokkua and contributors
 */
#ifndef MTL_RENDERER_H
#define MTL_RENDERER_H

#ifdef __cplusplus
extern "C" {
#endif

/* Register the back end with the executor (prints "[BOOT] NV2A Metal renderer registered"). */
void nv2a_mtl_install(void);
/* Quit: wait until every committed frame finished on the GPU (at most timeout_ms) and the
 * shader cache file is written. Any thread. */
void nv2a_mtl_wait_gpu(int timeout_ms);
/* Gamma / Effects rows changed their variables: read them again at the next flip. */
void nv2a_mtl_post_reload(void);

/* Host side (weak defaults in the renderer). */
void *nv2a_mtl_host_layer(void);        /* the CAMetalLayer; NULL = headless */
void nv2a_mtl_host_gate(void);          /* blocks while GPU work is not allowed */
extern void (*nv2a_mtl_overlay_hook)(void *command_buffer, void *texture);
extern volatile int nv2a_mtl_fps_overlay;

#ifdef __cplusplus
}
#endif
#endif
