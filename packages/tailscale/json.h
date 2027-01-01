/* Reads JSON as it comes, in pieces of any size, and keeps nothing of it but where it is: for every value that is no list and no object,
 * value() is called with the names of everything around it. So a list of a thousand computers needs no more memory than one of two. */
#define DEEP 12
#define WORD 24
#define VAL 160
struct json { int deep, state, esc, uni, n; char key[DEEP][WORD]; int index[DEEP]; char list[DEEP], want; char v[VAL]; int text; };	/* key[i]: the name of the i-th level; index[i]: the number in a list */
static void value(struct json *j); static void closed(struct json *j);	/* closed: an object or list ends, whose level is deep + 1 now */
static int at(struct json *j, int i, const char *k) { return i < j->deep && i < DEEP && !j->list[i] && !strcmp(j->key[i], k); }
static void json_start(struct json *j) { memset(j, 0, sizeof *j); }
static void json_put(struct json *j, int c) { if (j->n < VAL - 1) j->v[j->n++] = c; }
static void json_done(struct json *j)	/* a value or a name is complete */
{
	j->v[j->n] = 0; if (j->deep && j->deep <= DEEP && !j->list[j->deep - 1] && !j->want) { strncpy(j->key[j->deep - 1], j->v, WORD - 1); j->key[j->deep - 1][WORD - 1] = 0; } else if (j->deep && j->deep <= DEEP) value(j); j->n = 0; j->text = 0;
}
static void json_add(struct json *j, const unsigned char *p, int n)
{
	for (; n--; p++) {
		int c = *p, d = j->deep - 1;
		if (j->state == 1) {		/* inside of a text */
			if (j->uni) { j->esc = j->esc << 4 | (c >= 'a' ? c - 87 : c >= 'A' ? c - 55 : c - 48); if (!--j->uni) json_put(j, j->esc < 127 && j->esc >= 32 ? j->esc : '?'), j->esc = 0; continue; }
			if (j->esc) { j->esc = 0; if (c == 'u') { j->uni = 4; continue; } json_put(j, c == 'n' || c == 't' || c == 'r' || c == 'b' || c == 'f' ? ' ' : c); continue; }
			if (c == '\\') { j->esc = 1; continue; } if (c == '"') { j->state = 0; j->text = 1; json_done(j); continue; } json_put(j, c < 32 ? '?' : c); continue;
		}
		if (j->state == 2) { if (c != ',' && c != '}' && c != ']' && c > ' ') { json_put(j, c); continue; } j->state = 0; json_done(j); }	/* a number or a word; what ends it is looked at below */
		if (c <= ' ') continue;
		if (c == '{' || c == '[') { if (j->deep < DEEP) j->list[j->deep] = c == '[', j->index[j->deep] = 0, j->key[j->deep][0] = 0; j->deep++; j->want = 0; }
		else if (c == '}' || c == ']') { if (j->deep) { j->deep--; closed(j); } j->want = 1; }
		else if (c == ':') j->want = 1;
		else if (c == ',') { if (d >= 0 && d < DEEP) { if (j->list[d]) j->index[d]++; else j->want = 0; } }
		else if (c == '"') j->state = 1, j->n = 0; else j->state = 2, j->n = 0, json_put(j, c);
	}
}
