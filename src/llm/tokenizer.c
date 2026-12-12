#include "tokenizer.h"
#include "../jsmn.h"
#include <obs-module.h> /* Required for bmalloc/bzalloc/bfree/bstrdup */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define MAX_TOKEN_LEN 128
#define INITIAL_BUCKETS 262144

/* Simple Hash Table for Vocab */
typedef struct token_node {
	char *token;
	int32_t id;
	struct token_node *next;
} token_node_t;

struct llm_tokenizer {
	token_node_t **buckets;
	size_t num_buckets;
	char **reverse_map; /* ID to Token map */
	int32_t vocab_size;
	int32_t unk_id;
	int32_t bos_id;
	int32_t eos_id;
};

static uint32_t hash_str(const char *str)
{
	uint32_t hash = 5381;
	int c;
	while ((c = *str++))
		hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
	return hash;
}

static void ht_insert(llm_tokenizer_t *t, const char *token, int32_t id)
{
	uint32_t h = hash_str(token) % t->num_buckets;
	token_node_t *n = bmalloc(sizeof(token_node_t));
	n->token = bstrdup(token);
	n->id = id;
	n->next = t->buckets[h];
	t->buckets[h] = n;
}

static int32_t ht_lookup(llm_tokenizer_t *t, const char *token)
{
	uint32_t h = hash_str(token) % t->num_buckets;
	token_node_t *n = t->buckets[h];
	while (n) {
		if (strcmp(n->token, token) == 0)
			return n->id;
		n = n->next;
	}
	return -1;
}

static char *read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long len = ftell(f);
	if (len <= 0 || len > INT_MAX) {
		fclose(f);
		return NULL;
	}
	fseek(f, 0, SEEK_SET);
	char *data = bmalloc(len + 1);
	if (!data) {
		fclose(f);
		return NULL;
	}
	size_t read_bytes = fread(data, 1, len, f);
	if (read_bytes != (size_t)len || memchr(data, '\0', read_bytes)) {
		bfree(data);
		fclose(f);
		return NULL;
	}
	data[read_bytes] = '\0';
	fclose(f);
	return data;
}

/* Return the first token after a complete preorder subtree. */
static int next_token(const jsmntok_t *tokens, int count, int i)
{
    int end = tokens[i].end;
    if (tokens[i].type != JSMN_OBJECT && tokens[i].type != JSMN_ARRAY)
        return i + 1;
    for (++i; i < count && tokens[i].start < end; ++i) {}
    return i;
}

static int object_member(const char *json, const jsmntok_t *tokens, int count,
                         int object, const char *key)
{
    if (object < 0 || tokens[object].type != JSMN_OBJECT)
        return -1;
    for (int i = object + 1; i + 1 < count && tokens[i].start < tokens[object].end;
         i = next_token(tokens, count, i + 1)) {
        size_t len = (size_t)(tokens[i].end - tokens[i].start);
        if (tokens[i].type == JSMN_STRING && len == strlen(key) &&
            !memcmp(json + tokens[i].start, key, len))
            return i + 1;
    }
    return -1;
}

llm_tokenizer_t *llm_tokenizer_create(const char *json_path)
{
    char *json_str = read_file(json_path);
    if (!json_str)
        return NULL;
    const size_t length = strlen(json_str);
    jsmn_parser p;
    jsmn_init(&p);
    int count = jsmn_parse(&p, json_str, length, NULL, 0);
    if (count <= 0 || (size_t)count > SIZE_MAX / sizeof(jsmntok_t)) {
        bfree(json_str);
        return NULL;
    }
    jsmntok_t *tokens = bmalloc(sizeof(*tokens) * (size_t)count);
    jsmn_init(&p);
    if (jsmn_parse(&p, json_str, length, tokens, (unsigned)count) != count) {
        bfree(tokens);
        bfree(json_str);
        return NULL;
    }

    int model = object_member(json_str, tokens, count, 0, "model");
    int vocab = object_member(json_str, tokens, count, model >= 0 ? model : 0, "vocab");
    llm_tokenizer_t *t = NULL;
    if (vocab < 0 || tokens[vocab].type != JSMN_OBJECT || !tokens[vocab].size)
        goto done;

    t = bzalloc(sizeof(*t));
    t->num_buckets = INITIAL_BUCKETS;
    t->buckets = bzalloc(t->num_buckets * sizeof(token_node_t *));
    t->vocab_size = 262144;
    t->reverse_map = bzalloc(t->vocab_size * sizeof(char *));
    t->unk_id = 1;
    t->bos_id = 2;
    t->eos_id = 1;

    size_t inserted = 0;
    for (int i = vocab + 1; i + 1 < count && tokens[i].start < tokens[vocab].end; i += 2) {
        const jsmntok_t *key = &tokens[i], *value = &tokens[i + 1];
        if (key->type != JSMN_STRING || value->type != JSMN_PRIMITIVE ||
            value->start >= tokens[vocab].end)
            goto invalid;
        int32_t id = 0;
        /* IDs are nonnegative decimal integers within the actual reverse map. */
        for (int pos = value->start; pos < value->end; ++pos) {
            char ch = json_str[pos];
            if (ch < '0' || ch > '9' || id > (t->vocab_size - 1 - (ch - '0')) / 10)
                goto invalid;
            id = id * 10 + (ch - '0');
        }
        size_t key_len = (size_t)(key->end - key->start);
        /* The current greedy encoder supports raw keys up to MAX_TOKEN_LEN.
         * Longer or empty keys are not representable; never insert an empty alias. */
        if (!key_len || key_len > MAX_TOKEN_LEN)
            continue;
        char key_buf[MAX_TOKEN_LEN + 1];
        memcpy(key_buf, json_str + key->start, key_len);
        key_buf[key_len] = '\0';
        if (t->reverse_map[id] || ht_lookup(t, key_buf) >= 0)
            goto invalid;
        ht_insert(t, key_buf, id);
        t->reverse_map[id] = bstrdup(key_buf);
        ++inserted;
    }
    if (!inserted)
        goto invalid;
    goto done;

invalid:
    llm_tokenizer_destroy(t);
    t = NULL;
done:
    bfree(tokens);
    bfree(json_str);
    return t;
}

