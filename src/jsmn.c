/* Minimal JSMN implementation (public domain / MIT style).
 * Complete-document parsing; both passes share the same grammar. */
#include "jsmn.h"
#include <limits.h>
#include <stdbool.h>
#include <string.h>

#define JSMN_MAX_DEPTH 128

struct parse_context {
    jsmn_parser *parser;
    const char *json;
    size_t len;
    jsmntok_t *tokens;
    unsigned capacity;
};

static void skip_space(struct parse_context *c)
{
    while (c->parser->pos < c->len &&
           strchr(" \t\r\n", c->json[c->parser->pos]) &&
           c->json[c->parser->pos] != '\0')
        ++c->parser->pos;
}

static bool consume(struct parse_context *c, char ch)
{
    if (c->parser->pos >= c->len || c->json[c->parser->pos] != ch)
        return false;
    ++c->parser->pos;
    return true;
}

static int token_begin(struct parse_context *c, jsmntype_t type, int start, int parent)
{
    unsigned i = c->parser->toknext;
    if (i >= INT_MAX || (c->tokens && i >= c->capacity))
        return -1;
    ++c->parser->toknext;
    if (c->tokens) {
        c->tokens[i] = (jsmntok_t){.type = type, .start = start, .end = -1, .size = 0};
#ifdef JSMN_PARENT_LINKS
        c->tokens[i].parent = parent;
#endif
        if (parent >= 0)
            ++c->tokens[parent].size;
    }
    return (int)i;
}

static void token_end(struct parse_context *c, int index, int end)
{
    if (c->tokens)
        c->tokens[index].end = end;
}

static bool hex_digit(char ch)
{
    return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

static bool parse_string(struct parse_context *c, int parent)
{
    if (!consume(c, '"'))
        return false;
    int index = token_begin(c, JSMN_STRING, (int)c->parser->pos, parent);
    if (index < 0)
        return false;
    while (c->parser->pos < c->len) {
        unsigned char ch = (unsigned char)c->json[c->parser->pos++];
        if (ch == '"') {
            token_end(c, index, (int)c->parser->pos - 1);
            return true;
        }
        if (ch < 0x20)
            return false;
        if (ch == '\\') {
            if (c->parser->pos >= c->len)
                return false;
            char escape = c->json[c->parser->pos++];
            if (escape == 'u') {
                for (int i = 0; i < 4; ++i) {
                    if (c->parser->pos >= c->len || !hex_digit(c->json[c->parser->pos++]))
                        return false;
                }
            } else if (!escape || !strchr("\"\\/bfnrt", escape))
                return false;
        }
    }
    return false;
}

static bool digit_at(struct parse_context *c)
{
    return c->parser->pos < c->len && c->json[c->parser->pos] >= '0' &&
           c->json[c->parser->pos] <= '9';
}

static bool parse_number(struct parse_context *c)
{
    consume(c, '-');
    if (!consume(c, '0')) {
        if (!digit_at(c))
            return false;
        while (digit_at(c))
            ++c->parser->pos;
    }
    if (consume(c, '.')) {
        if (!digit_at(c))
            return false;
        while (digit_at(c))
            ++c->parser->pos;
    }
    if (consume(c, 'e') || consume(c, 'E')) {
        if (!consume(c, '+'))
            consume(c, '-');
        if (!digit_at(c))
            return false;
        while (digit_at(c))
            ++c->parser->pos;
    }
    return true;
}

static bool parse_value(struct parse_context *c, int parent, unsigned depth)
{
    if (depth >= JSMN_MAX_DEPTH)
        return false;
    skip_space(c);
    if (c->parser->pos >= c->len)
        return false;
    int start = (int)c->parser->pos;
    char ch = c->json[start];
    if (ch == '"')
        return parse_string(c, parent);
    if (ch == '{' || ch == '[') {
        bool object = ch == '{';
        char close = object ? '}' : ']';
        ++c->parser->pos;
        int index = token_begin(c, object ? JSMN_OBJECT : JSMN_ARRAY, start, parent);
        if (index < 0)
            return false;
        skip_space(c);
        if (!consume(c, close)) {
            for (;;) {
                if (object) {
                    if (!parse_string(c, index))
                        return false;
                    skip_space(c);
                    if (!consume(c, ':'))
                        return false;
                }
                if (!parse_value(c, index, depth + 1))
                    return false;
                skip_space(c);
                if (consume(c, close))
                    break;
                if (!consume(c, ','))
                    return false;
                skip_space(c);
            }
        }
        token_end(c, index, (int)c->parser->pos);
        return true;
    }
    const char *literal = ch == 't' ? "true" : ch == 'f' ? "false" : ch == 'n' ? "null" : NULL;
    if (literal) {
        size_t length = strlen(literal);
        if (length > c->len - c->parser->pos || memcmp(c->json + c->parser->pos, literal, length))
            return false;
        c->parser->pos += (unsigned)length;
    } else if (!parse_number(c))
        return false;
    int index = token_begin(c, JSMN_PRIMITIVE, start, parent);
    if (index < 0)
        return false;
    token_end(c, index, (int)c->parser->pos);
    return true;
}

void jsmn_init(jsmn_parser *parser)
{
    parser->pos = 0;
    parser->toknext = 0;
    parser->toksuper = -1;
}

int jsmn_parse(jsmn_parser *parser, const char *js, size_t len, jsmntok_t *tokens, unsigned int num_tokens)
{
    if (!parser || !js || len > INT_MAX || parser->pos || parser->toknext)
        return -1;
    struct parse_context c = {parser, js, len, tokens, num_tokens};
    skip_space(&c);
    if (parser->pos == len)
        return 0;
    if (!parse_value(&c, -1, 0))
        return -1;
    skip_space(&c);
    return parser->pos == len ? (int)parser->toknext : -1;
}
