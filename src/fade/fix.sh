F=~/oneui9/agents/fade; cd $F; while read f; do cp ~/los24/external/mesa3d/$f mesa/$f; done <<X
src/compiler/shader_info.h
src/compiler/glsl/gl_nir_linker.c
src/mesa/state_tracker/st_program.c
src/mesa/state_tracker/st_atom_blend.c
src/mesa/main/shaderapi.c
X
rm -f patched; sed -n '355,370p;560,620p' mesa/src/mesa/state_tracker/st_glsl_to_nir.cpp; bash /mnt/e/Home/AI/LOS_J3/oneui9/src/fade/build-mesa.sh; cp $F/libgallium_dri.fade.so /mnt/e/Home/AI/LOS_J3/oneui9/logs-phone/run10/drv/libgallium_dri.so
