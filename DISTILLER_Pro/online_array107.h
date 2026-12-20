#pragma once
#include <stddef.h>
#include <stdint.h>
#include <memory>
#include <new>
#include <cstring>
// Streaming top-level JSON array of objects. One bounded release at a time.
class OnlineArray107 {
  enum State {Start,First,Next,Object,Separator,Done,Bad};
  State state=Start; unsigned depth=0; bool quoted=false,escaped=false,body=false,dropBody=false,notesCut=false; size_t bodyStart=0; unsigned unicodeLeft=0;
  size_t bodyLimit=8192;
  const char* err="неверная структура JSON"; size_t used=0,cap=0; std::unique_ptr<char[]> buf;
  static bool ws(char c){return c==' '||c=='\n'||c=='\r'||c=='\t';}
  bool isBodyKey()const{if(depth!=1)return false;size_t i=used;while(i&&ws(buf[i-1]))--i;if(!i||buf[--i]!=':')return false;while(i&&ws(buf[i-1]))--i;return i>=6&&!memcmp(buf.get()+i-6,"\"body\"",6);}
  bool append(char c){if(used>=32768){err="релиз JSON больше 32 КБ";return false;}if(used+1>=cap){size_t next=cap?cap*2:1024;if(next>32769)next=32769;std::unique_ptr<char[]> p(new(std::nothrow) char[next]);if(!p){err="недостаточно RAM для JSON релиза";return false;}if(used)memcpy(p.get(),buf.get(),used);buf.swap(p);cap=next;}buf[used++]=c;return true;}
public:
  explicit OnlineArray107(size_t descriptionLimit=8192):bodyLimit(descriptionLimit){}
  // -1 malformed/oversize/allocation, 0 continuing, 1 complete object.
  int push(char c){
    if(state==Bad)return -1;
    if(state!=Object){if(ws(c))return 0;
      if(state==Start&&c=='['){state=First;return 0;}
      if((state==First||state==Separator)&&c==']'){state=Done;return 0;}
      if(state==Separator&&c==','){state=Next;return 0;}
      if((state==First||state==Next)&&c=='{'){state=Object;depth=1;used=0;quoted=escaped=body=dropBody=notesCut=false;unicodeLeft=0;if(append(c))return 0;}
      state=Bad;return -1;
    }
    if(c==0){state=Bad;return -1;}
    if(quoted){
      // A large release description must not block access to the BIN metadata.
      // Drop the entire description, not part of a UTF-8/JSON escape sequence.
      const bool closing=!escaped&&!unicodeLeft&&c=='"';
      if(body&&!dropBody&&!closing&&used-bodyStart>=bodyLimit){used=bodyStart;dropBody=notesCut=true;}
      if((!dropBody||closing)&&!append(c)){state=Bad;return -1;}
      if(unicodeLeft){if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F'))){state=Bad;return -1;}--unicodeLeft;}
      else if(escaped){escaped=false;if(c=='u')unicodeLeft=4;else if(c!='"'&&c!='\\'&&c!='/'&&c!='b'&&c!='f'&&c!='n'&&c!='r'&&c!='t'){state=Bad;return -1;}}
      else if(c=='\\')escaped=true;
      else if(closing){quoted=body=dropBody=false;}
      else if((unsigned char)c<32){state=Bad;return -1;}
      return 0;
    }
    if(c=='"'){body=isBodyKey();quoted=true;}
    if(!append(c)){state=Bad;return -1;}
    if(quoted){bodyStart=used;return 0;}
    if(c=='{'||c=='['){if(++depth>128){state=Bad;return -1;}}
    else if(c=='}'||c==']'){if(!--depth){if(c!='}'){state=Bad;return -1;}buf[used]=0;state=Separator;return 1;}}
    return 0;
  }
  bool notesTruncated()const{return notesCut;}
  const char* error()const{return err;}
  const char* object()const{return buf.get();}
  bool done()const{return state==Done;}
};
