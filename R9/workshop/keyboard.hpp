#pragma once
// The same volatile credential frame as the USB helper. No echo over USB.
namespace localentry {
enum Choice {None,Log,Update};
struct Entry {
    Choice choice=None;
    unsigned page=0,name=0,n=0;
    char buf[96]{};
    static char key(unsigned page,unsigned k){
        constexpr const char* pages[]={"1234567890qwertyuiopasdfghjkl;zxcvbnm,./",
            "1234567890QWERTYUIOPASDFGHJKL:ZXCVBNM-_!",
            "!\"#$%&'()*+,-./:;<=>?@[\\]^_\x60{|}~"};
        return page<3 && k<strlen(pages[page])?pages[page][k]:0;
    }
    void clear(){
        volatile char* p=buf;
        for(unsigned i=0;i<sizeof buf;++i)p[i]=0;
        n=name=page=0;choice=None;
    }
    unsigned length() const{return n-name;}
    void add(char c){if(c && length()<(name?63u:32u))buf[n++]=c;}
    // Bottom row: case, symbols, space, delete, next.
    bool press(int x,int y){
        if(x<0||y<0||x>=320||y>=240)return false;
        if(!choice){
            if(y>=150 && y<195)choice=x<160?Log:Update;
            return false;
        }
        if(y>=40 && y<200)add(key(page,(y-40)/40*10+x/32));
        if(y>=200)switch(x/64){
            case 0:page=page==1?0:1;break;
            case 1:page=page==2?0:2;break;
            case 2:add(' ');break;
            case 3:if(length())buf[--n]=0;else if(name)name=0;break;
            case 4:if(!name && n){name=n;page=0;}else if(name && length()>=8)return true;break;
        }
        return false;
    }
};
}
