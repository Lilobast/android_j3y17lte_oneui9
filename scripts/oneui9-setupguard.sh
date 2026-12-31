# Way out of a broken setup wizard (GMS=1 images only): 4 crashes of its apps before the setup is done, and the phone counts as set up.
# Runs as the shell user after the start, ends as soon as the setup is done.
while :; do
 [ "$(settings get global device_provisioned)" = 1 ] && [ "$(settings get secure user_setup_complete)" = 1 ] && exit 0
 n=$(logcat -b crash -d 2>/dev/null | grep -cE 'Process: com\.(google\.android\.setupwizard|sec\.android\.app\.SecSetupWizard)[,: ]')
 [ "$n" -ge 4 ] && { log -p e -t oneui9 "setup wizard crashed $n times: setup marked as done"; settings put global device_provisioned 1; settings put secure user_setup_complete 1
  pm disable-user --user 0 com.google.android.setupwizard; am start -a android.intent.action.MAIN -c android.intent.category.HOME; exit 0; }
 sleep 15
done
