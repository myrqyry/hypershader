#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "jsmn.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"JSON FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static int parse(const char *json, jsmntok_t *tokens, unsigned cap)
{
    jsmn_parser p;
    jsmn_init(&p);
    return jsmn_parse(&p,json,strlen(json),tokens,cap);
}
static int slice(const char *json, jsmntok_t t, jsmntype_t type, const char *value)
{
    return t.type==type && t.start>=0 && t.end>=t.start &&
           (size_t)(t.end-t.start)==strlen(value) &&
           memcmp(json+t.start,value,strlen(value))==0;
}
int main(void)
{
    jsmntok_t t[32];
    const char *json="{\"inputs\":[{\"name\":\"hs_input0\",\"src\":\"a.png\"}],\"enabled\":true}";
    memset(t,0xa5,sizeof(t));
    CHECK(parse(json,t,32)==10);
    CHECK(parse(json,NULL,0)==10);
    CHECK(slice(json,t[0],JSMN_OBJECT,json));
    CHECK(slice(json,t[1],JSMN_STRING,"inputs"));
    CHECK(slice(json,t[4],JSMN_STRING,"name"));
    CHECK(slice(json,t[5],JSMN_STRING,"hs_input0"));
    CHECK(slice(json,t[7],JSMN_STRING,"a.png"));
    CHECK(slice(json,t[9],JSMN_PRIMITIVE,"true"));
    const char *two="{\"a\": 1, \"b\": -2.5e+3}";
    memset(t,0xa5,sizeof(t));
    CHECK(parse(two,t,5)==5 && parse(two,NULL,0)==5);
    CHECK(slice(two,t[2],JSMN_PRIMITIVE,"1") && slice(two,t[4],JSMN_PRIMITIVE,"-2.5e+3"));
    CHECK(parse(two,t,4)<0);
    CHECK(parse("[]",t,1)==1 && parse("{}",NULL,0)==1);
    CHECK(parse(" \t",NULL,0)==0);
    const char *escaped="{\"a\":\"\\\"\\\\\\u1234\"}";
    CHECK(parse(escaped,t,32)==3 && parse(escaped,NULL,0)==3);
    CHECK(t[0].size==2 && t[1].size==0 && t[2].size==0);
#ifdef JSMN_PARENT_LINKS
    CHECK(t[0].parent==-1&&t[1].parent==0&&t[2].parent==0);
#endif
    char deep[263];
    memset(deep,'[',131);memset(deep+131,']',131);deep[262]=0;
    CHECK(parse(deep,NULL,0)<0 && parse(deep,t,32)<0);

    const char *bad[]={"{","[}","{\"a\":[1}","[1,]","{\"a\" 1}","{\"a\":}","[1 2]","true false","[01]","[1e]","[nope]","\"bad\\q\"","\"bad\\u12\"","\"unterminated","\"raw\nnewline\""};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){
        CHECK(parse(bad[i],NULL,0)<0);
        CHECK(parse(bad[i],t,32)<0);
    }
    puts("JSMN_REGRESSION_PASS");
    return 0;
}
