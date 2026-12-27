#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/i2c-dev.h>
#include <linux/input.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_auto = 0;

static void pause_step(const char *msg)
{
	char line[64];
	if (g_auto)
		return;
	printf("\n>>> %s [Appuie sur Entree pour continuer] ", msg);
	fflush(stdout);
	if (!fgets(line, sizeof(line), stdin))
		return;
}

static void write_str(const char *path, const char *val)
{
	int fd = open(path, O_WRONLY);
	if (fd >= 0) {
		ssize_t r = write(fd, val, strlen(val));
		(void)r;
		close(fd);
	}
}

static int read_int_file(const char *path, int *out)
{
	FILE *f = fopen(path, "r");
	int rc;
	if (!f)
		return -1;
	rc = fscanf(f, "%d", out);
	fclose(f);
	return rc == 1 ? 0 : -1;
}

static void dump_file(const char *title, const char *path)
{
	FILE *f = fopen(path, "r");
	char buf[256];
	printf("--- %s (%s) ---\n", title, path);
	if (!f) {
		printf("  (indisponible: %s)\n", strerror(errno));
		return;
	}
	while (fgets(buf, sizeof(buf), f))
		fputs(buf, stdout);
	fclose(f);
}

static int find_input_by_name(const char *substr, char *dev_out, size_t len)
{
	int i;
	for (i = 0; i < 10; i++) {
		char dev[32], name[128] = { 0 };
		int fd;
		snprintf(dev, sizeof(dev), "/dev/input/event%d", i);
		fd = open(dev, O_RDONLY);
		if (fd < 0)
			continue;
		ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
		close(fd);
		if (strstr(name, substr)) {
			snprintf(dev_out, len, "%s", dev);
			return 0;
		}
	}
	return -1;
}

static void step1_leds(void)
{
	static const char *leds[4] = {
		"mini210s:led1", "mini210s:led2", "mini210s:led3", "mini210s:led4"
	};
	int i, round;

	printf("\n[ETAPE 1/10] Test des 4 LEDs (GPJ2_0..3)\n");
	for (i = 0; i < 4; i++) {
		char p[128];
		snprintf(p, sizeof(p), "/sys/class/leds/%s/brightness", leds[i]);
		if (access(p, W_OK) == 0) {
			printf("  Allumage %s...\n", leds[i]);
			write_str(p, "1");
			usleep(350000);
			write_str(p, "0");
		} else {
			printf("  %s absente!\n", leds[i]);
		}
	}
	for (round = 0; round < 2; round++) {
		for (i = 0; i < 4; i++) {
			char p[128];
			snprintf(p, sizeof(p), "/sys/class/leds/%s/brightness", leds[i]);
			write_str(p, "1");
			usleep(120000);
			write_str(p, "0");
		}
	}
	pause_step("Les 4 LEDs ont-elles bien clignote ?");
}

static void step2_buzzer(void)
{
	char dev[32];
	int fd, t;
	static const int tones[] = { 523, 659, 784, 1046, 0 };

	printf("\n[ETAPE 2/10] Test du Buzzer (PWM0 / GPD0_0)\n");
	if (find_input_by_name("beeper", dev, sizeof(dev)) < 0) {
		printf("  pwm-beeper non trouve!\n");
		return;
	}
	fd = open(dev, O_RDWR);
	if (fd < 0) {
		printf("  ouverture %s echouee: %s\n", dev, strerror(errno));
		return;
	}
	printf("  Lecture de 4 notes sur %s...\n", dev);
	for (t = 0; t < 4; t++) {
		struct input_event ev = { 0 };
		ev.type = EV_SND;
		ev.code = SND_TONE;
		ev.value = tones[t];
		printf("  Note %d/4: %d Hz\n", t + 1, tones[t]);
		ssize_t r = write(fd, &ev, sizeof(ev));
		(void)r;
		usleep(350000);
		ev.value = 0;
		r = write(fd, &ev, sizeof(ev));
		(void)r;
		usleep(650000);
	}
	close(fd);
	pause_step("As-tu entendu les 4 notes du buzzer ?");
}

