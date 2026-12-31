# Screen modes (Vivid, Natural...) and the blue light filter in the panel itself, for the J3 2017.
# Samsung's framework writes /sys/class/mdnie/mdnie/{mode,scenario,night_mode,whiteRGB}; the panel tables are the ones of Samsung's 3.18 kernel for this phone.
# Usage: kernel-mdnie.py <kernel source> <stock mdnie_lite_table_j3y17.h>
import re,sys,os,hashlib
D=sys.argv[1]+'/drivers/gpu/drm/panel/'; stock=open(sys.argv[2]).read()
A=dict((n,[int(x,16) for x in re.findall(r'0x[0-9A-Fa-f]{2}',b)]) for n,b in re.findall(r'static unsigned char (\w+)\[\] = \{(.*?)\};',stock,re.S))
S=['DYNAMIC_UI','STANDARD_UI','NATURAL_UI','AUTO_UI','AUTO_VIDEO','AUTO_CAMERA','AUTO_EBOOK']; R=[0xCA,0xC7,0xC8,0xCE,0x55]
o='''/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Colour tables (mDNIe) of the TD4100 panel of the Galaxy J3 2017, unchanged from
 * Samsung's 3.18 mdnie_lite_table_j3y17.h (2017.05.17).
 */
#ifndef __TD4100_J3Y17_MDNIE_H__
#define __TD4100_J3Y17_MDNIE_H__

#define TD4100_MDNIE_CMDS	5
#define TD4100_MDNIE_MAXLEN	64

struct td4100_mdnie_cmd {
	const u8 *data;
	size_t len;
};

enum { '''+', '.join('MDNIE_'+s for s in S)+''' };

'''
for s in S:
    for i in range(5):
        v=A['%s_%d'%(s,i+1)]; assert v[0]==R[i] and len(v)<=64,(s,i,len(v)); assert i!=2 or len(v)>=55
        o+='static const u8 %s_%d[] = {\n'%(s.lower(),i+1)+''.join('\t'+', '.join('0x%02X'%x for x in v[k:k+12])+',\n' for k in range(0,len(v),12))+'};\n\n'
o+='static const struct td4100_mdnie_cmd td4100_mdnie[][TD4100_MDNIE_CMDS] = {\n'+''.join('\t[MDNIE_%s] = {\n'%s+''.join('\t\t{ %s_%d, sizeof(%s_%d) },\n'%(s.lower(),i,s.lower(),i) for i in range(1,6))+'\t},\n' for s in S)+'};\n\n#endif\n'
open(D+'panel-samsung-td4100-j3y17-mdnie.h','w').write(o)
p=D+'panel-samsung-td4100-j3y17.c'; c=open(p).read()
K=os.path.expanduser('~/oneui9/scr/nomdnie-')+hashlib.md5(p.encode()).hexdigest()   # the file before this change, to run the script again
if 'td4100_mdnie_apply' in c: c=open(K).read()
else: open(K,'w').write(c)
def r(a,b):
    global c
    assert c.count(a)==1,a; c=c.replace(a,b)
