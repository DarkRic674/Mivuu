// mkdir -p /tmp/aw/games && gcc -Isource tests/awtest.c source/awards.c -o /tmp/aw1 && /tmp/aw1
#include "../source/awards.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
static void put(const char *p, const char *s){FILE*f=fopen(p,"wb");assert(f);fputs(s,f);fclose(f);}
int main(void){
 const char *R="/tmp/aw/games"; AwardSet s;
 struct{uint64_t id,g;int n,p;}t[]={{0x33500,0x33500,97,690},{0x33400,0x33500,97,690},{0x33600,0x33500,97,690},{0x30800,0x30800,105,814},{0x30600,0x30800,105,814},{0x7AE00,0x7AE00,90,643},{0x137F00,0x7AE00,90,643}};
 for(int i=0;i<7;i++){assert(awardsLoad(R,0x0004000000000000ull|t[i].id,&s));printf("%llx %d %d fertig %d\n",(unsigned long long)s.game,s.count,s.points,s.done);
  assert(s.count==t[i].n&&s.points==t[i].p&&(s.game&0xffffffff)==t[i].g);int ic=0;uint16_t px[2304];for(int k=0;k<s.count;k++){ic+=awardsIcon(R,s.game,&s.list[k],px);assert(s.list[k].name[0]&&s.list[k].text[0]);}printf(" Bilder %d\n",ic);assert(ic==s.count);free(s.list);}
 assert(!awardsLoad(R,0x0004000000999900ull,&s));
 mkdir("/tmp/aw/games/0004000000000100",0777);
 put("/tmp/aw/games/0004000000000100/definitions.txt","\xEF\xBB\xBF# x\r\n@missable A NIX\r\nA 0x10 4 3 Er\xC3\xB6""ffnet | a | b | 25\r\nA 0x12 4 3 Anders | x | 5\r\nB 0x10 4 3\r\nC 0x10\r\nP @parts Teile | t | 3\r\n@part P X rc:1 e\r\n@part P Y rc:1 e\r\n@part P Y rc:2 e\r\nQ @parts Leer | t\r\nD rc:0=1 Nur Name");
 put("/tmp/aw/games/0004000000000100/progress.txt","A\r\nP/X\r\nWEG\r\n");
 assert(awardsLoad(R,0x0004000000000100ull,&s));
 for(int i=0;i<s.count;i++)printf("[%s] [%s] [%s] %d %d %d %d/%d\n",s.list[i].id,s.list[i].name,s.list[i].text,s.list[i].points,s.list[i].done,s.list[i].missable,s.list[i].partsDone,s.list[i].parts);
 assert(s.count==4&&s.done==1&&s.earned==25&&s.list[0].missable&&!strcmp(s.list[0].text,"a | b")&&s.list[1].points==10&&s.list[2].partsDone==1&&s.list[2].parts==2);free(s.list);
 put("/tmp/aw/games/0004000000000100/definitions.txt","");assert(!awardsLoad(R,0x0004000000000100ull,&s));
 puts("ok");return 0;}
