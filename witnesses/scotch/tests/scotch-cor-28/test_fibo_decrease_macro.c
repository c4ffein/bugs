/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that fiboHeapDecreaseMacro (), the macro form of
**  fiboHeapDecrease (), works on the heap and on the node that it is
**  given, in a routine that handles two heaps.
**
**  The two variables of the second heap are named treeptr and nodeptr,
**  as the parameters of fiboHeapDecrease () are in fibo.c: a macro
**  whose body reads variables of these names in place of its own
**  parameters compiles there, and here, and works on the wrong heap.
**
**  Usage: test_fibo_decrease_macro
*/

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/fibo.h"

#define CELLNBR                     8             /* A power of two: one tree after consolidation */

/* The heap cell structure. */

typedef struct TestCell_ {
  FiboNode                  nodedat;              /* TRICK: FIRST */
  INT                       keyval;
} TestCell;

/***************************/
/*                         */
/* The comparison routine. */
/*                         */
/***************************/

static
int
testCellCmpFunc (
const FiboNode *            nod0ptr,
const FiboNode *            nod1ptr)
{
  if (((TestCell *) nod0ptr)->keyval < ((TestCell *) nod1ptr)->keyval)
    return (-1);
  return (1);
}

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  FiboHeap            heapdat;                    /* The heap that is worked on        */
  FiboHeap            othrdat;                    /* The other heap                    */
  TestCell            celltab[CELLNBR];           /* The cells of the first heap       */
  TestCell            othrcel;                    /* The only cell of the other heap   */
  FiboHeap *          heapptr;
  FiboNode *          cellptr;
  FiboHeap *          treeptr;                    /* The other heap                    */
  FiboNode *          nodeptr;                    /* Its cell                          */
  FiboNode *          miniptr;
  INT                 prevval;
  int                 cellnum;

  errorProg (argv[0]);

  if ((fiboHeapInit (&heapdat, testCellCmpFunc) != 0) ||
      (fiboHeapInit (&othrdat, testCellCmpFunc) != 0)) {
    errorPrint ("main: cannot initialize Fibonacci heaps");
    exit       (EXIT_FAILURE);
  }
  heapptr = &heapdat;
  treeptr = &othrdat;

  for (cellnum = 0; cellnum < CELLNBR; cellnum ++) { /* Keys 10, 20, ..., 80 */
    celltab[cellnum].keyval = (INT) (10 * (cellnum + 1));
    fiboHeapAdd (heapptr, &celltab[cellnum].nodedat);
  }
  othrcel.keyval = 1000;                          /* Larger than every key of the first heap */
  nodeptr = &othrcel.nodedat;
  fiboHeapAdd (treeptr, nodeptr);

  miniptr = fiboHeapMin (heapptr);                /* Consolidation links the cells into trees */
  if (miniptr != &celltab[0].nodedat) {
    errorPrint ("main: the minimum is not the cell of key 10");
    exit       (EXIT_FAILURE);
  }

  for (cellnum = CELLNBR - 1; cellnum > 0; cellnum --) { /* A cell that has a father */
    if (celltab[cellnum].nodedat.pareptr != NULL)
      break;
  }
  if (cellnum <= 0) {
    errorPrint ("main: no cell has a father after consolidation");
    exit       (EXIT_FAILURE);
  }
  cellptr = &celltab[cellnum].nodedat;

  celltab[cellnum].keyval = 5;                    /* It becomes the smallest of all */
  fiboHeapDecreaseMacro (heapptr, cellptr);

  miniptr = fiboHeapMin (heapptr);
  if (miniptr != cellptr) {
    errorPrint ("main: after fiboHeapDecreaseMacro () on the cell of key 5, the minimum of its heap is the cell of key %ld",
                (long) ((TestCell *) miniptr)->keyval);
    exit       (EXIT_FAILURE);
  }

  if ((fiboHeapMin (treeptr) != nodeptr) ||       /* The other heap still holds its cell, and only it */
      (nodeptr->pareptr != NULL)             ||
      (nodeptr->chldptr != NULL)             ||
      (nodeptr->linkdat.nextptr != &treeptr->rootdat) ||
      (nodeptr->linkdat.prevptr != &treeptr->rootdat)) {
    errorPrint ("main: fiboHeapDecreaseMacro () on a cell of the first heap changed the other heap");
    exit       (EXIT_FAILURE);
  }

  prevval = -1;
  for (cellnum = 0; cellnum < CELLNBR; cellnum ++) { /* Drain the first heap: all cells, in sorted order */
    miniptr = fiboHeapMin (heapptr);
    if (miniptr == NULL) {
      errorPrint ("main: the heap is empty after %d cells out of %d", cellnum, CELLNBR);
      exit       (EXIT_FAILURE);
    }
    if (((TestCell *) miniptr)->keyval < prevval) {
      errorPrint ("main: cells not in sorted order");
      exit       (EXIT_FAILURE);
    }
    prevval = ((TestCell *) miniptr)->keyval;
    fiboHeapDel (heapptr, miniptr);
  }
  if (fiboHeapMin (heapptr) != NULL) {
    errorPrint ("main: the heap is not empty after its %d cells", CELLNBR);
    exit       (EXIT_FAILURE);
  }

  fiboHeapExit (&heapdat);
  fiboHeapExit (&othrdat);

  exit (EXIT_SUCCESS);
}
