# split-draws.py <mesa dir>: DIAGNOSTIC driver only (never ship): with debug.mesa.j3.split=1 every draw is sent alone, waited for and logged with its time, shader and area
import sys
f=sys.argv[1]+'/src/gallium/drivers/panfrost/pan_cmdstream.c'; s=open(f).read(); assert 'j3_split' not in s
a='static void\npanfrost_draw_vbo(struct pipe_context *pipe, const struct pipe_draw_info *info,'; assert s.count(a)==1
s=s.replace(a,a.replace('panfrost_draw_vbo','panfrost_draw_vbo_one')).replace('.draw_vbo = panfrost_draw_vbo;','.draw_vbo = panfrost_draw_vbo;')
m='/* Launch grid is the compute equivalent of draw_vbo'; assert s.count(m)==1
s=s.replace(m,r'''#include "util/log.h"
#include "util/os_time.h"
#include "util/u_debug.h"
#include "util/format/u_format.h"
static void
panfrost_draw_vbo(struct pipe_context *pipe, const struct pipe_draw_info *info, unsigned drawid_offset,
                  const struct pipe_draw_indirect_info *indirect, const struct pipe_draw_start_count_bias *draws, unsigned num_draws)
{
   static int j3_split = -1; static unsigned n; struct panfrost_context *ctx = pan_context(pipe);
   if (j3_split < 0) j3_split = debug_get_num_option("J3_SPLIT", 0);
   if (!j3_split || !ctx->uncompiled[MESA_SHADER_FRAGMENT]) { panfrost_draw_vbo_one(pipe, info, drawid_offset, indirect, draws, num_draws); return; }
   struct pipe_fence_handle *f = NULL; struct pipe_screen *sc = pipe->screen;
   pipe->flush(pipe, &f, 0); if (f) { sc->fence_finish(sc, NULL, f, OS_TIMEOUT_INFINITE); sc->fence_reference(sc, &f, NULL); }
   float b[4] = {1e9, 1e9, -1e9, -1e9}; unsigned cnt = 0;
   if (ctx->vertex && ctx->vertex->num_elements && !indirect) {
      const struct pipe_vertex_element *e = &ctx->vertex->pipe[0]; const struct pipe_vertex_buffer *vb = &ctx->vertex_buffers[e->vertex_buffer_index];
      struct panfrost_resource *r = vb->is_user_buffer ? NULL : pan_resource(vb->buffer.resource); const uint8_t *p = NULL, *x = NULL;
      if (r && r->bo && !panfrost_bo_mmap(r->bo)) p = (const uint8_t *)r->bo->ptr.cpu + vb->buffer_offset + e->src_offset;
      if (info->index_size) { if (info->has_user_indices) x = info->index.user; else { struct panfrost_resource *i = pan_resource(info->index.resource); if (i->bo && !panfrost_bo_mmap(i->bo)) x = i->bo->ptr.cpu; } }
      if (p && util_format_get_blocksize(e->src_format) >= 8) for (unsigned d = 0; d < num_draws; d++) for (unsigned i = 0; i < draws[d].count; i++, cnt++) {
         unsigned v = draws[d].start + i; if (info->index_size) { if (!x) break; v = (info->index_size == 2 ? ((const uint16_t *)x)[v] : info->index_size == 4 ? ((const uint32_t *)x)[v] : x[v]) + draws[d].index_bias; }
         const float *q = (const float *)(p + v * e->src_stride); b[0] = MIN2(b[0], q[0]); b[1] = MIN2(b[1], q[1]); b[2] = MAX2(b[2], q[0]); b[3] = MAX2(b[3], q[1]);
      }
   }
   struct pipe_framebuffer_state *fb = &ctx->pipe_framebuffer; const uint8_t *h = ctx->uncompiled[MESA_SHADER_FRAGMENT]->nir->info.source_blake3;
   int64_t t = os_time_get_nano();
   panfrost_draw_vbo_one(pipe, info, drawid_offset, indirect, draws, num_draws);
   int64_t t1 = os_time_get_nano(); pipe->flush(pipe, &f, 0); if (f) { sc->fence_finish(sc, NULL, f, OS_TIMEOUT_INFINITE); sc->fence_reference(sc, &f, NULL); }
   int64_t t2 = os_time_get_nano();
   mesa_logi("J3D %u fs=%02x%02x%02x%02x us=%d cpu=%d fb=%ux%u cb=%p sc=%d:%u,%u-%u,%u v=%u box=%.0f,%.0f-%.0f,%.0f bl=%d", n++, h[0], h[1], h[2], h[3], (int)((t2 - t1) / 1000), (int)((t1 - t) / 1000),
             fb->width, fb->height, (void *)(fb->nr_cbufs ? fb->cbufs[0].texture : NULL), ctx->rasterizer ? ctx->rasterizer->base.scissor : 0, ctx->scissor.minx, ctx->scissor.miny, ctx->scissor.maxx, ctx->scissor.maxy, cnt, b[0], b[1], b[2], b[3],
             ctx->blend ? ctx->blend->base.rt[0].blend_enable : 0);
}

'''+m)
open(f,'w').write(s); print('ok')
