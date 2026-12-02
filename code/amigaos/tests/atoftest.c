#include <stdio.h>
#include <stdlib.h>
int main(void)
{
	const char *s[] = { ".682", "0.682", "1", ".5", "-.25", "1.1", ".02", "1e2", 0 };
	int i; float f;
	for (i = 0; s[i]; i++) {
		double a = atof(s[i]);
		f = -1; sscanf(s[i], "%f", &f);
		printf("%s: atof*1000=%d strtod*1000=%d sscanf*1000=%d\n", s[i], (int)(a * 1000), (int)(strtod(s[i], 0) * 1000), (int)(f * 1000));
	}
	return 0;
}
