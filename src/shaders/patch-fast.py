# patch-fast.py <mesa dir>: known expensive shaders (by the checksum of their text) are compiled from a cheaper text with the same result.
# Texts: src/shaders/fast/FS_<checksum of the original>.glsl. debug.mesa.j3.fast=0 switches it off.
import os,sys,glob
M=sys.argv[1]; D=os.path.dirname(os.path.abspath(__file__)); o='/* made by src/shaders/patch-fast.py */\nstatic const struct { uint8_t key[32]; const char *text; } j3_fast[] = {\n'
for f in sorted(glob.glob(D+'/fast/FS_*.glsl')):
    h=os.path.basename(f)[3:-5]; assert len(h)==64
    o+='{ {'+','.join('0x'+h[i:i+2] for i in range(0,64,2))+'},\n'+'\n'.join('"'+l.replace('\\','\\\\').replace('"','\\"')+'\\n"' for l in open(f).read().splitlines())+' },\n'
open(M+'/src/mesa/main/j3fast.h','w').write(o+'};\n')
p=M+'/src/mesa/main/shaderapi.c'; s=open(p).read(); a='   /* J3: cheaper list fade of Samsung'; assert s.count(a)==1
if 'j3fast.h' not in s:
    s=s.replace('#include "fadefast.h"\n','#include "fadefast.h"\n#include "j3fast.h"\n').replace(a,'''   if (sh->Stage == MESA_SHADER_FRAGMENT) {
      const char *opt = os_get_option("MESA_J3_FAST");
      for (unsigned i = 0; i < ARRAY_SIZE(j3_fast) && !(opt && *opt == '0'); i++)
         if (!memcmp(original_blake3, j3_fast[i].key, 32)) {
            char *n = strdup(j3_fast[i].text);
            if (n) { free(source); source = n; }
         }
   }

'''+a)
    open(p,'w').write(s)
print('ok')
