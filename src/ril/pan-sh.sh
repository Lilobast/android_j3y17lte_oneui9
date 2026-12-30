# pan-sh.sh <emulator folder> <scene file> <id> [seconds]: like pan-send.sh, but run by the console's own shell user (when the root loop hangs)
A=~/oneui9/agents/ril/$1; [ -p $A/con ] || { echo "not running"; exit 1; }; Q=/data/local/tmp/q; I=$3
{ cat <<'P'
s(){ sed 's/^/R /'; }; late(){ timeout 40 "$@"; }; O=/data/local/tmp/out
P(){ rm -f $O/$1.png; timeout 60 screencap -p > $O/$1.png; echo "R shot $1 rc=$? $(md5sum < $O/$1.png | cut -c1-8) $(stat -c %s $O/$1.png) up $(cut -d. -f1 /proc/uptime)"; }
get(){ echo "R FILE $1 BEGIN"; base64 -w 200 $O/$1 | sed 's/^/R64 /'; echo "R FILE $1 END"; }
P
cat $2; } > ~/oneui9/scr/psh-$I.sh; b=$(gzip -9 < ~/oneui9/scr/psh-$I.sh | base64 -w 160)
{ echo; echo "rm -f $Q/$I.b"; sleep .3; for l in $b; do echo "echo $l >> $Q/$I.b"; sleep .15; done; echo "base64 -d $Q/$I.b | gzip -dc > $Q/$I.txt; echo R RUN $I.go; sh $Q/$I.txt 2>&1; echo R DONE $I.go"; } > $A/con
for i in $(seq ${4:-40}); do tr -d '\r' < $A/log | grep -aq "^R DONE $I.go" && break; sleep 1; done; tr -d '\r' < $A/log | sed -n "/^R RUN $I.go/,/^R DONE $I.go/p" | grep -a "^R" | grep -av "^R64" | cut -c1-200
