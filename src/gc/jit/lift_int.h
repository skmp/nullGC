#pragma once
//integer lifters (owner : lift_int module) : the cpu_ops_int.cpp group (addi .. srawix , cmp* , rlw* ; tw/twi
//through interp) as hand lifters (design sec. 6.4) . lift_int_reg puts them in the lifter table ,
//the M ops they need are rows in ops_int.def w/ their evals in ops_int.cpp
//rules (lift.h) : read guest state w/ l_rd , write w/ l_wr , one side effect per builder call , honour the dead flag
//bits of the G node (L.f.n[L.nid].fl NF_NORC / NF_NOCA / NF_NOOV) , return false (nothing emitted) to fall back to
//interp . cr fields are cr4 values (lt 8 gt 4 eq 2 so 1) , xer ca/ov/so i1
#include "lift.h"