static void step3_buttons(void)
{
	char dev1[32], dev2[32];
	int nfds = 0, i, tick, count = 0;
	struct pollfd pfds[3];
	const char *labels[2];

	printf("\n[ETAPE 3/10] Test des boutons (carte gpio-keys + ecran 1-wire)\n");
	if (find_input_by_name("gpio-keys", dev1, sizeof(dev1)) == 0) {
		int fd = open(dev1, O_RDONLY | O_NONBLOCK);
		if (fd >= 0) {
			printf("  gpio-keys: %s\n", dev1);
			labels[nfds] = "carte";
			pfds[nfds].fd = fd;
			pfds[nfds].events = POLLIN;
			nfds++;
		}
	}
	if (find_input_by_name("1wire-keys", dev2, sizeof(dev2)) == 0) {
		int fd = open(dev2, O_RDONLY | O_NONBLOCK);
		if (fd >= 0) {
			printf("  1wire-keys (ecran): %s\n", dev2);
			labels[nfds] = "ecran-1wire";
			pfds[nfds].fd = fd;
			pfds[nfds].events = POLLIN;
			nfds++;
		}
	}
	if (!nfds) {
		printf("  Aucun peripherique bouton trouve!\n");
		return;
	}
	if (g_auto) {
		for (i = 0; i < nfds; i++) close(pfds[i].fd);
		return;
	}
	pfds[nfds].fd = STDIN_FILENO;
	pfds[nfds].events = POLLIN;
	printf("  Appuie sur chacun des boutons carte et ecran (15s max, ou Entree pour passer)...\n");
	for (tick = 0; tick < 150; tick++) {
		if (poll(pfds, nfds + 1, 100) <= 0)
			continue;
		if (pfds[nfds].revents & POLLIN) {
			char dummy[32];
			ssize_t r = read(STDIN_FILENO, dummy, sizeof(dummy));
			(void)r;
			break;
		}
		for (i = 0; i < nfds; i++) {
			struct input_event ev;
			if (!(pfds[i].revents & POLLIN))
				continue;
			while (read(pfds[i].fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_KEY) {
					printf("  BOUTON [%s] code=%u -> %s\n", labels[i], ev.code,
					       ev.value ? "APPUI" : "RELACHE");
					count++;
				}
			}
		}
	}
	for (i = 0; i < nfds; i++)
		close(pfds[i].fd);
	printf("  Fin test boutons (%d evenements recus)\n", count);
}

static void step4_adc(void)
{
	const char *path = "/sys/bus/iio/devices/iio:device0/in_voltage0_raw";
	int val = 0, i, loops = g_auto ? 3 : 40;

	printf("\n[ETAPE 4/10] Test du potentiometre (ADC S5PV210 AIN0)\n");
	if (read_int_file(path, &val) < 0) {
		printf("  %s indisponible (%s)\n", path, strerror(errno));
		return;
	}
	if (!g_auto)
		printf("  Tourne le potentiometre (8s)...\n");
	for (i = 0; i < loops; i++) {
		if (read_int_file(path, &val) == 0) {
			int bars = (val * 40) / 4095;
			int b;
			printf("\r  AIN0 = %4d / 4095 [", val);
			for (b = 0; b < 40; b++)
				putchar(b < bars ? '#' : ' ');
			printf("]");
			fflush(stdout);
		}
		usleep(200000);
	}
	printf("\n");
	pause_step("La valeur du potentiometre a-t-elle varie ?");
}

static void step5_eeprom(void)
{
	const char *paths[] = {
		"/sys/bus/i2c/devices/0-0050/eeprom",
		"/sys/bus/nvmem/devices/0-00500/nvmem",
		NULL
	};
	int fd = -1, i;
	uint8_t buf[64];

	printf("\n[ETAPE 5/10] Test de l'EEPROM 24c08 (i2c-0 @ 0x50, lecture seule)\n");
	for (i = 0; paths[i]; i++) {
		fd = open(paths[i], O_RDONLY);
		if (fd >= 0) {
			printf("  Ouverture %s OK\n", paths[i]);
			break;
		}
	}
	if (fd < 0) {
		printf("  EEPROM 24c08 non trouvee dans sysfs\n");
		return;
	}
	ssize_t n = read(fd, buf, sizeof(buf));
	close(fd);
	if (n > 0) {
		printf("  Premiers %zd octets:", n);
		for (i = 0; i < n; i++) {
			if ((i % 16) == 0)
				printf("\n  %04x:", i);
			printf(" %02x", buf[i]);
		}
		printf("\n");
	}
	pause_step("EEPROM 24c08 lue avec succes");
}

