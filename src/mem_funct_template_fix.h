//to get around Template restrictions on .h files we have to create an instance of the functions here
//explicit instantiation , calls from a dummy function got inlined away on gcc
#define templ_instnc_funct(name)\
	template u32 name##_Read<1>(u32 addr);\
	template u32 name##_Read<2>(u32 addr);\
	template u32 name##_Read<4>(u32 addr);\
	template void name##_Write<1>(u32 addr,u32 data);\
	template void name##_Write<2>(u32 addr,u32 data);\
	template void name##_Write<4>(u32 addr,u32 data)
