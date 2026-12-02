#include <stdio.h>
#include <stdlib.h>
volatile float vals[] = { 0.682f, 1.0f, 0.5f, 0.02f, 0.33f };
unsigned char out[4];
struct cmd_t { int id; float color[4]; };
__attribute__((noinline)) void setcolor(const cmd_t *c)
{
	out[0] = c->color[0] * 255;
	out[1] = c->color[1] * 255;
	out[2] = c->color[2] * 255;
	out[3] = c->color[3] * 255;
}
int main(void)
{
	cmd_t c; int i;
	for (i = 0; i < 5; i++) {
		c.color[0] = c.color[1] = c.color[2] = c.color[3] = vals[i];
		c.color[1] = atof(i == 0 ? ".682" : "1");
		setcolor(&c);
		printf("%d: %d %d %d %d\n", i, out[0], out[1], out[2], out[3]);
	}
	return 0;
}