static void step6_lcd_bl(void)
{
	int fd = open("/dev/fb0", O_RDWR);

	printf("\n[ETAPE 6/10] Test ecran S700 (/dev/fb0) & retroeclairage 1-wire\n");
	if (fd < 0) {
		printf("  /dev/fb0 indisponible: %s\n", strerror(errno));
	} else {
		struct fb_var_screeninfo v;
		struct fb_fix_screeninfo f;
		if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0 &&
		    ioctl(fd, FBIOGET_FSCREENINFO, &f) == 0) {
			size_t sz = (size_t)f.line_length * v.yres;
			uint8_t *fb = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
			printf("  fb0: %ux%u %ubpp (stride=%u)\n", v.xres, v.yres, v.bits_per_pixel, f.line_length);
			if (fb != MAP_FAILED && v.bits_per_pixel == 32) {
				static const uint32_t bars[4] = {
					0x00FF0000, 0x0000FF00, 0x000000FF, 0x00FFFFFF
				};
				uint32_t y, x;
				for (y = 0; y < v.yres; y++) {
					uint32_t *row = (uint32_t *)(fb + y * f.line_length);
					for (x = 0; x < v.xres; x++)
						row[x] = bars[(x * 4) / v.xres];
				}
				munmap(fb, sz);
				printf("  Mire couleur Rouge/Vert/Bleu/Blanc affichee sur l'ecran S700\n");
			} else if (fb != MAP_FAILED) {
				munmap(fb, sz);
			}
		}
		close(fd);
	}
	if (access("/sys/class/backlight/friendlyarm-1wire/brightness", W_OK) == 0) {
		static const char *levels[] = { "20", "0", "64", "127" };
		int k;
		printf("  Variation retroeclairage 1-wire (2,5s par palier):\n");
		for (k = 0; k < 4; k++) {
			printf("    -> luminosite = %s / 127\n", levels[k]);
			write_str("/sys/class/backlight/friendlyarm-1wire/brightness", levels[k]);
			if (k < 3)
				usleep(2500000);
		}
	}
	pause_step("La mire couleur et la variation de luminosite sont-elles visibles ?");
}

static void step7_touchscreen(void)
{
	char dev[32];
	int fd, tick, x = -1, y = -1, events = 0;
	struct pollfd pfds[2];

	printf("\n[ETAPE 7/10] Test du tactile Goodix GT80x (i2c-2 @ 0x55)\n");
	if (find_input_by_name("GT80x", dev, sizeof(dev)) < 0 &&
	    find_input_by_name("Goodix", dev, sizeof(dev)) < 0) {
		printf("  Tactile Goodix GT80x non trouve dans /dev/input/event*!\n");
		return;
	}
	if (g_auto) {
		printf("  Tactile Goodix GT80x present sur %s (mode --auto)\n", dev);
		return;
	}
	fd = open(dev, O_RDONLY | O_NONBLOCK);
	if (fd < 0) {
		printf("  ouverture %s echouee: %s\n", dev, strerror(errno));
		return;
	}
	printf("  Touche l'ecran S700 a differents endroits (12s max, ou Entree pour passer)...\n");
	pfds[0].fd = fd;
	pfds[0].events = POLLIN;
	pfds[1].fd = STDIN_FILENO;
	pfds[1].events = POLLIN;
	for (tick = 0; tick < 120; tick++) {
		if (poll(pfds, 2, 100) <= 0)
			continue;
		if (pfds[1].revents & POLLIN) {
			char dummy[32];
			ssize_t r = read(STDIN_FILENO, dummy, sizeof(dummy));
			(void)r;
			break;
		}
		if (pfds[0].revents & POLLIN) {
			struct input_event ev;
			while (read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
				if (ev.type == EV_ABS && (ev.code == ABS_MT_POSITION_X || ev.code == ABS_X))
					x = ev.value;
				else if (ev.type == EV_ABS && (ev.code == ABS_MT_POSITION_Y || ev.code == ABS_Y))
					y = ev.value;
				else if (ev.type == EV_SYN && x >= 0 && y >= 0) {
					printf("  TOUCH X=%d Y=%d\n", x, y);
					events++;
					x = y = -1;
				}
			}
		}
	}
	close(fd);
	printf("  Fin test tactile (%d points recus)\n", events);
}

