import os,sys
M=sys.argv[1]
def sub(f,a,b,n=1):
    p=M+'/'+f; s=open(p).read(); assert s.count(a)==n,(f,a[:50],s.count(a)); open(p,'w').write(s.replace(a,b))
open(M+'/src/mesa/main/fadefast.h','w').write(open(os.path.dirname(os.path.abspath(__file__))+'/fadefast.h').read())
sub('src/compiler/shader_info.h','         bool color_is_dual_source:1;\n','         bool color_is_dual_source:1;\n\n         /** J3: source-over blending moved from the shader text to the GPU, see main/fadefast.h */\n         bool hw_srcover:1;\n')
sub('src/compiler/glsl/gl_nir_linker.c','   linked->Program->nir = nir_shader_clone(NULL, main->nir);\n','''   linked->Program->nir = nir_shader_clone(NULL, main->nir);
   if (linked->Stage == MESA_SHADER_FRAGMENT && num_shaders == 1 && main->Source && strstr(main->Source, "//j3-hw-srcover"))
      linked->Program->nir->info.fs.hw_srcover = true;
''')
sub('src/mesa/state_tracker/st_program.c','''                    ST_NEW_SAMPLE_SHADING, ST_NEW_FS_CONSTANTS);

      set_affected''','''                    ST_NEW_SAMPLE_SHADING, ST_NEW_FS_CONSTANTS);
      if (prog->info.fs.hw_srcover ||
          (prog->nir && prog->nir->info.fs.hw_srcover))
         ST_SET_STATE(prog->affected_states, ST_NEW_BLEND);

      set_affected''')
sub('src/mesa/state_tracker/st_atom_blend.c','''   else {
      /* no blending / logicop */
   }
''','''   else if (ctx->FragmentProgram._Current &&
            ctx->FragmentProgram._Current->info.fs.hw_srcover) {
      blend->rt[0].blend_enable = 1;
      blend->rt[0].rgb_func = blend->rt[0].alpha_func = PIPE_BLEND_ADD;
      blend->rt[0].rgb_src_factor = PIPE_BLENDFACTOR_SRC_ALPHA;
      blend->rt[0].alpha_src_factor = PIPE_BLENDFACTOR_ONE;
      blend->rt[0].rgb_dst_factor = PIPE_BLENDFACTOR_INV_SRC_ALPHA;
      blend->rt[0].alpha_dst_factor = PIPE_BLENDFACTOR_INV_SRC_ALPHA;
   }
   else {
      /* no blending / logicop */
   }
''')
sub('src/mesa/main/shaderapi.c','#include "state_tracker/st_program.h"\n','#include "state_tracker/st_program.h"\n#include "fadefast.h"\n')
sub('src/mesa/main/shaderapi.c','''   set_shader_source(sh, source, original_blake3);

   free(offsets);''','''   /* J3: cheaper list fade of Samsung's apps. debug.mesa.j3.fade: 0 = off, 1 = only the curve, unset or 2 = everything */
   if (sh->Stage == MESA_SHADER_FRAGMENT && strstr(source, "gl_LastFragData")) {
      const char *opt = os_get_option("MESA_J3_FADE");
      int level = opt && *opt >= '0' && *opt <= '9' ? atoi(opt) : 2;
      char *n = level > 0 ? fade_fast(source, 2, 0) : NULL;
      if (n) { free(source); source = n; }
      n = level > 1 ? fade_hwblend(source) : NULL;
      if (n) { free(source); source = n; }
   }

   set_shader_source(sh, source, original_blake3);

   free(offsets);''')
