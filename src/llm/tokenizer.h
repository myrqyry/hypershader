#ifndef LLM_TOKENIZER_H
#define LLM_TOKENIZER_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct llm_tokenizer llm_tokenizer_t;

/* Create tokenizer from tokenizer.json file */
llm_tokenizer_t* llm_tokenizer_create(const char* json_path);

/* Destroy tokenizer */
void llm_tokenizer_destroy(llm_tokenizer_t* tokenizer);

/* Tokenize text into token IDs: added/special markers matched literally,
   the rest byte-level BPE (Qwen2.5 Ġ/Ċ spelling) when merges are present.
   No BOS is prepended. Returns the full token count; writes at most
   max_tokens IDs, so a return value above max_tokens means the prompt
   does not fit and must not be silently truncated. */
size_t llm_tokenize(llm_tokenizer_t* tokenizer, const char* text, int32_t* output, size_t max_tokens);

/* Decode token IDs back to text; byte-level Ġ/Ċ become space/newline and
   added/special markers are omitted. */
size_t llm_decode(llm_tokenizer_t* tokenizer, const int32_t* tokens, size_t num_tokens, char* output, size_t max_len);

#ifdef __cplusplus
}
#endif

#endif // LLM_TOKENIZER_H
