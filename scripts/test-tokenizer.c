#include <stdio.h>
#include <string.h>
#include <obs.h>
#include <util/bmem.h>
#include "llm/tokenizer.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"TOKENIZER FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static int write_json(const char *path,const char *json){
    FILE *f=fopen(path,"wb");
    if(!f)return 0;
    int ok=fputs(json,f)>=0;
    return fclose(f)==0&&ok;
}
int main(int argc,char **argv){
    CHECK(argc==2);
    CHECK(obs_startup("en-US",NULL,NULL));
    const char *path=argv[1];
    long baseline=bnum_allocs();
    const char *bad[]={""," \n\t","{","{\"model\":{\"vocab\":{}}}","{\"model\":{\"vocab\":[[\"a\",0]]}}","{\"model\":{\"vocab\":{\"a\":1.5}}}","{\"model\":{\"vocab\":{\"a\":-1}}}","{\"model\":{\"vocab\":{\"a\":262144}}}"};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){
        CHECK(write_json(path,bad[i]));
        llm_tokenizer_t *t=llm_tokenizer_create(path);
        CHECK(!t);
        CHECK(bnum_allocs()==baseline);
    }
    const char *more_bad[]={"{\"model\":{\"vocab\":{\"a\":17,\"b\":17}}}","{\"model\":{\"vocab\":{\"a\":17,\"a\":18}}}","{\"unrelated\":{\"vocab\":{\"a\":1}}}"};
    for(size_t i=0;i<sizeof(more_bad)/sizeof(*more_bad);++i){
        CHECK(write_json(path,more_bad[i]));
        CHECK(!llm_tokenizer_create(path));
        CHECK(bnum_allocs()==baseline);
    }
    CHECK(write_json(path,"{\"model\":{\"vocab\":{\"vec3\":17,\"a\":18,\"+\":19},\"other\":123},\"outside\":42}"));
    llm_tokenizer_t *t=llm_tokenizer_create(path);
    CHECK(t);
    int32_t ids[16]={0};
    char decoded[64];
    CHECK(llm_tokenize(t,"vec3+a",ids,16)==4);
    CHECK(ids[0]==2&&ids[1]==17&&ids[2]==19&&ids[3]==18);
    CHECK(llm_decode(t,ids+1,3,decoded,sizeof(decoded))==6&&!strcmp(decoded,"vec3+a"));
    const int32_t unrelated[]={42,123};
    CHECK(llm_decode(t,unrelated,2,decoded,sizeof(decoded))==0);
    llm_tokenizer_destroy(t);
    CHECK(bnum_allocs()==baseline);
    obs_shutdown();
    puts("TOKENIZER_REGRESSION_PASS");
    return 0;
}
