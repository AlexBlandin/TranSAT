/* COPYRIGHT Alex Blandin (c) 2020 */
/* See LICENSE */

#include "transat.h" /* transat header (types & related funcs, etc, not main logic) */

/* pick a heuristic */
#if not defined(FIRSTROW) and not defined(SQUAREENUM) and not defined(TAW)
#define TAW
#endif

/* pick a space any (open) space */
static inline Slot heuristic() {
  Slot s = {0, 0, 0, 0};
#if defined(FIRSTROW) or defined(SQUAREENUM)
  /* from 0,0 indices */
  for (; bd.i < N * N; bd.i++)
    if (lut_open(bd.i))
      return lut[bd.i];
#elif defined(TAW)
  float top_prod = 0, top_sum = 0;
  for (u8 row = 0; row < N; row++) {
    if (space_left(bd.rows[row])) {
        for (u8 col = 0; col < N; col++) {
          if (open(row, col)) {
            Slot v = slot(row,col);
            WeightPair h = taw_weights(v);
            float prod = h.first * h.second;
            if (prod >= top_prod) {
              float sum = h.first + h.second;
              if (sum > top_sum) {
                top_prod = prod;
                top_sum = sum;
                s = v;
              }
            }
          }
        }
      }
  }
#else
#error "You need to choose a heuristic"
#endif
  return s;
}

/* is this board solved / trivial to solve now? */
static inline bool satisfied() {
  if (bd.queens_left == 1) {
    /* if there's any open they are all legal */
    nq += bd.open;
    return true;
  }
  return false;
}

/* is this board valid / usable for further queen placement? */
static inline bool falsified() { return bd.falsified or bd.open == 0 or bd.queens_left == 0; }

/* for the current slot, AMO propagate */
static inline void prop_amo(Slot s) {
  /* AMO propagate over row and update ranks */
  for (u8 col = 0; space_left(bd.rows[s.row]) and col < N; col++) {
    if (open(s.row, col)) {
      set(s.row, col);
      bd.open--;
      derank(s.row, col);
    }
  }
  /* AMO propagate over column and update ranks */
  for (u8 row = 0; space_left(bd.cols[s.col]) and row < N; row++) {
    if (open(row, s.col)) {
      set(row, s.col);
      bd.open--;
      derank(row, s.col);
    }
  }

  /* AMO propagate outwards over diagonals and update ranks */
  for (u8 i = 1; (rk.dias[s.dia] or rk.adia[s.adg]) and i < N; i++) {
    u8 up = s.col - i;
    u8 down = s.col + i;
    u8 left = s.row - i;
    u8 right = s.row + i;

    /* we're using underflow to our advantage */
    if (left < N and up < N and open(left, up)) {
      set(left, up); /* rk.dias[diagonal(left, up)].open */
      bd.open--;
      derank(left, up);
    }
    if (left < N and down < N and open(left, down)) {
      set(left, down); /* rk.adia[antidiagonal(left, down)].open */
      bd.open--;
      derank(left, down);
    }
    if (right < N and up < N and open(right, up)) {
      set(right, up); /* rk.adia[antidiagonal(right, up)].open */
      bd.open--;
      derank(right, up);
    }
    if (right < N and down < N and open(right, down)) {
      set(right, down); /* rk.dias[diagonal(right, down)].open */
      bd.open--;
      derank(right, down);
    }
  }
}

/* for the current board, ALO propagate */
static inline void prop_alo() {
  Slot queue[2 * N];    /* each row and each column can force one move */
  s8 have_placed = -1;  /* index of the last forced move in the queue or -1 (empty queue) */
  u8 rows_left = 0, cols_left = 0; /* how many rows/cols still have an open space */

  /* ALO propagate over rows/cols */
  for (u8 rowcol = 0; not falsified() and rowcol < N; rowcol++) {
    if (space_left(bd.rows[rowcol])) {
      rows_left++;
      if (n_open(bd.rows[rowcol]) == 1) {
        queue[++have_placed] = slot(rowcol, forced(bd.rows[rowcol]));
      }
    }
    if (space_left(bd.cols[rowcol])) {
      cols_left++;
      if (n_open(bd.cols[rowcol]) == 1) {
        u8 row = forced(bd.cols[rowcol]);
        if (n_open(bd.rows[row]) != 1) { /* otherwise the row forces the same space, so it is queued there */
          queue[++have_placed] = slot(row, rowcol);
        }
      }
    }
  }

  if (rows_left < bd.queens_left or cols_left < bd.queens_left) {
    bd.falsified = true; /* a row or column has neither a Queen nor an open space */
  }

  if (not falsified()) {
    for (; have_placed > -1; have_placed--) {
      if (open_sl(queue[have_placed])) {
        occupy(queue[have_placed]);
        bd.queens_left--;
        prop_amo(queue[have_placed]);
      } else {
        bd.falsified = true; /* the space has been closed since, meaning there is a Queen that can capture this */
      }
    }
  }

  if (bd.queens_left == 0 and not bd.falsified) nq++;
}

/* for the current board, ALO propagate until falsified or it stops propagating */
static inline void prop_alo_closure() {
  u32 prev_open; /* we can tell if propagation has occured as the number of open slots will have decreased */
  do {
    prev_open = bd.open;
    prop_alo();
  } while (not falsified() and bd.open != prev_open);
}

/* for the current slot, AMO propagate then ALO propagate */
static inline void prop_closure() {
  prop_amo(sl);
  prop_alo_closure();
}

/* the TranSAT N-Queens solver */
static inline void transat() {
  while (board > -1) { /* starts at 0 */

    if (falsified() or satisfied()) {
      board--;
    } else {
      /* select branching variable (the slot/space we're focusing on) */
      sl = heuristic(); /* always chooses an open slot, so no need to worry about that */

      /* forbid a space */
      occupy(sl);
      stack[board + 1] = bd; /* clone the board before propagating, as these forced moves only follow without a queen here */
      prop_alo_closure();

      /* place a queen on the new board */
      board++; /* move along the stack */
      bd.queens_left--;

      prop_closure();
    }
  }
}

int main() {
  init();
  for (u16 i = 0; i < N * N; i++) {
#if defined(FIRSTROW) or defined(TAW)
    lut[i] = slot(i / N, i % N);
#elif defined(SQUAREENUM)
    u16 r = (u16)ceil(sqrt(i + 1));
    u16 d = r * r - i - 1;
    lut[i] = (d < r) ? slot(d, r - 1) : slot(r - 1, 2 * r - d - 2);
#endif
  }
  if (N <= 1) {
    nq = 1;
  } else {
    transat();
  }

  if (nq == solutions[N]) /* addressed by N as N=0 is included */
    printf(N > 9 ? "%d | " : " %d | ", N);
  else
    printf("Q(%d) gave %lu, should be %lu\n", N, nq, solutions[N]);
  return nq != solutions[N];
}