void llm_tokenizer_destroy(llm_tokenizer_t *t)
{
	if (!t)
		return;
	for (size_t i = 0; i < t->num_buckets; i++) {
		token_node_t *n = t->buckets[i];
		while (n) {
			token_node_t *next = n->next;
			bfree(n->token);
			bfree(n);
			n = next;
		}
	}
	for (int i = 0; i < t->vocab_size; i++) {
		if (t->reverse_map[i])
			bfree(t->reverse_map[i]);
	}
	bfree(t->reverse_map);
	bfree(t->buckets);
	bfree(t);
}

size_t llm_tokenize(llm_tokenizer_t *t, const char *text, int32_t *output, size_t max_tokens)
{
	if (!t || !text)
		return 0;
	size_t count = 0;

	/* Add BOS */
	if (count < max_tokens)
		output[count++] = t->bos_id;

	const char *ptr = text;
	while (*ptr) {
		/* Greedy strategy: find longest prefix in vocab */
		int best_len = 0;
		int32_t best_id = -1;

		/* Limit check length to reasonable token size */
		for (int len = 1; len <= MAX_TOKEN_LEN && ptr[len - 1]; len++) {
			char buf[MAX_TOKEN_LEN + 1];
			/* Map space to SPM underscore if needed? 
               Gemma usually maps space " " to " " (U+2581).
               We need to duplicate this mapping logic. 
               Hack: Try exact match first. If fail, maybe try prepending " " if at word start? */

			/* Construct candidate string. 
               Note: This is VASTLY simplified. Proper SPM handles unicode/bytes. */

			/* Attempt 1: Raw substring (for code tokens like "vec3") */
			strncpy(buf, ptr, len);
			buf[len] = '\0';

			int32_t id = ht_lookup(t, buf);
			if (id != -1) {
				best_len = len;
				best_id = id;
			}

			/* Attempt 2: Prepend space (Gemma specific) */
			/* If we are at start of word (previous was space or BOS), try " " + token */
			/* This is harder without state. */
		}

		if (best_id != -1) {
			if (count < max_tokens)
				output[count++] = best_id;
			ptr += best_len;
		} else {
			/* Unknown char, skip */
			ptr++;
		}
	}

	return count;
}

size_t llm_decode(llm_tokenizer_t *t, const int32_t *tokens, size_t num_tokens, char *output, size_t max_len)
{
	if (!t || !tokens || !output || max_len == 0)
		return 0;

	size_t written = 0;
	output[0] = '\0';

	for (size_t i = 0; i < num_tokens; i++) {
		int32_t id = tokens[i];
		if (id < 0 || id >= t->vocab_size)
			continue;

		const char *str = t->reverse_map[id];
		if (str) {
			size_t len = strlen(str);

			/* Handle SPIECE_UNDERLINE "\xe2\x96\x81" -> space " " conversion manually */
			/* Check if starts with lower-one-eighth block */
			const char *content = str;
			if (strncmp(str, "\xe2\x96\x81", 3) == 0) {
				if (written + 1 < max_len) {
					output[written++] = ' '; // Replace with space
				}
				content += 3; // Advance past underscore
				len -= 3;
			}

			/* Append remaining content */
			if (len > 0 && written + len < max_len) {
				memcpy(output + written, content, len);
				written += len;
			}
		}
	}

	if (written < max_len) {
		output[written] = '\0';
	} else {
		output[max_len - 1] = '\0';
	}
	return written;
}
