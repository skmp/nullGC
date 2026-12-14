//webgpu device : instance , adapter , device , queue , the buffers , the shader module + pipelines , dispatch ,
//readback . waiting is a wgpuInstanceProcessEvents loop on callbacks in AllowProcessEvents mode (polls , then
//sleeps 20 us between polls)
//errors : pipeline creation runs in a validation error scope (a shader error fails init w/ the message) ,
//anything else ends up in the uncaptured error callback , device loss in the lost callback : both print
//'gx: webgpu: error' / 'device lost' and set gx_be_failed (sticky , the run exits w/ 3) , so does a failed map
#include "wg.h"
#include "platform/plat.h"

extern const u8 wg_wgsl[];
extern const u32 wg_wgsl_size;

WGPUInstance wg_inst;
WGPUDevice wg_dev;
WGPUQueue wg_q;
WGPUBuffer wg_buf[WG_NB];
bool wg_no_adapter;

static WGPUAdapter ad;
static WGPUShaderModule mod;
static WGPUBindGroupLayout bgl;
static WGPUPipelineLayout pl;
static WGPUBindGroup bg;
static WGPUBuffer rb;//map read staging
#define RB_BYTES (4 << 20)

#define MAX_PIPES 32
static struct
{
	const char* entry;
	WGPUComputePipeline p;
} pipes[MAX_PIPES];
static u32 npipes;

static const u64 buf_size[WG_NB] = {
	WG_FB_BYTES,
	WG_TC_BYTES,
	(u64)WG_MAX_PRIMS * sizeof(gx_prim),
	WG_TL_WORDS * 4,
	WG_MAX_ST * WG_ST_WORDS * 4,
	WG_OUT_BYTES,
	WG_PRM_WORDS * 4,
};

static WGPUStringView sv(const char* s)
{
	WGPUStringView v = { s, s ? strlen(s) : 0 };
	return v;
}

//ProcessEvents doesn't block : a few polls , then short sleeps (lavapipe rasterizes on the host cores)
static void wait_flag(volatile bool* done)
{
	for (u32 i = 0; !*done; i++)
	{
		wgpuInstanceProcessEvents(wg_inst);
		if (i >= 32 && !*done)
			plat_sleep_us(20);
	}
}

static void on_adapter(WGPURequestAdapterStatus s, WGPUAdapter a, WGPUStringView m, void* u, void*)
{
	if (s == WGPURequestAdapterStatus_Success)
		ad = a;
	else
		printf("gx: webgpu: adapter request : %.*s\n", (int)m.length, m.data ? m.data : "");
	*(volatile bool*)u = true;
}

static void on_device(WGPURequestDeviceStatus s, WGPUDevice d, WGPUStringView m, void* u, void*)
{
	if (s == WGPURequestDeviceStatus_Success)
		wg_dev = d;
	else
		printf("gx: webgpu: device request : %.*s\n", (int)m.length, m.data ? m.data : "");
	*(volatile bool*)u = true;
}

static void on_error(WGPUDevice const*, WGPUErrorType t, WGPUStringView m, void*, void*)
{
	printf("gx: webgpu: error %d : %.*s\n", (int)t, (int)m.length, m.data ? m.data : "");
	gx_be_failed = true;
}

static void on_lost(WGPUDevice const*, WGPUDeviceLostReason r, WGPUStringView m, void*, void*)
{
	if (r != WGPUDeviceLostReason_Destroyed && r != WGPUDeviceLostReason_CallbackCancelled)
	{
		printf("gx: webgpu: device lost %d : %.*s\n", (int)r, (int)m.length, m.data ? m.data : "");
		gx_be_failed = true;
	}
}

struct scope_res
{
	volatile bool done;
	bool err;
};

static void on_scope(WGPUPopErrorScopeStatus s, WGPUErrorType t, WGPUStringView m, void* u, void*)
{
	scope_res* r = (scope_res*)u;
	if (s != WGPUPopErrorScopeStatus_Success || t != WGPUErrorType_NoError)
	{
		printf("gx: webgpu: %.*s\n", (int)m.length, m.data ? m.data : "(error scope)");
		r->err = true;
	}
	r->done = true;
}

static void scope_push()
{
	wgpuDevicePushErrorScope(wg_dev, WGPUErrorFilter_Validation);
}

//false : an error happened since scope_push
static bool scope_pop()
{
	scope_res r = { false, false };
	WGPUPopErrorScopeCallbackInfo ci = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
	ci.mode = WGPUCallbackMode_AllowProcessEvents;
	ci.callback = on_scope;
	ci.userdata1 = &r;
	wgpuDevicePopErrorScope(wg_dev, ci);
	wait_flag(&r.done);
	return !r.err;
}

