/* libnix takes the decimal point from locale.library once setlocale() is
   linked in: with a Turkish (or German...) locale atof(".5") is then 0. */
#include <stdio.h>
#include <stdlib.h>
#include <locale.h>
static void show(const char *what)
{
	float f = -1;
	sscanf("1.5", "%f", &f);
	printf("%s: atof(.682)*1000=%d atof(0,5)*1000=%d sscanf(1.5)*1000=%d strtod(.25)*1000=%d\n", what,
		(int)(atof(".682") * 1000), (int)(atof("0,5") * 1000), (int)(f * 1000), (int)(strtod(".25", 0) * 1000));
}
int main(void)
{
	show("at start");
	setlocale(LC_ALL, "");
	show("setlocale(LC_ALL, \"\")");
	setlocale(LC_ALL, "C");
	show("setlocale(LC_ALL, \"C\")");
	return 0;
}
