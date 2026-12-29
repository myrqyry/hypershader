#include "tokenizer.h"
#include "../jsmn.h"
#include <obs-module.h> /* Required for bmalloc/bzalloc/bfree/bstrdup */
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TOKEN_LEN 128
#define INITIAL_BUCKETS 262144
#define VOCAB_CAPACITY 262144

/* Simple hash table for vocab. */
typedef struct token_node {
	char *token;
	int32_t id;
	struct token_node *next;
} token_node_t;

/* BPE merge ranks, keyed by "left\x1fright" in byte-level token spelling. */
typedef struct merge_node {
	char *pair;
	int32_t rank;
	struct merge_node *next;
} merge_node_t;

struct llm_tokenizer {
	token_node_t **buckets;
	size_t num_buckets;
	merge_node_t **merge_buckets;
	size_t num_merge_buckets;
	size_t merge_count;
	char **reverse_map; /* ID to token map */
	bool *is_added;     /* ID came from added_tokens (special markers) */
	int32_t vocab_size;
	int32_t unk_id;
	int32_t eos_id;
	char **added;       /* added-token spellings, longest-match at encode */
	int32_t *added_ids;
	size_t added_count;
	size_t added_cap;
};

static uint32_t hash_str(const char *str)
{
	uint32_t hash = 5381;
	int c;
	while ((c = (unsigned char)*str++))
		hash = ((hash << 5) + hash) + (uint32_t)c;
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
	for (token_node_t *n = t->buckets[h]; n; n = n->next) {
		if (strcmp(n->token, token) == 0)
			return n->id;
	}
	return -1;
}

static void merge_insert(llm_tokenizer_t *t, const char *left, const char *right,
			 int32_t rank)
{
	size_t len = strlen(left) + strlen(right) + 2;
	char *pair = bmalloc(len);
	snprintf(pair, len, "%s\x1f%s", left, right);
	uint32_t h = hash_str(pair) % t->num_merge_buckets;
	merge_node_t *n = bmalloc(sizeof(merge_node_t));
	n->pair = pair;
	n->rank = rank;
	n->next = t->merge_buckets[h];
	t->merge_buckets[h] = n;
	t->merge_count++;
}

