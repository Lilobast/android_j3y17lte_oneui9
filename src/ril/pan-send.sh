# pan-send.sh <name of the emulator folder> <command file> <id>: runs the file as root in a running pan2-in.sh emulator, prints its lines
A=~/oneui9/agents/ril/$1; [ -p $A/con ] || { echo "not running"; exit 1; }; Q=/data/local/tmp/q; b=$(gzip -9 < $2 | base64 -w 160)
{ echo; echo "rm -f $Q/$3.b"; sleep .3; for l in $b; do echo "echo $l >> $Q/$3.b"; sleep .15; done; echo "base64 -d $Q/$3.b | gzip -dc > $Q/$3.sh; touch $Q/$3.go"; } > $A/con
for i in $(seq ${4:-40}); do grep -aq "^R DONE $3.go" $A/log && break; sleep 1; done; tr -d '\r' < $A/log | sed -n "/^R RUN $3.go/,/^R DONE $3.go/p" | grep -a "^R" | grep -av "^R64" | cut -c1-220
