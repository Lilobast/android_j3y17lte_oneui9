import sys,os
K=sys.argv[1]
def ed(p,reps):
    s=open(p).read()
    for a,b in reps:
        assert s.count(a)==1,(p,a[:60],s.count(a)); s=s.replace(a,b)
    open(p,'w').write(s)
ed(K+'/drivers/mfd/s2mpu06-irq.c',[
('''static irqreturn_t s2mpu06_irq_thread(int irq, void *data)
{''','''/*
 * J3: the headphone jack reports through the codec, whose interrupt arrives here. The stock code finds the codec by a
 * device tree link at probe time and calls it only with CONFIG_SND_SOC_COD9002X; here neither exists (and the codec's
 * device is created after this one), so the codec driver announces itself when it is ready.
 */
static struct s2mpu06_dev *j3_dev;
static void (*j3_codec_cb)(int irq1, int irq2, int irq3, int status1);
static DEFINE_MUTEX(j3_codec_lock);
static unsigned long j3_codec_since;
static int j3_codec_count;

static void j3_codec_mask(struct s2mpu06_dev *s2mpu06, bool masked)
{
	u8 mask;

	if (s2mpu06_read_reg(s2mpu06->i2c, S2MPU06_PMIC_REG_INTSRC_MASK, &mask))
		return;
	if (masked)
		mask |= S2MPU06_IRQSRC_CODEC;
	else
		mask &= ~S2MPU06_IRQSRC_CODEC;
	s2mpu06_write_reg(s2mpu06->i2c, S2MPU06_PMIC_REG_INTSRC_MASK, mask);
}

static void j3_codec_irq(struct s2mpu06_dev *s2mpu06)
{
	u8 irq1 = 0, irq2 = 0, irq3 = 0, status1 = 0;
	int ret;

	mutex_lock(&j3_codec_lock);
	/* reading clears them; the line is level triggered, so a codec that never goes quiet must be switched off */
	ret = s2mpu06_read_codec_reg(s2mpu06->codec, 0x1, &irq1);
	ret |= s2mpu06_read_codec_reg(s2mpu06->codec, 0x2, &irq2);
	ret |= s2mpu06_read_codec_reg(s2mpu06->codec, 0x3, &irq3);
	ret |= s2mpu06_read_codec_reg(s2mpu06->codec, 0x7, &status1);
	if (time_after(jiffies, j3_codec_since + HZ)) {
		j3_codec_since = jiffies;
		j3_codec_count = 0;
	}
	if (++j3_codec_count > 200) {
		pr_err("%s: too many codec interrupts (ret %d, 0x%02x 0x%02x 0x%02x), switched off\\n", __func__, ret,
		       irq1, irq2, irq3);
		j3_codec_mask(s2mpu06, true);
	} else if (!ret && j3_codec_cb) {
		if (irq1 & 0x3)
			pr_info("%s: jack 0x%02x status 0x%02x\\n", __func__, irq1, status1);
		j3_codec_cb(irq1, irq2, irq3, status1);
	}
	mutex_unlock(&j3_codec_lock);
}

/* called by the codec driver once its jack switch exists */
void j3_codec_ready(struct i2c_client *codec, void (*cb)(int, int, int, int))
{
	u8 irq, status1 = 0;

	if (!j3_dev || !codec)
		return;
	mutex_lock(&j3_codec_lock);
	j3_dev->codec = codec;
	j3_codec_cb = cb;
	/* drop what is pending, then tell the state at start */
	s2mpu06_read_codec_reg(codec, 0x1, &irq);
	s2mpu06_read_codec_reg(codec, 0x2, &irq);
	s2mpu06_read_codec_reg(codec, 0x3, &irq);
	if (!s2mpu06_read_codec_reg(codec, 0x7, &status1) && (status1 & 1))
		cb(0x2, 0, 0, status1);
	j3_codec_mask(j3_dev, false);
	mutex_unlock(&j3_codec_lock);
	pr_info("%s: jack status 0x%02x\\n", __func__, status1);
}
EXPORT_SYMBOL_GPL(j3_codec_ready);

static irqreturn_t s2mpu06_irq_thread(int irq, void *data)
{'''),
('''	u8 irq1_codec, irq2_codec, irq3_codec, status1;
''',''),
('''		if(s2mpu06->codec){
			pr_err("%s codec interrupt occur\\n", __func__);
			ret = s2mpu06_read_codec_reg(s2mpu06->codec, 0x1, &irq1_codec);
			ret = s2mpu06_read_codec_reg(s2mpu06->codec, 0x2, &irq2_codec);
			ret = s2mpu06_read_codec_reg(s2mpu06->codec, 0x3, &irq3_codec);
			ret = s2mpu06_read_codec_reg(s2mpu06->codec, 0x7, &status1);

#ifdef CONFIG_SND_SOC_COD9002X
			if(codec_notifier_flag)
				cod9002x_call_notifier(irq1_codec, irq2_codec, irq3_codec, status1);
#endif
		}
''','''		if (s2mpu06->codec)
			j3_codec_irq(s2mpu06);
'''),
('''	ret = request_threaded_irq(s2mpu06->irq, NULL, s2mpu06_irq_thread,''','''	j3_dev = s2mpu06;
	ret = request_threaded_irq(s2mpu06->irq, NULL, s2mpu06_irq_thread,'''),
])
ed(K+'/sound/soc/samsung/j3/cod9002x.c',[
('''	snd_soc_dapm_ignore_suspend(snd_soc_component_get_dapm(codec), "SPKOUTLN");
''','''	j3_codec_ready(to_i2c_client(codec->dev), cod9002x_call_notifier);

	snd_soc_dapm_ignore_suspend(snd_soc_component_get_dapm(codec), "SPKOUTLN");
'''),
('''struct notifier_block codec_notifier;
''','''struct notifier_block codec_notifier;
void j3_codec_ready(struct i2c_client *codec, void (*cb)(int, int, int, int)); /* drivers/mfd/s2mpu06-irq.c */
'''),
])
