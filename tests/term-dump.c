/*
 * Shows what PinxTerm would show, as text, to compare with other terminals:
 *   term-dump [COLSxROWS] <recording     (tests/term.sh uses it)
 * With NARROW set it is resized a few times on the way.
 */
#define main pinxterm_main
#include "../src/pinxterm.c"
#undef main

int main(int argc, char **argv) {
	int cols = 100, rows = 28;
	if (argc > 1) {
		sscanf(argv[1], "%dx%d", &cols, &rows);
	}
	setlocale(LC_CTYPE, "C.UTF-8");
	T.title = "dump";
	open_window();
	resize(cols, rows);
	T.fd = open("/dev/null", O_RDWR);
	size_t n, total = 0;
	unsigned char b[4096];
	bool narrow = getenv("NARROW");
	while ((n = fread(b, 1, sizeof(b), stdin)) > 0) {
		for (size_t i = 0; i < n; i++) {
			feed(b[i]);
			if (narrow && ++total % 997 == 0) {
				resize(1 + rand() % 120, 1 + rand() % 40);
				look_back(rand() % 50);
				T.ay = T.pushed - rand() % 50;
				T.by = T.pushed + rand() % T.rows;
				T.ax = rand() % T.cols;
				T.bx = rand() % T.cols;
				T.marked = true;
				T.unit = 1 + rand() % 3;
				stretch();
				free(marked_text());
				new_picture();
				render();
			}
		}
	}
	render();
	XSync(T.d, False);
	for (int y = 0; y < T.rows; y++) {
		char out[MAX_COLS * 4 + 1];
		size_t k = 0;
		for (int x = 0; x < T.cols; x++) {
			if (!(T.page[y].c[x].at & TAIL)) {
				k += (size_t)utf8(T.page[y].c[x].ch, out + k);
			}
		}
		while (k && out[k - 1] == ' ') {
			k--;
		}
		out[k] = 0;
		puts(out);
	}
	return 0;
}
