#!/bin/bash
# usage: run1.sh <tree-name>
INFRA=/home/dev/workspace/bugs/hunts/.cache/infra18
T=$INFRA/$1; K=$(dirname $0)/kit; O=$(dirname $0)/out-$1; mkdir -p $O
F="-g -fsanitize=address,undefined -I$T/include -L$T/lib -Wl,-rpath,$T/lib"
L="-lscotch -lscotcherr -lz -lm -lpthread"; PL="-lptscotch -lscotch -lptscotcherr -lz -lm -lpthread"
export ASAN_OPTIONS=detect_leaks=0
echo "### API-01 / API-13 fort.c"
gcc $F $K/API-01/fort.c -o $O/fort $L 2>&1 | tail -3; timeout 60 $O/fort 0; timeout 60 $O/fort 2
echo "### API-05 ind.c"
gcc $F $K/API-05/ind.c -o $O/ind $L 2>&1 | tail -3; timeout 60 $O/ind; echo "rc=$?"
echo "### API-09 stat_f"
nm -D $T/lib/libptscotch.so | grep -i 'scotchfdgraphstat'
mpif90 -ffree-line-length-none $F $K/API-09/stat_f.f90 -o $O/stat_f $PL 2>&1 | tail -3; timeout 60 mpirun --oversubscribe -np 2 $O/stat_f; echo "rc=$?"
echo "### API-11 dmv2"
mpicc $F $K/API-11/dmv2.c -o $O/dmv2 $PL 2>&1 | tail -3; timeout 60 mpirun --oversubscribe -np 2 $O/dmv2; echo "rc=$?"
echo "### API-24 missing_f"
mpif90 -ffree-line-length-none $F $K/API-24/missing_f.f90 -o $O/missing_f $PL 2>&1 | grep -c 'undefined reference'
mpif90 -ffree-line-length-none $F $K/API-24/missing_f.f90 -o $O/missing_f $PL 2>&1 | grep -o 'undefined reference to .*' | sort -u
echo "### PS2-G17-1 grid"
mpicc $F $K/PS2-G17-1/grid.c -o $O/grid $PL 2>&1 | tail -3; timeout 60 mpirun --oversubscribe -np 2 $O/grid 2>&1 | head -12; echo "rc=${PIPESTATUS[0]}"
echo "### PS3-G17-1"
gcc -c $F $K/PS3-G17-1/decl.c -o $O/decl.o 2>&1 | grep -E 'warning|error'
nm -D $T/lib/libscotch.so | grep -i -E 'graph(re)?mapview|partovlview'
gcc $F $K/PS3-G17-1/views.c -o $O/views $L 2>&1 | tail -3; timeout 60 $O/views; echo "rc=$?"