bool wg_dev_init()
{
	wg_no_adapter = true;
	wg_inst = wgpuCreateInstance(0);
	if (!wg_inst)
	{
		printf("gx: webgpu: no adapter (no instance)\n");
		return false;
	}
	volatile bool done = false;
	WGPURequestAdapterOptions ao = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
	WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
	aci.mode = WGPUCallbackMode_AllowProcessEvents;
	aci.callback = on_adapter;
	aci.userdata1 = (void*)&done;
	wgpuInstanceRequestAdapter(wg_inst, &ao, aci);
	wait_flag(&done);
	if (!ad)
	{
		printf("gx: webgpu: no adapter\n");
		return false;
	}
	WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
	if (wgpuAdapterGetInfo(ad, &info) == WGPUStatus_Success)
	{
		printf("gx: webgpu: %.*s (%.*s)\n", (int)info.device.length, info.device.data ? info.device.data : "",
		       (int)info.description.length, info.description.data ? info.description.data : "");
		wgpuAdapterInfoFreeMembers(info);
	}
	WGPULimits lim = WGPU_LIMITS_INIT;
	wgpuAdapterGetLimits(ad, &lim);
	if (lim.maxStorageBufferBindingSize < WG_TC_BYTES || lim.maxComputeInvocationsPerWorkgroup < 256)
	{
		printf("gx: webgpu: no adapter (limits too small)\n");
		return false;
	}
	WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
	dd.label = sv("ngc gx");
	dd.uncapturedErrorCallbackInfo.callback = on_error;
	dd.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowProcessEvents;
	dd.deviceLostCallbackInfo.callback = on_lost;
	done = false;
	WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
	dci.mode = WGPUCallbackMode_AllowProcessEvents;
	dci.callback = on_device;
	dci.userdata1 = (void*)&done;
	wgpuAdapterRequestDevice(ad, &dd, dci);
	wait_flag(&done);
	if (!wg_dev)
	{
		printf("gx: webgpu: no adapter (no device)\n");
		return false;
	}
	wg_no_adapter = false;
	wg_q = wgpuDeviceGetQueue(wg_dev);

	for (u32 i = 0; i < WG_NB; i++)
	{
		WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
		bd.size = buf_size[i];
		bd.usage = (i == WG_B_PRM ? WGPUBufferUsage_Uniform : WGPUBufferUsage_Storage) | WGPUBufferUsage_CopyDst | WGPUBufferUsage_CopySrc;
		wg_buf[i] = wgpuDeviceCreateBuffer(wg_dev, &bd);
		if (!wg_buf[i])
			return false;
	}
	WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
	bd.size = RB_BYTES;
	bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
	rb = wgpuDeviceCreateBuffer(wg_dev, &bd);
	if (!rb)
		return false;

	scope_push();
	WGPUShaderSourceWGSL ws = WGPU_SHADER_SOURCE_WGSL_INIT;
	ws.code.data = (const char*)wg_wgsl;
	ws.code.length = wg_wgsl_size;
	WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
	sd.nextInChain = &ws.chain;
	sd.label = sv("ngc gx wgsl");
	mod = wgpuDeviceCreateShaderModule(wg_dev, &sd);

	WGPUBindGroupLayoutEntry le[WG_NB];
	for (u32 i = 0; i < WG_NB; i++)
	{
		WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
		e.binding = i;
		e.visibility = WGPUShaderStage_Compute;
		e.buffer.type = i == WG_B_PRM ? WGPUBufferBindingType_Uniform : i == WG_B_PRIM || i == WG_B_TILE || i == WG_B_ST ? WGPUBufferBindingType_ReadOnlyStorage
		                                                                                                                 : WGPUBufferBindingType_Storage;
		e.buffer.minBindingSize = buf_size[i];
		le[i] = e;
	}
	WGPUBindGroupLayoutDescriptor bld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
	bld.entryCount = WG_NB;
	bld.entries = le;
	bgl = wgpuDeviceCreateBindGroupLayout(wg_dev, &bld);
	WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
	pld.bindGroupLayoutCount = 1;
	pld.bindGroupLayouts = &bgl;
	pl = wgpuDeviceCreatePipelineLayout(wg_dev, &pld);
	WGPUBindGroupEntry be[WG_NB];
	for (u32 i = 0; i < WG_NB; i++)
	{
		WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
		e.binding = i;
		e.buffer = wg_buf[i];
		e.size = buf_size[i];
		be[i] = e;
	}
	WGPUBindGroupDescriptor bgd = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
	bgd.layout = bgl;
	bgd.entryCount = WG_NB;
	bgd.entries = be;
	bg = wgpuDeviceCreateBindGroup(wg_dev, &bgd);
	if (!scope_pop() || !mod || !bg)
	{
		printf("gx: webgpu: shader / bind group setup failed\n");
		return false;
	}
	return true;
}

void wg_dev_term()
{
	for (u32 i = 0; i < npipes; i++)
		wgpuComputePipelineRelease(pipes[i].p);
	npipes = 0;
	if (bg)
		wgpuBindGroupRelease(bg);
	if (pl)
		wgpuPipelineLayoutRelease(pl);
	if (bgl)
		wgpuBindGroupLayoutRelease(bgl);
	if (mod)
		wgpuShaderModuleRelease(mod);
	if (rb)
		wgpuBufferRelease(rb);
	for (u32 i = 0; i < WG_NB; i++)
		if (wg_buf[i])
			wgpuBufferRelease(wg_buf[i]);
	if (wg_q)
		wgpuQueueRelease(wg_q);
	if (wg_dev)
	{
		wgpuDeviceDestroy(wg_dev);
		wgpuDeviceRelease(wg_dev);
	}
	if (ad)
		wgpuAdapterRelease(ad);
	if (wg_inst)
		wgpuInstanceRelease(wg_inst);
	bg = 0;
	pl = 0;
	bgl = 0;
	mod = 0;
	rb = 0;
	memset(wg_buf, 0, sizeof(wg_buf));
	wg_q = 0;
	wg_dev = 0;
	ad = 0;
	wg_inst = 0;
}