r('#include "panel-samsung-td4100-j3y17.h"\n','#include "panel-samsung-td4100-j3y17.h"\n#include "panel-samsung-td4100-j3y17-mdnie.h"\n')
r('	bool			need_init;	/* full init after power-up */\n','''	bool			need_init;	/* full init after power-up */

	/* colour tables, /sys/class/mdnie/mdnie */
	struct device		*mdnie;
	int			mode, scenario, night, night_level;
	int			white[3];	/* white balance, 0..-250 */
	u8			sent[TD4100_MDNIE_CMDS][TD4100_MDNIE_MAXLEN];
''')
r('/* J3: off = display off + backlight IC off','''/*
 * Blue light filter: strengths 0..10 are colour temperatures from about 5800 K down
 * to 2700 K, as green and blue gains (0xFC = unchanged, red stays unchanged).
 */
static const u8 td4100_night[][2] = {
	{ 0xEE, 0xDE }, { 0xEA, 0xD3 }, { 0xE5, 0xC8 }, { 0xDF, 0xBB },
	{ 0xD8, 0xAD }, { 0xD1, 0x9E }, { 0xC9, 0x8E }, { 0xC1, 0x7E },
	{ 0xB9, 0x6F }, { 0xB0, 0x61 }, { 0xA7, 0x54 },
};

static int td4100_mdnie_table(struct td4100 *td)
{
	bool automatic = td->mode >= 3;

	if (td->scenario == 9 || td->mode == 5)
		return MDNIE_AUTO_EBOOK;
	if (td->mode == 0)	/* today's framework: "Natural" */
		return MDNIE_NATURAL_UI;
	if (!automatic)
		return MDNIE_DYNAMIC_UI + td->mode;
	if (td->scenario == 1)
		return MDNIE_AUTO_VIDEO;
	if (td->scenario == 4)
		return MDNIE_AUTO_CAMERA;
	return MDNIE_AUTO_UI;
}

/* what the init table leaves in the panel */
static void td4100_mdnie_reset(struct td4100 *td)
{
	int i;

	for (i = 0; i < TD4100_MDNIE_CMDS; i++)
		memcpy(td->sent[i], td4100_mdnie[MDNIE_AUTO_UI][i].data,
		       td4100_mdnie[MDNIE_AUTO_UI][i].len);
}

/* only commands whose bytes changed are sent; called with td->lock held */
static void td4100_mdnie_apply(struct td4100 *td)
{
	const struct td4100_mdnie_cmd *t = td4100_mdnie[td4100_mdnie_table(td)];
	u8 buf[TD4100_MDNIE_MAXLEN];
	int i, k;

	if (!td->enabled)
		return;		/* td4100_enable() does it */

	for (i = 0; i < TD4100_MDNIE_CMDS; i++) {
		memcpy(buf, t[i].data, t[i].len);
		if (buf[0] == 0xC8 && (td->night || td->white[0] || td->white[1] ||
				       td->white[2])) {
			const u8 *g = td4100_night[td->night_level];
			int gain[3] = { 0xFC, 0xFC, 0xFC };

			if (td->night) {
				gain[1] = g[0];
				gain[2] = g[1];
			}
			buf[1] = 0x01;
			for (k = 0; k < 9; k++)		/* three sets of R, G, B */
				buf[6 + 6 * k] = gain[k % 3] *
					(0xFC + td->white[k % 3]) / 0xFC;
		}
		if (!memcmp(buf, td->sent[i], t[i].len))
			continue;
		if (!td4100_write(td, buf, t[i].len))
			memcpy(td->sent[i], buf, t[i].len);
	}
}

static ssize_t mode_show(struct device *dev, struct device_attribute *a, char *buf)
{
	struct td4100 *td = dev_get_drvdata(dev);

	return sprintf(buf, "%d\\n", td->mode);
}

static ssize_t mode_store(struct device *dev, struct device_attribute *a,
			  const char *buf, size_t n)
{
	struct td4100 *td = dev_get_drvdata(dev);
	int v;

	if (kstrtoint(buf, 0, &v) || v < 0 || v > 5)
		return -EINVAL;
	mutex_lock(&td->lock);
	td->mode = v;
	td4100_mdnie_apply(td);
	mutex_unlock(&td->lock);
	return n;
}
static DEVICE_ATTR_RW(mode);

static ssize_t scenario_show(struct device *dev, struct device_attribute *a, char *buf)
{
	struct td4100 *td = dev_get_drvdata(dev);

	return sprintf(buf, "%d\\n", td->scenario);
}

static ssize_t scenario_store(struct device *dev, struct device_attribute *a,
			      const char *buf, size_t n)
{
	struct td4100 *td = dev_get_drvdata(dev);
	int v;

	if (kstrtoint(buf, 0, &v) || v < 0)
		return -EINVAL;
	mutex_lock(&td->lock);
	td->scenario = v;
	td4100_mdnie_apply(td);
	mutex_unlock(&td->lock);
	return n;
}
static DEVICE_ATTR_RW(scenario);

static ssize_t night_mode_show(struct device *dev, struct device_attribute *a, char *buf)
{
	struct td4100 *td = dev_get_drvdata(dev);

	return sprintf(buf, "%d %d\\n", td->night, td->night_level);
}

/* "<on> <strength>": 0..10 set by hand, 11..101 chosen by the adaptive mode */
static ssize_t night_mode_store(struct device *dev, struct device_attribute *a,
				const char *buf, size_t n)
{
	struct td4100 *td = dev_get_drvdata(dev);
	int on, level = 5;

	if (sscanf(buf, "%d %d", &on, &level) < 1)
		return -EINVAL;
	if (level > 10)
		level = (level - 11) / 9;
	mutex_lock(&td->lock);
	td->night = !!on;
	td->night_level = clamp(level, 0, 10);
	td4100_mdnie_apply(td);
	mutex_unlock(&td->lock);
	return n;
}
static DEVICE_ATTR_RW(night_mode);

static ssize_t whiteRGB_show(struct device *dev, struct device_attribute *a, char *buf)
{
	struct td4100 *td = dev_get_drvdata(dev);

	return sprintf(buf, "%d %d %d\\n", td->white[0], td->white[1], td->white[2]);
}

/* "<red> <green> <blue>": how much less of each, 0..-250 */
static ssize_t whiteRGB_store(struct device *dev, struct device_attribute *a,
			      const char *buf, size_t n)
{
	struct td4100 *td = dev_get_drvdata(dev);
	int w[3], i;

	if (sscanf(buf, "%d %d %d", &w[0], &w[1], &w[2]) != 3)
		return -EINVAL;
	mutex_lock(&td->lock);
	for (i = 0; i < 3; i++)
		td->white[i] = clamp(w[i], -250, 0);
	td4100_mdnie_apply(td);
	mutex_unlock(&td->lock);
	return n;
}
static DEVICE_ATTR_RW(whiteRGB);

static struct attribute *td4100_mdnie_attrs[] = {
	&dev_attr_mode.attr,
	&dev_attr_scenario.attr,
	&dev_attr_night_mode.attr,
	&dev_attr_whiteRGB.attr,
	NULL,
};
ATTRIBUTE_GROUPS(td4100_mdnie);

/* missing colour controls are not worth losing the display for */
static void td4100_mdnie_register(struct td4100 *td)
{
	struct class *cls = class_create(THIS_MODULE, "mdnie");

	if (IS_ERR(cls))
		return;
	td->mdnie = device_create_with_groups(cls, &td->dsi->dev, 0, td,
					      td4100_mdnie_groups, "mdnie");
	if (IS_ERR(td->mdnie)) {
		td->mdnie = NULL;
		class_destroy(cls);
	}
}

/* J3: off = display off + backlight IC off''')
r('''		msleep(100);
		td->need_init = false;
''','''		msleep(100);
		td->need_init = false;
		td4100_mdnie_reset(td);
''')
r('''	td4100_set_brightness(td);
	dev_info(&td->dsi->dev, "display on, brightness''','''	td4100_mdnie_apply(td);
	td4100_set_brightness(td);
	dev_info(&td->dsi->dev, "display on, brightness''')
r('''	mutex_init(&td->lock);
	mipi_dsi_set_drvdata(dsi, td);
''','''	mutex_init(&td->lock);
	mipi_dsi_set_drvdata(dsi, td);
	td->mode = 4;
	td4100_mdnie_reset(td);
''')
r('''	dev_info(dev, "TD4100 rev %u, %s, isl98611 %s\\n", rev,''','''	td4100_mdnie_register(td);

	dev_info(dev, "TD4100 rev %u, %s, isl98611 %s\\n", rev,''')
r('''	struct td4100 *td = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);''','''	struct td4100 *td = mipi_dsi_get_drvdata(dsi);

	if (td->mdnie) {
		struct class *cls = td->mdnie->class;

		device_unregister(td->mdnie);
		class_destroy(cls);
	}
	mipi_dsi_detach(dsi);''')
open(p,'w').write(c); print('mdnie in',p)
