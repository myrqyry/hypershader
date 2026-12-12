/* JSMN 1.0.0 by Serge A. Zaitsev <zserge@github.com> (MIT) */
#ifndef JSMN_H
#define JSMN_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { JSMN_UNDEFINED = 0, JSMN_OBJECT = 1, JSMN_ARRAY = 2, JSMN_STRING = 3, JSMN_PRIMITIVE = 4 } jsmntype_t;

typedef struct {
	jsmntype_t type;
	int start;
	int end;
	int size;
#ifdef JSMN_PARENT_LINKS
	int parent;
#endif
} jsmntok_t;

typedef struct {
	unsigned int pos;     /* offset in the JSON string */
	unsigned int toknext; /* next token to allocate */
	int toksuper;         /* superior token node, e.g parent object or array */
} jsmn_parser;

void jsmn_init(jsmn_parser *parser);

/* Parse one complete JSON document with a freshly initialized parser.
 * NULL tokens validates and counts, otherwise emits preorder raw slices.
 * Container sizes count direct children (object keys and values separately).
 * Returns 0 for whitespace, -1 for malformed input, excessive depth or capacity. */
int jsmn_parse(jsmn_parser *parser, const char *js, size_t len, jsmntok_t *tokens, unsigned int num_tokens);

#ifdef __cplusplus
}
#endif

#endif /* JSMN_H */