WGPUComputePipeline wg_pipeline(const char* entry)
{
	for (u32 i = 0; i < npipes; i++)
		if (strcmp(pipes[i].entry, entry) == 0)
			return pipes[i].p;
	if (npipes == MAX_PIPES)
		return 0;
	scope_push();
	WGPUComputePipelineDescriptor pd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
	pd.label = sv(entry);
	pd.layout = pl;
	pd.compute.module = mod;
	pd.compute.entryPoint = sv(entry);
	WGPUComputePipeline p = wgpuDeviceCreateComputePipeline(wg_dev, &pd);
	if (!scope_pop() || !p)
	{
		printf("gx: webgpu: pipeline '%s' failed\n", entry);
		if (p)
			wgpuComputePipelineRelease(p);
		return 0;
	}
	pipes[npipes].entry = entry;
	pipes[npipes].p = p;
	npipes++;
	return p;
}

void wg_run(WGPUComputePipeline p, const u32* prm, u32 n, u32 gx, u32 gy, u32 gz)
{
	if (n)
		wgpuQueueWriteBuffer(wg_q, wg_buf[WG_B_PRM], 0, prm, n * 4);
	WGPUCommandEncoder ce = wgpuDeviceCreateCommandEncoder(wg_dev, 0);
	WGPUComputePassEncoder cp = wgpuCommandEncoderBeginComputePass(ce, 0);
	wgpuComputePassEncoderSetPipeline(cp, p);
	wgpuComputePassEncoderSetBindGroup(cp, 0, bg, 0, 0);
	wgpuComputePassEncoderDispatchWorkgroups(cp, gx, gy, gz);
	wgpuComputePassEncoderEnd(cp);
	wgpuComputePassEncoderRelease(cp);
	WGPUCommandBuffer cb = wgpuCommandEncoderFinish(ce, 0);
	wgpuQueueSubmit(wg_q, 1, &cb);
	wgpuCommandBufferRelease(cb);
	wgpuCommandEncoderRelease(ce);
}

void wg_write(u32 b, u64 ofs, const void* src, u32 n)
{
	if (n)
		wgpuQueueWriteBuffer(wg_q, wg_buf[b], ofs, src, n);
}

static void on_map(WGPUMapAsyncStatus s, WGPUStringView m, void* u, void*)
{
	if (s != WGPUMapAsyncStatus_Success)
	{
		printf("gx: webgpu: error , map : %.*s\n", (int)m.length, m.data ? m.data : "");
		gx_be_failed = true;
	}
	*(volatile bool*)u = true;
}

void wg_read(u32 b, u64 ofs, void* dst, u32 n)
{
	u8* d = (u8*)dst;
	while (n)
	{
		u32 k = n < RB_BYTES ? n : RB_BYTES;
		u32 k4 = (k + 3) & ~3u;
		WGPUCommandEncoder ce = wgpuDeviceCreateCommandEncoder(wg_dev, 0);
		wgpuCommandEncoderCopyBufferToBuffer(ce, wg_buf[b], ofs, rb, 0, k4);
		WGPUCommandBuffer cb = wgpuCommandEncoderFinish(ce, 0);
		wgpuQueueSubmit(wg_q, 1, &cb);
		wgpuCommandBufferRelease(cb);
		wgpuCommandEncoderRelease(ce);
		volatile bool done = false;
		WGPUBufferMapCallbackInfo mi = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
		mi.mode = WGPUCallbackMode_AllowProcessEvents;
		mi.callback = on_map;
		mi.userdata1 = (void*)&done;
		wgpuBufferMapAsync(rb, WGPUMapMode_Read, 0, k4, mi);
		wait_flag(&done);
		const void* p = wgpuBufferGetConstMappedRange(rb, 0, k4);
		if (p)
			memcpy(d, p, k);
		else
		{
			memset(d, 0, k);
			if (!gx_be_failed)
				printf("gx: webgpu: error , readback not mapped\n");
			gx_be_failed = true;
		}
		wgpuBufferUnmap(rb);
		d += k;
		ofs += k;
		n -= k;
	}
}

static void on_done(WGPUQueueWorkDoneStatus, WGPUStringView, void* u, void*)
{
	*(volatile bool*)u = true;
}

void wg_wait_idle()
{
	volatile bool done = false;
	WGPUQueueWorkDoneCallbackInfo ci = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
	ci.mode = WGPUCallbackMode_AllowProcessEvents;
	ci.callback = on_done;
	ci.userdata1 = (void*)&done;
	wgpuQueueOnSubmittedWorkDone(wg_q, ci);
	wait_flag(&done);
}
