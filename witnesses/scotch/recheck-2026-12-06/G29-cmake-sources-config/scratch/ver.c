#include <mpi.h>
#include <stdio.h>
int main(){char s[MPI_MAX_LIBRARY_VERSION_STRING];int l;MPI_Get_library_version(s,&l);printf("[%s]\n",s);return 0;}
