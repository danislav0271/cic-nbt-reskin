/*
 * hello: first program for the CIC built without the QNX SDK (plan M0.5).
 *
 * Writes one small text file into the directory given as argument 1 (the USB stick,
 * default /fs/usb0) and nothing anywhere else. Reads nothing from the system.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "/fs/usb0";
	char path[256];
	FILE *f;

	if (strlen(dir) > sizeof(path) - 32)
		return 2;
	strcpy(path, dir);
	strcat(path, "/HELLO_SH4.TXT");
	f = fopen(path, "w");
	if (!f)
		return 1;
	fprintf(f, "hello from cic-sh4 (gcc %s), pid %d\n", __VERSION__, (int)getpid());
	fclose(f);
	return 0;
}
