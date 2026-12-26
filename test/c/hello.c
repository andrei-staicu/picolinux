#include <stdio.h>
int main(int argc, char **argv) { int i; printf("Hello, %s! %d\n", argc > 1 ? argv[1] : "world", argc); for (i = 0; i < 3; i++) printf("%d ", i * i); puts(""); return 7; }
