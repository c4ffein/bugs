#include <dlfcn.h>
#include <stdio.h>
int main(int c,char**v){void*h=dlopen(v[1],RTLD_NOW|RTLD_LOCAL);printf("%s\n",h?"dlopen OK":dlerror());return 0;}
