//to get around Template restrictions on .h files we have to create an instance of the functions here
//this code is never called , but just having it here makes the compiler to generate the functions ;)
#define templ_instnc(name)\
	 name##_Read<1>(0);\
	 name##_Read<2>(0);\
	 name##_Read<4>(0);\
	 name##_Write<1>(0,0);\
	 name##_Write<2>(0,0);\
	 name##_Write<4>(0,0);

#define templ_instnc_funct(name)\
void name##_template_nil()\
{\
	templ_instnc(name);\
}