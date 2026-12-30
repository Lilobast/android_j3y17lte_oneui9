# feature.py <S24 FE camera-feature.xml> > J3's: only the modes and sizes the J3's camera driver has
import re,sys
s=open(sys.argv[1],encoding='utf8').read()
keep={'SHOOTING_MODE_PHOTO','SHOOTING_MODE_VIDEO'}
# only sizes that both the driver (large sensor mode, debug.j3cam.full=1) and the app's own list know: it crashes on others
size={'BACK_CAMERA_PICTURE_DEFAULT_RESOLUTION':'2048x1536','BACK_CAMERA_RESOLUTION_4BY3_LARGE':'2048x1536','BACK_CAMERA_RESOLUTION_16BY9_LARGE':'2048x1152','BACK_CAMERA_RESOLUTION_FULL_RATIO':'2048x1152',
 'FRONT_CAMERA_PICTURE_DEFAULT_RESOLUTION':'1280x960','FRONT_CAMERA_RESOLUTION_4BY3_LARGE':'1280x960','FRONT_CAMERA_RESOLUTION_16BY9_LARGE':'1280x720','FRONT_CAMERA_RESOLUTION_FULL_RATIO':'1280x720',
 'BACK_CAMERA_RECORDING_DEFAULT_RESOLUTION':'1280x720','BACK_CAMERA_RECORDING_MIN_RESOLUTION':'1280x720','FRONT_CAMERA_RECORDING_DEFAULT_RESOLUTION':'1280x720','FRONT_CAMERA_RECORDING_MIN_RESOLUTION':'1280x720',
 'REPRESENTATIVE_CAMCORDER_RESOLUTION_FOR_FULL_RATIO':'1280x720'}
on={'SUPPORT_DEFAULT_BEAUTY_OFF','CAMERA_QUICK_LAUNCH_USING_POWER_KEY','SUPPORT_DISPLAY_FRAME_RATE_60HZ','SUPPORT_SAVE_AS_FLIPPED_IN_MEDIA_RECORDER','SHOW_PAUSED_PREVIEW_TO_RESUME_CAMERA'}
rec={'BACK_CAMCORDER_RESOLUTION_FEATURE_MAP_1280X720','BACK_CAMCORDER_RESOLUTION_FEATURE_MAP_640X480','FRONT_CAMCORDER_RESOLUTION_FEATURE_MAP_1280X720','FRONT_CAMCORDER_RESOLUTION_FEATURE_MAP_640X480'}
def f(m):
    t,n=m[0],m[1]
    if n.startswith('SHOOTING_MODE'): return t if n in keep else re.sub(r'enable="\w+"','enable="false"',t)
    if n in size: return f'<local name="{n}" value="{size[n]}"/>'
    if 'FEATURE_MAP' in n:
        if n not in rec: return ''
        snap='1280x960' if n.endswith('640X480') else '1280x720' # must be there: without it the app crashes when it goes to video mode (phone, 2026-12-25)
        return f'<local name="{n}" value="true" hdr="false" hdr10="false" snapshot-support="false" snapshot-size="{snap}" vdis="false" super-vdis="false" effect="false" object-tracking="false" seamless-zoom-support="false" physical-zoom-supported="false" external-storage-support="true" touch-af="true" supported-mode="video"/>'
    # a high-resolution entry turns on the 12M/50M button, whose list knows no size below 3648x2736
    if 'HIGH_RESOLUTION' in n or 'SUPER_RESOLUTION' in n: return ''
    # the app stops on an empty size, so square and cropped sizes stay, as the nearest real one
    if re.match(r'(BACK|FRONT)_CAMERA_(\w*)RESOLUTION',n):
        wide='16BY9' in n or 'FULL_RATIO' in n
        v=('2048x1152' if wide else '2048x1536') if n[0]=='B' else ('1280x720' if wide else '1280x960')
        return f'<local name="{n}" value="{v}"/>'
    if n.startswith('BACK_TELE'): return ''
    if n.startswith('SUPPORT_') and n not in on: return re.sub(r'value\s*=\s*"\w+"','value="false"',t)
    return t
out=re.sub(r'<local name="([A-Z0-9_a-z]+)"[^>]*/>',f,s)
# the app takes 'true' for this one when it is missing, then crashes on the front camera (InvalidOperationException: not supporting dynamic fov; phone, 2026-12-25)
if 'SUPPORT_FRONT_CAMERA_DYNAMIC_FOV' not in out: i=out.rindex('</'); out=out[:i]+'    <local name="SUPPORT_FRONT_CAMERA_DYNAMIC_FOV" value="false"/>\n'+out[i:]
sys.stdout.write(out)
