#include <sdl.h>
#include "types.h"

SDL_Surface *screen;
bool sdl_inited=false;
void sdl_init()
{
	if (sdl_inited)
		return;
	sdl_inited=true;
	

	/* Initialize the SDL library */
	if( SDL_Init(SDL_INIT_VIDEO) < 0 ) {
		fprintf(stderr,
			"Couldn't initialize SDL: %s\n", SDL_GetError());
		exit(1);
	}

	screen = SDL_SetVideoMode(640, 480, 32, SDL_SWSURFACE);

}

/*
 * Set the pixel at (x, y) to the given value
 * NOTE: The surface must be locked before calling this!
 */
void putpixel(SDL_Surface *surface, int x, int y, Uint32 pixel)
{
    int bpp = surface->format->BytesPerPixel;
    /* Here p is the address to the pixel we want to set */
    Uint8 *p = (Uint8 *)surface->pixels + y * surface->pitch + x * bpp;

    switch(bpp) {
    case 1:
        *p = pixel;
        break;

    case 2:
        *(Uint16 *)p = pixel;
        break;

    case 3:
        if(SDL_BYTEORDER == SDL_BIG_ENDIAN) {
            p[0] = (pixel >> 16) & 0xff;
            p[1] = (pixel >> 8) & 0xff;
            p[2] = pixel & 0xff;
        } else {
            p[0] = pixel & 0xff;
            p[1] = (pixel >> 8) & 0xff;
            p[2] = (pixel >> 16) & 0xff;
        }
        break;

    case 4:
        *(Uint32 *)p = pixel;
        break;
    }
}

Uint32 vblk=0;
Uint32 lt;
void DrawFB(u32* ptr)
{
	vblk+=1;
	sdl_init();
	for (int y=0;y<480;y++)
	{
		for (int x=0;x<640;x++)
		{
			putpixel(screen,x,y,*ptr++);
		}
	}
	char temp[512];

	
	if (vblk>40)
	{
		Uint32 nt=SDL_GetTicks();

		sprintf(temp,"fps : %d\n",vblk*1000/(nt-lt));
		
		SDL_WM_SetCaption(temp,0);
		lt=SDL_GetTicks();
		vblk=0;
	}
	SDL_UpdateRect(screen,0,0,640,480);
	SDL_Event ev;
	while(SDL_PollEvent(& ev))
		;
}