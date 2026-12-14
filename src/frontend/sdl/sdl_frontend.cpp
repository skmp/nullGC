#include "sdl_frontend.h"
#include "gc/gc.h"
#include "gc/vi/fb_mailbox.h"
#include <SDL.h>

static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Texture* texture;
static u32* frame;

bool sdl_frontend_init()
{
	if (SDL_Init(SDL_INIT_VIDEO) < 0)
	{
		printf("Couldn't initialize SDL: %s\n", SDL_GetError());
		return false;
	}

	window = SDL_CreateWindow("nullGC", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, FB_WIDTH, FB_HEIGHT, SDL_WINDOW_RESIZABLE);
	if (window)
		renderer = SDL_CreateRenderer(window, -1, 0);
	if (renderer)
		texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, FB_WIDTH, FB_HEIGHT);
	if (!texture)
	{
		printf("SDL window setup failed: %s\n", SDL_GetError());
		sdl_frontend_term();
		return false;
	}

	SDL_RenderSetLogicalSize(renderer, FB_WIDTH, FB_HEIGHT);
	frame = (u32*)calloc(FB_WIDTH * FB_HEIGHT, 4);
	fb_mailbox_enable(true);
	return true;
}

void sdl_frontend_run()
{
	u32 frames = 0;
	u32 lt = SDL_GetTicks();

	while (gc_running())
	{
		SDL_Event ev;
		//also paces the loop when there is no new frame
		if (SDL_WaitEventTimeout(&ev, 4))
		{
			do
			{
				if (ev.type == SDL_QUIT)
					gc_stop();
			}
			while (SDL_PollEvent(&ev));
		}

		if (fb_mailbox_take(frame))
		{
			//xrgb host u32 , same as the old DrawFB
			SDL_UpdateTexture(texture, 0, frame, FB_WIDTH * 4);
			SDL_RenderClear(renderer);
			SDL_RenderCopy(renderer, texture, 0, 0);
			SDL_RenderPresent(renderer);
			frames++;
		}

		u32 nt = SDL_GetTicks();
		if (nt - lt >= 1000)
		{
			char temp[64];
			snprintf(temp, sizeof(temp), "nullGC - fps : %u", frames * 1000 / (nt - lt));
			SDL_SetWindowTitle(window, temp);
			lt = nt;
			frames = 0;
		}
	}
}

void sdl_frontend_term()
{
	fb_mailbox_enable(false);
	if (texture)
		SDL_DestroyTexture(texture);
	if (renderer)
		SDL_DestroyRenderer(renderer);
	if (window)
		SDL_DestroyWindow(window);
	texture = 0;
	renderer = 0;
	window = 0;
	free(frame);
	frame = 0;
	SDL_Quit();
}
