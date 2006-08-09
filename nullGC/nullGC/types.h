#pragma once

//Fix the shit w/ crt on vs 2k5
#ifdef _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES
#undef _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES
#endif

#define _CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES 1

#ifdef _CRT_SECURE_NO_DEPRECATE
#undef _CRT_SECURE_NO_DEPRECATE
#endif

#define _CRT_SECURE_NO_DEPRECATE 

//Do not complain when i use enum::member
#pragma warning( disable : 4482)
//unnamed struncts/unions
#pragma warning( disable : 4201)
//unused parameters
#pragma warning( disable : 4100)


//Basic types :)
#include "basic_types.h"

//basic includes from runtime lib
#include <vector>
#include <stdlib.h>
#include <stdio.h>

using namespace std;



//used for asm-olny functions
#define naked   __declspec( naked )


#if DEBUG
//force
#define INLINE
//sugest
#define SINLINE
#else
//force
#define INLINE __forceinline
//sugest
#define SINLINE __inline
#endif

#define EMUERROR(x)(printf("Error in %s:" __FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__))
#define EMUERROR2(x,a)(printf("Error in %s:" __FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__,a))
#define EMUERROR3(x,a,b)(printf("Error in %s:" __FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__,a,b))
#define EMUERROR4(x,a,b,c)(printf("Error in %s:" __FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__,a,b,c))

#define EMUWARN(x)(printf("Warning in %s:" __FUNCTION__":%d  -> " x "\n",__FILE__,__LINE__))
#define EMUWARN2(x,a)(printf("Warning in %s:"__FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__,a))
#define EMUWARN3(x,a,b)(printf("Warning in %s:" __FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__,a,b))
#define EMUWARN4(x,a,b,c)(printf("Warning in %s:" __FUNCTION__":%d  -> " x"\n",__FILE__,__LINE__,a,b,c))

#define MAJOR_VER 0
#define MINOR_VER 1

#define VER_STRING "none"

#define dbgbreak __asm {int 3}

#define fastcall __fastcall
#define verify(x) if((x)==false){ printf("Verify Failed  : " #x "\n in %s -> %s : %d \n",__FUNCTION__,__FILE__,__LINE__); dbgbreak;}
#define fverify verify

#define log(xx) printf(xx " (from "__FUNCTION__ ")\n");
#define log1(xx,yy) printf(xx " (from "__FUNCTION__ ")\n",yy);
#define log2(xx,yy,zz) printf(xx " (from "__FUNCTION__ ")\n",yy,zz);
#define log3(xx,yy,gg) printf(xx " (from "__FUNCTION__ ")\n",yy,zz,gg);
#include "stdclass.h"
