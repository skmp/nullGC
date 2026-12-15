//every M/H op row , in id order : OP(name , level , "signature" , flags , eval)
//one .def per owner , rows may be added to the owner's file only (ids are this order , nothing stores them)
//signature : "args > results" , space separated tokens
//  i1 i8 i16 i32 i64 f32 f64 v2f64 cr4 ptr   a value of that type (node , imm , pool const , slot mode slot)
//  *                                       a value , the node's ty is its type
//  #<ty>                                   an immediate only (K_IMM , K_POOL for wide ones)
//  slot blk ext list                       a guest slot name , a block , a helper id , a pool list
//  '?' suffix                              optional (K_NONE allowed)
//up to 3 args , 2 results . eval : ev_<name> (defined by the owner) or ev_none
#include "ops_core.def"
#include "ops_int.def"
#include "ops_brls.def"
#include "ops_fp.def"
