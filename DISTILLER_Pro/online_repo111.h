#pragma once
#include <cstring>
#include <cstdio>
#include <strings.h>
static constexpr char onlineDefaultRepo[]="kevinglasser911-tech/DISTILLER-PRO";
static constexpr size_t onlineRepoCapacity=141; // owner 39 + slash + repo 100 + NUL
static bool onlineRepoChar(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');}
static bool onlineNormalizeRepo(const char* raw,char* out,size_t cap){
  if(!raw||!out)return false;
  if(!strncasecmp(raw,"https://github.com/",19))raw+=19;
  else if(!strncasecmp(raw,"github.com/",11))raw+=11;
  size_t len=strlen(raw);while(len&&raw[len-1]=='/')--len;
  if(len>=cap||len>=onlineRepoCapacity)return false;
  const char* slash=(const char*)memchr(raw,'/',len);if(!slash)return false;
  size_t owner=slash-raw,repo=len-owner-1;
  if(!owner||owner>39||!repo||repo>100||!onlineRepoChar(raw[0])||!onlineRepoChar(raw[owner-1]))return false;
  for(size_t i=0;i<owner;i++)if(!onlineRepoChar(raw[i])&&raw[i]!='-')return false;
  for(size_t i=owner+1;i<len;i++)if(!onlineRepoChar(raw[i])&&raw[i]!='-'&&raw[i]!='_'&&raw[i]!='.')return false;
  if((repo==1&&slash[1]=='.')||(repo==2&&slash[1]=='.'&&slash[2]=='.'))return false;
  memcpy(out,raw,len);out[len]=0;return true;
}