static void step8_network(void)
{
	int rc;
	printf("\n[ETAPE 8/10] Test reseau DM9000A (eth0)\n");
	rc = system("ifconfig eth0 up 2>/dev/null");
	(void)rc;
	usleep(500000);
	dump_file("Link carrier", "/sys/class/net/eth0/carrier");
	dump_file("MAC address", "/sys/class/net/eth0/address");
	if (!g_auto) {
		printf("  Demande DHCP sur eth0...\n");
		rc = system("udhcpc -n -q -t 4 -i eth0");
		(void)rc;
		rc = system("ifconfig eth0");
		(void)rc;
	}
	pause_step("Fin test reseau DM9000A");
}

static void step9_audio(void)
{
	int rc;
	printf("\n[ETAPE 9/10] Test codec audio WM8960 (HP/Casque + Micro)\n");
	dump_file("Cartes ALSA", "/proc/asound/cards");
	dump_file("Flux PCM ALSA", "/proc/asound/pcm");
	rc = system("ls -l /dev/snd/ 2>/dev/null");
	(void)rc;
	pause_step("Verification audio WM8960 terminee");
}

static void step10_rtc(void)
{
	int rc;
	printf("\n[ETAPE 10/10] Test de la RTC interne (/dev/rtc0)\n");
	printf("  Tentative synchro NTP (pool.ntp.org)...\n");
	rc = system("busybox ntpd -n -q -p pool.ntp.org 2>/dev/null");
	if (rc == 0) {
		printf("  Synchro NTP reussie ! Ecriture dans /dev/rtc0...\n");
		rc = system("busybox hwclock -w");
		(void)rc;
	} else {
		FILE *f = fopen("/sys/class/rtc/rtc0/time", "r");
		char buf[32] = { 0 };
		int valid = (f && fgets(buf, sizeof(buf), f) && buf[0] >= '0' && buf[0] <= '9');
		if (f)
			fclose(f);
		if (!valid) {
			printf("  NTP indisponible et RTC vierge -> initialisation date par defaut (2026-12-27 12:00:00)...\n");
			rc = system("busybox date -s '2026-12-27 12:00:00' >/dev/null && busybox hwclock -w");
			(void)rc;
		} else {
			printf("  NTP indisponible, lecture de l'heure deja presente dans la RTC :\n");
		}
	}
	dump_file("Date RTC", "/sys/class/rtc/rtc0/date");
	dump_file("Heure RTC", "/sys/class/rtc/rtc0/time");
	printf("  Attente 2s pour verifier l'incrementation...\n");
	sleep(2);
	dump_file("Heure RTC (+2s)", "/sys/class/rtc/rtc0/time");
	pause_step("La RTC a-t-elle bien avance de 2 secondes ?");
}

int main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--auto") == 0)
		g_auto = 1;

	printf("=================================================\n");
	printf("  FriendlyARM Mini210s - Suite de Test Materiel  \n");
	printf("=================================================\n");
	dump_file("Noyau", "/proc/version");

	step1_leds();
	step2_buzzer();
	step3_buttons();
	step4_adc();
	step5_eeprom();
	step6_lcd_bl();
	step7_touchscreen();
	step8_network();
	step9_audio();
	step10_rtc();

	printf("\n=== Tous les tests Mini210s sont termines ! ===\n");
	return 0;
}
