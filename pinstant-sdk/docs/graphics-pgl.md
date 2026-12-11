# Graphics: pin_fb (2D) and pgl (3D)

The SDK has two ways to draw. Use one of them for the screen, not both in the
same frame.

| | `pin_fb` | pgl |
|---|---|---|
| Header | `<pinstant/pin.h>` (`pin_gfx.h`) | `<GL/gl.h>` + `<pgl/pgl.h>` |
| Library | libpin (always linked) | `"libs": ["pgl"]` in `pin.json` |
| Draws with | the CPU, into a framebuffer | the V3D GPU |
| Good for | 2D, pixel art, menus, software renderers | 3D, many textured triangles |

Both show the finished frame as one HVS plane scaled to the screen, and both
present at vsync (60 fps max on a 60 Hz screen).

## pin_fb: a 2D framebuffer

```c
#include <pinstant/pin.h>

int pin_main(int argc, char **argv)
{
    struct pin_fb fb;
    if (pin_fb_init(&fb, 640, 360) < 0) pin_panic("no framebuffer");
    fb.filter = PIN_FILTER_NEAREST;              /* sharp pixel art */
    while (!pin_quit_requested()) {
        pin_input_update();
        pin_fb_clear(&fb, PIN_RGB(0, 0, 40));
        pin_fb_text(&fb, 10, 10, 2, PIN_RGB(255, 255, 255), "Hello");
        pin_fb_present(&fb);                     /* show + swap, waits for vsync */
    }
    pin_fb_free(&fb);
    return 0;
}
```

| Function | Meaning |
|---|---|
| `int pin_fb_init(struct pin_fb *fb, int w, int h)` | Two scanout BOs of `w` x `h` XRGB8888 pixels. Any size; the HVS scales it to the screen keeping the aspect. Returns 0 or `PIN_E_*`. |
| `void pin_fb_free(struct pin_fb *fb)` | Free both buffers. |
| `void pin_fb_present(struct pin_fb *fb)` | Show the back buffer at the next vblank (waits), then swap. `fb->pixels` then points at the other buffer. |
| `void pin_fb_clear(fb, color)` | Fill the whole buffer. |
| `void pin_fb_rect(fb, x, y, w, h, color)` | Filled rectangle, clipped. |
| `void pin_fb_pixel(fb, x, y, color)` | One pixel, clipped. |
| `int pin_fb_text(fb, x, y, scale, color, s)` | 8x8 font, ASCII 32..126 (others draw `?`), `\n` starts a new line. Returns the x after the text. |
| `int pin_fb_printf(fb, x, y, scale, color, fmt, ...)` | `printf`-style text (up to 255 characters). |
| `void pin_screen_size(int *w, int *h)` | Screen mode, e.g. 1920x1080. |
| `PIN_RGB(r, g, b)` | Colour value (`0xFFRRGGBB`). |

`struct pin_fb` fields you may use: `pixels` (the back buffer, XRGB8888),
`width`, `height`, `pitch` (in pixels, a multiple of 4), `filter`
(`PIN_FILTER_DEFAULT`, `NEAREST` or `SMOOTH`).

Notes:

- `pin_fb_init` asks for a cached mapping. If the kernel grants it,
  `pin_fb_present` cleans the cache before showing the frame. If not, the
  pixels live in non-cacheable memory: writing is fine, **reading pixels back
  is slow**. Keep your own copy if you need to read.
- Draw every pixel each frame (or clear first). The two buffers alternate,
  so the back buffer holds the frame before last.

## pgl: OpenGL 1.1 subset on the GPU

pgl is the small OpenGL 1.1 subset that GLQuake needs, drawn by the V3D 4.2
GPU. The GL front-end (state, matrices, immediate mode, texture objects) runs
on the CPU. It batches consecutive primitives with the same state into one
draw. The back-end builds V3D control lists and runs one bin + render job per
frame.

