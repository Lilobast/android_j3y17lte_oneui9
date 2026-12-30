#!/bin/bash
S=/mnt/e/Home/AI/LOS_J3/oneui9/scripts; bash $S/s2-assemble.sh && bash $S/s2-patch.sh && { [ -z "$RIL" ] || bash $S/s2-ril.sh; } && bash $S/s2-image.sh