static int32_t merge_rank(llm_tokenizer_t *t, const char *left, const char *right)
{
	size_t len = strlen(left) + strlen(right) + 2;
	char *pair = bmalloc(len);
	snprintf(pair, len, "%s\x1f%s", left, right);
	uint32_t h = hash_str(pair) % t->num_merge_buckets;
	int32_t rank = -1;
	for (merge_node_t *n = t->merge_buckets[h]; n; n = n->next) {
		if (strcmp(n->pair, pair) == 0) {
			rank = n->rank;
			break;
		}
	}
	bfree(pair);
	return rank;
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
	char *data = bmalloc((size_t)len + 1);
	if (!data) {
		fclose(f);
		return NULL;
	}
	size_t read_bytes = fread(data, 1, (size_t)len, f);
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
	for (++i; i < count && tokens[i].start < end; ++i) {
	}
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

static int hex_digit(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static size_t utf8_encode(uint32_t cp, char *out)
{
	if (cp < 0x80) {
		out[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		out[0] = (char)(0xC0 | (cp >> 6));
		out[1] = (char)(0x80 | (cp & 0x3F));
		return 2;
	}
	if (cp < 0x10000) {
		out[0] = (char)(0xE0 | (cp >> 12));
		out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
		out[2] = (char)(0x80 | (cp & 0x3F));
		return 3;
	}
	out[0] = (char)(0xF0 | (cp >> 18));
	out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
	out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
	out[3] = (char)(0x80 | (cp & 0x3F));
	return 4;
}

/* Decode a JSON string slice (without quotes) to UTF-8. NULL on bad escapes
 * or an embedded NUL, which C-string vocab keys cannot represent. */
static char *json_unescape(const char *s, size_t len)
{
	char *out = bmalloc(len * 2 + 1);
	size_t w = 0;
	for (size_t i = 0; i < len; ++i) {
		if (s[i] != '\\') {
			out[w++] = s[i];
			continue;
		}
		if (++i >= len)
			goto invalid;
		switch (s[i]) {
		case '"': out[w++] = '"'; break;
		case '\\': out[w++] = '\\'; break;
		case '/': out[w++] = '/'; break;
		case 'b': out[w++] = '\b'; break;
		case 'f': out[w++] = '\f'; break;
		case 'n': out[w++] = '\n'; break;
		case 'r': out[w++] = '\r'; break;
		case 't': out[w++] = '\t'; break;
		case 'u': {
			if (i + 4 >= len)
				goto invalid;
			uint32_t cp = 0;
			for (int k = 1; k <= 4; ++k) {
				int d = hex_digit(s[i + k]);
				if (d < 0)
					goto invalid;
				cp = (cp << 4) | (uint32_t)d;
			}
			i += 4;
			if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 < len &&
			    s[i + 1] == '\\' && s[i + 2] == 'u') {
				uint32_t lo = 0;
				bool ok = true;
				for (int k = 3; k <= 6; ++k) {
					int d = hex_digit(s[i + k]);
					if (d < 0)
						ok = false;
					else
						lo = (lo << 4) | (uint32_t)d;
				}
				if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
					i += 6;
				}
			}
			if (cp == 0)
				goto invalid;
			w += utf8_encode(cp, out + w);
			break;
		}
		default:
			goto invalid;
		}
	}
	out[w] = '\0';
	return out;
invalid:
	bfree(out);
	return NULL;
}

static bool parse_id(const char *json, const jsmntok_t *tok, int32_t cap, int32_t *id)
{
	if (tok->type != JSMN_PRIMITIVE || tok->start >= tok->end)
		return false;
	int32_t value = 0;
	for (int pos = tok->start; pos < tok->end; ++pos) {
		char ch = json[pos];
		if (ch < '0' || ch > '9' || value > (cap - 1 - (ch - '0')) / 10)
			return false;
		value = value * 10 + (ch - '0');
	}
	*id = value;
	return true;
}

static bool insert_token(llm_tokenizer_t *t, const char *token, int32_t id, bool added)
{
	if (id < 0 || id >= t->vocab_size || t->reverse_map[id] ||
	    ht_lookup(t, token) >= 0)
		return false;
	ht_insert(t, token, id);
	t->reverse_map[id] = bstrdup(token);
	t->is_added[id] = added;
	return true;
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
	t->num_merge_buckets = INITIAL_BUCKETS;
	t->merge_buckets = bzalloc(t->num_merge_buckets * sizeof(merge_node_t *));
	t->vocab_size = VOCAB_CAPACITY;
	t->reverse_map = bzalloc((size_t)t->vocab_size * sizeof(char *));
	t->is_added = bzalloc((size_t)t->vocab_size * sizeof(bool));
	t->unk_id = -1;
	t->eos_id = -1;

	size_t inserted = 0;
	for (int i = vocab + 1; i + 1 < count && tokens[i].start < tokens[vocab].end; i += 2) {
		const jsmntok_t *key = &tokens[i], *value = &tokens[i + 1];
		if (key->type != JSMN_STRING || value->start >= tokens[vocab].end)
			goto invalid;
		int32_t id = 0;
		if (!parse_id(json_str, value, t->vocab_size, &id))
			goto invalid;
		char *token = json_unescape(json_str + key->start,
					    (size_t)(key->end - key->start));
		if (!token)
			goto invalid;
		/* Overlong keys are not representable by the encoder; skip them
		 * rather than inserting a truncated alias. */
		if (!token[0] || strlen(token) > MAX_TOKEN_LEN) {
			bfree(token);
			continue;
		}
		bool ok = insert_token(t, token, id, false);
		bfree(token);
		if (!ok)
			goto invalid;
		++inserted;
	}
	if (!inserted)
		goto invalid;

	/* Added tokens (Qwen <|im_start|>, <|im_end|>, <|endoftext|>, ...):
	 * not in model.vocab, matched literally before BPE. */
	int added = object_member(json_str, tokens, count, 0, "added_tokens");
	if (added >= 0 && tokens[added].type == JSMN_ARRAY) {
		for (int i = added + 1; i < count && tokens[i].start < tokens[added].end;
		     i = next_token(tokens, count, i)) {
			if (tokens[i].type != JSMN_OBJECT)
				continue;
			int id_tok = object_member(json_str, tokens, count, i, "id");
			int content_tok = object_member(json_str, tokens, count, i, "content");
			if (id_tok < 0 || content_tok < 0 ||
			    tokens[content_tok].type != JSMN_STRING)
				continue;
			int32_t id = 0;
			if (!parse_id(json_str, &tokens[id_tok], t->vocab_size, &id))
				goto invalid;
			char *content = json_unescape(
				json_str + tokens[content_tok].start,
				(size_t)(tokens[content_tok].end - tokens[content_tok].start));
			if (!content || !content[0] || strlen(content) > MAX_TOKEN_LEN) {
				bfree(content);
				continue;
			}
			if (!insert_token(t, content, id, true)) {
				bfree(content);
				goto invalid;
			}
			if (t->added_count == t->added_cap) {
				t->added_cap = t->added_cap ? t->added_cap * 2 : 32;
				t->added = brealloc(t->added, t->added_cap * sizeof(char *));
				t->added_ids = brealloc(t->added_ids,
							t->added_cap * sizeof(int32_t));
			}
			t->added[t->added_count] = content;
			t->added_ids[t->added_count] = id;
			t->added_count++;
			if (strcmp(content, "<|endoftext|>") == 0 ||
			    strcmp(content, "<|im_end|>") == 0)
				t->eos_id = id;
		}
	}

	/* BPE merges, in rank order. Byte-level spellings contain no literal
	 * space, so the first space separates the pair. Absent merges leave
	 * the greedy fallback in llm_tokenize. */
	int merges = object_member(json_str, tokens, count, model >= 0 ? model : 0, "merges");
	if (merges >= 0 && tokens[merges].type == JSMN_ARRAY) {
		int32_t rank = 0;
		for (int i = merges + 1; i < count && tokens[i].start < tokens[merges].end;
		     ++i, ++rank) {
			if (tokens[i].type != JSMN_STRING)
				continue;
			char *merge = json_unescape(json_str + tokens[i].start,
						    (size_t)(tokens[i].end - tokens[i].start));
			if (!merge)
				goto invalid;
			char *space = strchr(merge, ' ');
			if (space && space != merge && space[1]) {
				*space = '\0';
				merge_insert(t, merge, space + 1, rank);
			}
			bfree(merge);
		}
	}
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
	if (t->buckets) {
		for (size_t i = 0; i < t->num_buckets; i++) {
			token_node_t *n = t->buckets[i];
			while (n) {
				token_node_t *next = n->next;
				bfree(n->token);
				bfree(n);
				n = next;
			}
		}
	}
	if (t->merge_buckets) {
		for (size_t i = 0; i < t->num_merge_buckets; i++) {
			merge_node_t *n = t->merge_buckets[i];
			while (n) {
				merge_node_t *next = n->next;
				bfree(n->pair);
				bfree(n);
				n = next;
			}
		}
	}
	if (t->reverse_map) {
		for (int i = 0; i < t->vocab_size; i++)
			bfree(t->reverse_map[i]);
	}
	for (size_t i = 0; i < t->added_count; i++)
		bfree(t->added[i]);
	bfree(t->added);
	bfree(t->added_ids);
	bfree(t->is_added);
	bfree(t->reverse_map);
	bfree(t->merge_buckets);
	bfree(t->buckets);
	bfree(t);
}

/* GPT-2/Qwen byte-level alphabet: printable bytes map to themselves, the
 * rest to U+0100.. in order. Space is Ġ (U+0120), newline Ċ (U+010A). */
static uint32_t byte_to_codepoint(unsigned char b)
{
	if ((b >= 33 && b <= 126) || (b >= 161 && b <= 172) || b >= 174)
		return b;
	uint32_t n = 0;
	for (int i = 0; i < b; ++i) {
		if (!((i >= 33 && i <= 126) || (i >= 161 && i <= 172) || i >= 174))
			n++;
	}
	return 256 + n;
}

static int codepoint_to_byte(uint32_t cp)
{
	if ((cp >= 33 && cp <= 126) || (cp >= 161 && cp <= 172) ||
	    (cp >= 174 && cp <= 255))
		return (int)cp;
	if (cp >= 256 && cp < 256 + 68) {
		uint32_t n = cp - 256;
		for (int i = 0; i < 256; ++i) {
			if ((i >= 33 && i <= 126) || (i >= 161 && i <= 172) || i >= 174)
				continue;
			if (n-- == 0)
				return i;
		}
	}
	return -1;
}

static size_t utf8_decode(const char *s, size_t len, uint32_t *cp)
{
	unsigned char c = (unsigned char)s[0];
	if (c < 0x80) {
		*cp = c;
		return 1;
	}
	int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : (c >= 0xC0) ? 1 : -1;
	if (extra < 0 || len < (size_t)extra + 1) {
		*cp = c;
		return 1;
	}
	uint32_t value = c & (0x7F >> (extra + 1));
	for (int i = 1; i <= extra; ++i) {
		unsigned char cc = (unsigned char)s[i];
		if ((cc & 0xC0) != 0x80) {
			*cp = c;
			return 1;
		}
		value = (value << 6) | (cc & 0x3F);
	}
	*cp = value;
	return (size_t)extra + 1;
}

typedef struct {
	int32_t *output;
	size_t max_tokens;
	size_t count;
} emit_ctx_t;

static void emit(emit_ctx_t *ctx, int32_t id)
{
	if (ctx->output && ctx->count < ctx->max_tokens)
		ctx->output[ctx->count] = id;
	ctx->count++;
}

/* Greedy longest-match over the byte-level spelling of a text span.
 * Fallback for tokenizers without merges. */
static void encode_greedy(llm_tokenizer_t *t, const char *text, size_t len,
			  emit_ctx_t *ctx)
{
	char *mapped = bmalloc(len * 2 + 1);
	size_t mlen = 0;
	for (size_t i = 0; i < len; ++i)
		mlen += utf8_encode(byte_to_codepoint((unsigned char)text[i]),
				    mapped + mlen);
	mapped[mlen] = '\0';

	size_t pos = 0;
	while (pos < mlen) {
		size_t best_len = 0;
		int32_t best_id = -1;
		size_t limit = mlen - pos < MAX_TOKEN_LEN ? mlen - pos : MAX_TOKEN_LEN;
		for (size_t l = 1; l <= limit; ++l) {
			char saved = mapped[pos + l];
			mapped[pos + l] = '\0';
			int32_t id = ht_lookup(t, mapped + pos);
			mapped[pos + l] = saved;
			if (id != -1) {
				best_len = l;
				best_id = id;
			}
		}
		if (best_id != -1) {
			emit(ctx, best_id);
			pos += best_len;
		} else {
			uint32_t cp;
			pos += utf8_decode(mapped + pos, mlen - pos, &cp);
		}
	}
	bfree(mapped);
}

/* One pre-tokenized chunk through BPE merges. */
static void encode_chunk_bpe(llm_tokenizer_t *t, const char *text, size_t len,
			     emit_ctx_t *ctx)
{
	if (!len)
		return;
	char **symbols = bmalloc(len * sizeof(char *));
	size_t count = 0;
	for (size_t i = 0; i < len; ++i) {
		char buf[4];
		size_t n = utf8_encode(byte_to_codepoint((unsigned char)text[i]), buf);
		symbols[count] = bmalloc(n + 1);
		memcpy(symbols[count], buf, n);
		symbols[count][n] = '\0';
		count++;
	}

	while (count > 1) {
		int32_t best_rank = -1;
		for (size_t i = 0; i + 1 < count; ++i) {
			int32_t rank = merge_rank(t, symbols[i], symbols[i + 1]);
			if (rank >= 0 && (best_rank < 0 || rank < best_rank))
				best_rank = rank;
		}
		if (best_rank < 0)
			break;
		size_t w = 0;
		for (size_t i = 0; i < count;) {
			if (i + 1 < count &&
			    merge_rank(t, symbols[i], symbols[i + 1]) == best_rank) {
				size_t la = strlen(symbols[i]), lb = strlen(symbols[i + 1]);
				char *merged = bmalloc(la + lb + 1);
				memcpy(merged, symbols[i], la);
				memcpy(merged + la, symbols[i + 1], lb + 1);
				bfree(symbols[i]);
				bfree(symbols[i + 1]);
				symbols[w++] = merged;
				i += 2;
			} else {
				symbols[w++] = symbols[i++];
			}
		}
		count = w;
	}

	for (size_t i = 0; i < count; ++i) {
		int32_t id = ht_lookup(t, symbols[i]);
		if (id >= 0)
			emit(ctx, id);
		else if (t->unk_id >= 0)
			emit(ctx, t->unk_id);
		bfree(symbols[i]);
	}
	bfree(symbols);
}

enum char_class { CLS_LETTER, CLS_DIGIT, CLS_SPACE, CLS_NEWLINE, CLS_PUNCT };

static enum char_class classify(uint32_t cp)
{
	if (cp == '\n' || cp == '\r')
		return CLS_NEWLINE;
	if (cp == ' ' || cp == '\t' || cp == '\v' || cp == '\f')
		return CLS_SPACE;
	if (cp >= '0' && cp <= '9')
		return CLS_DIGIT;
	if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z'))
		return CLS_LETTER;
	if (cp < 128)
		return CLS_PUNCT;
	/* Approximate Unicode letters: exclude punctuation/symbol blocks.
	 * Exact for ASCII shader prompts; non-ASCII text still round-trips
	 * through byte-level symbols, chunk boundaries may differ. */
	if ((cp >= 0x2000 && cp <= 0x2BFF) || (cp >= 0x3000 && cp <= 0x303F) ||
	    (cp >= 0xFE00 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF65))
		return CLS_PUNCT;
	return CLS_LETTER;
}

typedef struct {
	uint32_t cp;
	size_t off;
	size_t len;
	enum char_class cls;
} char_info_t;

/* Split a span with the Qwen/GPT-4 pre-tokenizer pattern, approximated
 * without a Unicode regex engine:
 *   contractions | [^\r\n\w]?\w+ letters | single digit |
 *   space?punct+newlines* | whitespace through last newline |
 *   whitespace leaving one space to attach to the next chunk. */
static void encode_span(llm_tokenizer_t *t, const char *text, size_t len,
			emit_ctx_t *ctx)
{
	if (!t->merge_count) {
		encode_greedy(t, text, len, ctx);
		return;
	}
	char_info_t *chars = bmalloc((len + 1) * sizeof(char_info_t));
	size_t n = 0;
	for (size_t pos = 0; pos < len;) {
		uint32_t cp;
		size_t clen = utf8_decode(text + pos, len - pos, &cp);
		chars[n].cp = cp;
		chars[n].off = pos;
		chars[n].len = clen;
		chars[n].cls = classify(cp);
		n++;
		pos += clen;
	}

	size_t i = 0;
	while (i < n) {
		size_t end;
		/* Contractions: 's 't 're 've 'm 'll 'd */
		if (chars[i].cp == '\'' && i + 1 < n && chars[i + 1].cls == CLS_LETTER) {
			char a = (char)tolower((int)chars[i + 1].cp);
			char b = i + 2 < n ? (char)tolower((int)chars[i + 2].cp) : '\0';
			if ((a == 'r' && b == 'e') || (a == 'v' && b == 'e') ||
			    (a == 'l' && b == 'l'))
				end = i + 3;
			else if (a == 's' || a == 't' || a == 'm' || a == 'd')
				end = i + 2;
			else
				end = 0;
			if (end) {
				goto chunk;
			}
		}
		if (chars[i].cls == CLS_LETTER) {
			end = i + 1;
			while (end < n && chars[end].cls == CLS_LETTER)
				end++;
		} else if (chars[i].cls != CLS_DIGIT && chars[i].cls != CLS_NEWLINE &&
			   i + 1 < n && chars[i + 1].cls == CLS_LETTER) {
			/* Optional prefix (space/punct) attached to letters. */
			end = i + 2;
			while (end < n && chars[end].cls == CLS_LETTER)
				end++;
		} else if (chars[i].cls == CLS_DIGIT) {
			end = i + 1;
		} else if (chars[i].cls == CLS_PUNCT ||
			   (chars[i].cp == ' ' && i + 1 < n &&
			    chars[i + 1].cls == CLS_PUNCT)) {
			end = i;
			if (chars[end].cp == ' ')
				end++;
			while (end < n && chars[end].cls == CLS_PUNCT)
				end++;
			while (end < n && chars[end].cls == CLS_NEWLINE)
				end++;
		} else {
			/* Whitespace run. */
			size_t run_end = i;
			size_t last_newline = 0;
			while (run_end < n &&
			       (chars[run_end].cls == CLS_SPACE ||
				chars[run_end].cls == CLS_NEWLINE)) {
				if (chars[run_end].cls == CLS_NEWLINE)
					last_newline = run_end + 1;
				run_end++;
			}
			if (last_newline)
				end = last_newline;
			else if (run_end == n || run_end - i == 1)
				end = run_end;
			else
				end = run_end - 1; /* leave one space for next chunk */
		}
	chunk:;
		size_t start_off = chars[i].off;
		size_t end_off = end < n ? chars[end].off : len;
		encode_chunk_bpe(t, text + start_off, end_off - start_off, ctx);
		i = end;
	}
	bfree(chars);
}

size_t llm_tokenize(llm_tokenizer_t *t, const char *text, int32_t *output,
		    size_t max_tokens)
{
	if (!t || !text)
		return 0;
	/* Qwen2.5 has no BOS; added markers in the text carry structure. */
	emit_ctx_t ctx = {output, max_tokens, 0};
	size_t len = strlen(text);
	size_t pos = 0;
	while (pos < len) {
		size_t best = 0;
		int32_t best_id = -1;
		for (size_t a = 0; a < t->added_count; ++a) {
			size_t alen = strlen(t->added[a]);
			if (alen > best && pos + alen <= len &&
			    memcmp(text + pos, t->added[a], alen) == 0) {
				best = alen;
				best_id = t->added_ids[a];
			}
		}
		if (best) {
			emit(&ctx, best_id);
			pos += best;
			continue;
		}
		size_t next = pos + 1;
		while (next < len) {
			bool boundary = false;
			for (size_t a = 0; a < t->added_count; ++a) {
				size_t alen = strlen(t->added[a]);
				if (next + alen <= len &&
				    memcmp(text + next, t->added[a], alen) == 0) {
					boundary = true;
					break;
				}
			}
			if (boundary)
				break;
			next++;
		}
		encode_span(t, text + pos, next - pos, &ctx);
		pos = next;
	}
	return ctx.count;
}

size_t llm_decode(llm_tokenizer_t *t, const int32_t *tokens, size_t num_tokens,
		  char *output, size_t max_len)
{
	if (!t || !tokens || !output || max_len == 0)
		return 0;
	size_t written = 0;
	output[0] = '\0';

	for (size_t i = 0; i < num_tokens; i++) {
		int32_t id = tokens[i];
		if (id < 0 || id >= t->vocab_size || t->is_added[id])
			continue; /* special markers never leak into output */
		const char *str = t->reverse_map[id];
		if (!str)
			continue;
		size_t len = strlen(str);
		for (size_t pos = 0; pos < len;) {
			uint32_t cp;
			size_t clen = utf8_decode(str + pos, len - pos, &cp);
			int byte = codepoint_to_byte(cp);
			if (cp == 0x2581) /* SentencePiece ▁ */
				byte = ' ';
			if (byte >= 0) {
				if (written + 1 < max_len)
					output[written++] = (char)byte;
			} else {
				for (size_t k = 0; k < clen && written + 1 < max_len; ++k)
					output[written++] = str[pos + k];
			}
			pos += clen;
		}
	}
	output[written] = '\0';
	return written;
}