```c
#include <pinstant/pin.h>
#include <GL/gl.h>
#include <pgl/pgl.h>

int pin_main(int argc, char **argv)
{
    pgl_init(1280, 720);                 /* render size; the HVS scales it */
    while (!pin_quit_requested()) {
        pin_input_update();
        glViewport(0, 0, 1280, 720);
        glClearColor(0.05f, 0.05f, 0.15f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        glFrustum(-0.1 * 16 / 9, 0.1 * 16 / 9, -0.1, 0.1, 0.1, 100);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glTranslatef(0, 0, -3);
        glBegin(GL_TRIANGLES);
        glColor3f(1, 0, 0); glVertex3f(-1, -1, 0);
        glColor3f(0, 1, 0); glVertex3f( 1, -1, 0);
        glColor3f(0, 0, 1); glVertex3f( 0,  1, 0);
        glEnd();
        pgl_swap();                      /* submit, wait, present at vsync */
    }
    pgl_shutdown();
    return 0;
}
```

### Control functions (`<pgl/pgl.h>`)

| Function / variable | Meaning |
|---|---|
| `void pgl_init(int w, int h)` | Allocate GPU buffers for a `w` x `h` render target. Logs on failure. |
| `void pgl_swap(void)` | End of frame: submit the GPU job, wait for it, present at vsync. |
| `void pgl_shutdown(void)` | Free every texture and all GPU memory. `pgl_init` can run again afterwards. |
| `int pgl_width(void)`, `int pgl_height(void)` | The render size. |
| `int pgl_filter` | Scaling filter for the frame plane: `PIN_FILTER_*`. |
| `void (*pgl_present_hook)(void *pixels, int w, int h, int pitch)` | Called with each finished frame (XRGB8888, non-cacheable GPU memory) just before it is shown. Draw an overlay such as an FPS counter here. Write only; do not read. |
| `struct pgl_stats pgl_stats` | Counters: `draws`, `verts`, `flushes_state` (batches split by a state change), `frames`, `dropped` (draws lost because the frame's vertex memory was full). |
| `char pgl_hud[160]` | One line of per-frame GPU stats: GPU and CPU ms, draws, memory use, texture counts, GPU pool use. |

### What is supported

| Area | Supported | Notes |
|---|---|---|
| Primitives | `GL_TRIANGLES`, `GL_TRIANGLE_STRIP`, `GL_TRIANGLE_FAN`, `GL_POLYGON`, `GL_QUADS`, `GL_QUAD_STRIP` | Only immediate mode: `glBegin`/`glEnd`. **`GL_POINTS` and `GL_LINES*` draw nothing.** |
| Vertex data | `glVertex2f`, `glVertex3f`, `glVertex3fv`, `glTexCoord2f(v)`, `glColor3f`, `glColor4f(v)`, `glColor3ubv`, `glColor4ub(v)` | No vertex arrays, no normals, no display lists. |
| Matrices | `glMatrixMode` (`MODELVIEW`, `PROJECTION`), `glLoadIdentity`, `glLoadMatrixf`, `glMultMatrixf`, `glPushMatrix`/`glPopMatrix` (modelview depth 32, projection depth 4), `glOrtho`, `glFrustum`, `glRotatef`, `glTranslatef`, `glScalef` | There is no texture matrix: in `GL_TEXTURE` mode, matrix calls change the modelview matrix. |
| Enables | `GL_TEXTURE_2D`, `GL_BLEND`, `GL_DEPTH_TEST`, `GL_ALPHA_TEST`, `GL_CULL_FACE` | Other caps are ignored. |
| Blending | `glBlendFunc` (standard factors) | |
| Depth | `glDepthFunc`, `glDepthMask`, `glDepthRange`, `glClearDepth` | |
| Culling | `glCullFace` | Front faces are counter-clockwise; `glFrontFace` is ignored. |
| Alpha test | `glAlphaFunc` with `GL_ALPHA_TEST` | Uses a separate shader variant. |
| Colour mask | `glColorMask` | |
| Viewport | `glViewport` | Origin bottom-left, as in GL. |
| Clear | `glClear` (colour and depth), `glClearColor`, `glClearDepth` | Clears the whole target. Stencil is ignored. |
| Textures | `glGenTextures`, `glDeleteTextures`, `glBindTexture`, `glTexImage2D`, `glTexSubImage2D`, `glTexParameterf/i` | `GL_MAX_TEXTURE_SIZE` reports 2048; stay within it. Mip levels supported. Stored as RGBA8 (a CPU copy plus the GPU copy). Texture names must be below 16384. |
| Texture formats | `GL_RGBA`, `GL_RGB`, `GL_LUMINANCE`, `GL_INTENSITY`, `GL_ALPHA`, `GL_LUMINANCE_ALPHA` (unsigned bytes) | The `internalformat` and `type` arguments are ignored. Other formats upload as white. |
| Filtering | `GL_NEAREST`, `GL_LINEAR`, the four `*_MIPMAP_*` modes | |
| Wrapping | `GL_REPEAT`; anything else clamps | |
| Texture env | `GL_MODULATE` (default), `GL_REPLACE` | Other modes behave like `GL_MODULATE`. |
| Queries | `glGetFloatv`/`glGetIntegerv` (modelview/projection matrix, viewport, `GL_MAX_TEXTURE_SIZE` = 2048), `glGetString`, `glIsEnabled` | `glGetError` always returns `GL_NO_ERROR`. |
| Sync | `glFinish`, `glFlush` | `glFlush` does nothing; frames run at `pgl_swap`. |

Accepted but **ignored** (no effect): `glFog*`, `glScissor`,
`glPolygonMode`, `glShadeModel` (always smooth), `glHint`, `glFrontFace`,
`glDrawBuffer`, `glReadBuffer`, `glPixelStorei`. `glReadPixels` returns
zeros. There is no GLU (`<GL/glu.h>` is empty).

If your code needs something missing, write it in your game (for example a
`gluPerspective` built on `glFrustum`), or request it for pgl.

### Limits per frame

The back-end has fixed per-frame buffers: about 150,000 vertices
(6 MB of vertex memory), 1 MB of binner commands and 3 MB of shader records.
When the vertex memory is full, further draws in that frame are dropped and
counted in `pgl_stats.dropped`.

## Performance tips

- **Batch.** Keep state changes (texture, blend, depth, cull, viewport) to a
  minimum and group draws by state. Each state change starts a new GPU draw.
  Watch `pgl_stats.flushes_state`.
- **Upload textures once.** `glTexImage2D` and `glTexSubImage2D` convert and
  re-tile on the CPU. Do it at load time, not per frame.
- **Never read GPU memory with the CPU.** BOs are mapped non-cacheable. The
  `pgl_present_hook` frame, `pin_fb` buffers without a cached mapping and
  any BO you create yourself are all slow to read.
- **Pick the render size.** 1280x720 scaled to 1080p is a good default
  (Quake uses it). Fill rate is the main cost of a bigger target.
- **Use the stats.** Show `pgl_hud` from the present hook while you tune
  (the Quake port does this with `-DQUAKE_HUD=1`).
- **`pgl_swap` waits for the GPU.** GPU and CPU do not overlap in v1
  (submits are synchronous). Keep CPU work per frame small.
- **Pause blocks.** While the system overlay is open, `pgl_swap` and
  `pin_fb_present` do not return until the game resumes. Do not measure
  frame times across a pause; use the `RESUMED` event (see
  [input.md](input.md)).

## Your own renderer

You can bypass pgl and drive the GPU and display through the ABI:
`gpu_bo_create`, `gpu_submit_cl`, `gpu_wait`, `display_commit`. See
[abi-reference.md](abi-reference.md#gpu-v3d-42-shaped-like-drm-v3d) and
[architecture.md](architecture.md#gpu-model). `runtime/pgl/pgl_v3d.c` is a
working example of control list building, texture tiling and shader records.
