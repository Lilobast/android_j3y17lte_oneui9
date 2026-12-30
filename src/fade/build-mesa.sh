# patched Mesa (list fade) from a clean copy in ~/oneui9/agents/fade/mesa -> agents/fade/libgallium_dri.fade.so
F=~/oneui9/agents/fade; S=/mnt/e/Home/AI/LOS_J3/oneui9/src/fade; cd $F
[ -f patched ] || { python3 -I $S/patch-mesa.py $F/mesa && touch patched; } || exit 1
sed 's#^G=.*; D=#G=~/oneui9/agents/fade; D=#' ~/oneui9/agents/gpu/build-a64.sh > build-a64.sh; J=8 bash build-a64.sh fade; echo BUILDEND $?
