/*
 * present.c: shows the game's picture ourselves, in the game's own window.
 *
 * Included from pad.c (uses its log, config and memory helpers). Runs only
 * inside the game process.
 *
 * The game draws everything into an 800x600 DirectDraw surface and then
 * blits that to the screen. We take over that last blit: the finished
 * 800x600 picture is copied and drawn with Direct3D 11 into a flip-model
 * swap chain on the game window instead:
 *
 *   - the window is made borderless and as large as the monitor,
 *   - the picture keeps its 4:3 shape and is scaled up with a bicubic
 *     (Catmull-Rom) filter instead of the blurry default,
 *   - what is left over at the sides is filled with a blurred, dimmed
 *     mirror image of the picture's edges.
 *
 * The mouse still works because we tell the game's widget manager where
 * the picture is in the window (its "mouse source rect").
 *
 * d3d11.dll and d3dcompiler_47.dll are loaded by name at run time, so the
 * DLL still loads where they are missing; the presenter then stays off.
 */
#define COBJMACROS
#include <ddraw.h>
#include <d3d11.h>

/* ---------- finding the game's surfaces ---------- */

/* DDInterface holds its DirectDraw surfaces as plain COM pointers. They are
   the pointers whose vtable lies inside ddraw.dll, in this order: primary,
   secondary (the finished picture), draw surface (being drawn into).
   Peggle Deluxe 1.01: +0x60, +0x64, +0x68. */
static int find_surfaces(DWORD out[3])
{
    DWORD buf[0x100 / 4];
    HMODULE dd = GetModuleHandleA("ddraw.dll");
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER*)dd;
    IMAGE_NT_HEADERS *nt;
    DWORD lo, hi;
    int n = 0;
    if (!dd || !g_ddi || !rd(g_ddi, buf, sizeof buf)) return 0;
    nt = (IMAGE_NT_HEADERS*)((BYTE*)dd + dos->e_lfanew);
    lo = (DWORD)(UINT_PTR)dd;
    hi = lo + nt->OptionalHeader.SizeOfImage;
    for (int i = 0; i < (int)(sizeof buf / 4) && n < 3; i++) {
        DWORD vt = 0;
        if (buf[i] < 0x10000 || (buf[i] & 3) || !rd(buf[i], &vt, 4)) continue;
        if (vt >= lo && vt < hi) out[n++] = buf[i];
    }
    return n;
}

/* ---------- shaders ---------- */

static const char SHADERS[] =
"Texture2D t0 : register(t0);\n"
"Texture2D t1 : register(t1);\n"
"SamplerState lin : register(s0);\n"
"cbuffer C : register(b0) {\n"
"  float4 rect;   /* picture rect in output pixels: x0 y0 x1 y1 */\n"
"  float4 size;   /* output w h, picture w h */\n"
"  float4 dir;    /* blur step in uv */\n"
"};\n"
"struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
"V vs(uint id : SV_VertexID) {\n"
"  V o; o.uv = float2((id << 1) & 2, id & 2);\n"
"  o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }\n"
"float4 ps_copy(V i) : SV_Target { return float4(t0.Sample(lin, i.uv).rgb, 1); }\n"
"float4 ps_blur(V i) : SV_Target {\n"
"  static const float w[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };\n"
"  float3 c = t0.Sample(lin, i.uv).rgb * w[0];\n"
"  for (int k = 1; k < 5; k++) {\n"
"    c += t0.Sample(lin, i.uv + dir.xy * k).rgb * w[k];\n"
"    c += t0.Sample(lin, i.uv - dir.xy * k).rgb * w[k]; }\n"
"  return float4(c, 1); }\n"
"float3 catrom(float2 uv) {\n"
"  float2 ts = size.zw; float2 sp = uv * ts;\n"
"  float2 tp1 = floor(sp - 0.5) + 0.5; float2 f = sp - tp1;\n"
"  float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));\n"
"  float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);\n"
"  float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));\n"
"  float2 w3 = f * f * (-0.5 + 0.5 * f);\n"
"  float2 w12 = w1 + w2; float2 o12 = w2 / w12;\n"
"  float2 p0 = (tp1 - 1) / ts; float2 p3 = (tp1 + 2) / ts; float2 p12 = (tp1 + o12) / ts;\n"
"  float3 r = 0;\n"
"  r += t0.SampleLevel(lin, float2(p0.x,  p0.y),  0).rgb * w0.x  * w0.y;\n"
"  r += t0.SampleLevel(lin, float2(p12.x, p0.y),  0).rgb * w12.x * w0.y;\n"
"  r += t0.SampleLevel(lin, float2(p3.x,  p0.y),  0).rgb * w3.x  * w0.y;\n"
"  r += t0.SampleLevel(lin, float2(p0.x,  p12.y), 0).rgb * w0.x  * w12.y;\n"
"  r += t0.SampleLevel(lin, float2(p12.x, p12.y), 0).rgb * w12.x * w12.y;\n"
"  r += t0.SampleLevel(lin, float2(p3.x,  p12.y), 0).rgb * w3.x  * w12.y;\n"
"  r += t0.SampleLevel(lin, float2(p0.x,  p3.y),  0).rgb * w0.x  * w3.y;\n"
"  r += t0.SampleLevel(lin, float2(p12.x, p3.y),  0).rgb * w12.x * w3.y;\n"
"  r += t0.SampleLevel(lin, float2(p3.x,  p3.y),  0).rgb * w3.x  * w3.y;\n"
"  return saturate(r); }\n"
"float mirror(float u) { u = abs(u); return u > 1 ? 2 - u : u; }\n"
"float4 ps_final(V i) : SV_Target {\n"
"  float2 px = i.p.xy;\n"
"  float2 uv = (px - rect.xy) / (rect.zw - rect.xy);\n"
"  if (uv.x >= 0 && uv.x < 1 && uv.y >= 0 && uv.y < 1) return float4(catrom(uv), 1);\n"
"  /* outside the picture: its own edge, mirrored, blurred and dimmed */\n"
"  float3 c = t1.Sample(lin, float2(mirror(uv.x), mirror(uv.y))).rgb;\n"
"  float l = dot(c, float3(0.299, 0.587, 0.114));\n"
"  c = lerp(float3(l, l, l), c, 0.9) * 0.5;\n"
"  /* a soft shadow next to the picture, and darker towards the screen edge */\n"
"  float d = max(max(rect.x - px.x, px.x - rect.z), max(rect.y - px.y, px.y - rect.w));\n"
"  float s = saturate(d / (0.05 * size.y));\n"
"  c *= lerp(0.55, 1.0, s * s * (3 - 2 * s));\n"
"  float far = saturate(d / max(1.0, max(rect.x, rect.y)));\n"
"  c *= 1.0 - 0.45 * far * far;\n"
"  return float4(c, 1); }\n";

/* ---------- Direct3D 11 state ---------- */

#define BLUR_W 200
#define BLUR_H 150

typedef HRESULT (WINAPI *D3DCompile_t)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR,
                                       UINT, UINT, ID3DBlob**, ID3DBlob**);

static struct {
    ID3D11Device *dev;
    ID3D11DeviceContext *ctx;
    IDXGISwapChain *sc;
    ID3D11RenderTargetView *back;
    ID3D11Texture2D *game_tex;
    ID3D11ShaderResourceView *game_srv;
    ID3D11Texture2D *blur_tex[2];
    ID3D11RenderTargetView *blur_rtv[2];
    ID3D11ShaderResourceView *blur_srv[2];
    ID3D11VertexShader *vs;
    ID3D11PixelShader *ps_copy, *ps_blur, *ps_final;
    ID3D11SamplerState *samp;
    ID3D11Buffer *cb;
    int out_w, out_h;
    int have_frame;
} P;

static ID3DBlob *compile(D3DCompile_t comp, const char *entry, const char *target)
{
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = comp(SHADERS, sizeof SHADERS - 1, "peggle-pad", NULL, NULL, entry, target, 0, 0, &code, &err);
    if (FAILED(hr)) {
        logf_("present: shader %s failed: %s", entry, err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?");
        if (err) ID3D10Blob_Release(err);
        return NULL;
    }
    if (err) ID3D10Blob_Release(err);
    return code;
}

static int make_backbuffer_view(void)
{
    ID3D11Texture2D *bb = NULL;
    HRESULT hr = IDXGISwapChain_GetBuffer(P.sc, 0, &IID_ID3D11Texture2D, (void**)&bb);
    if (FAILED(hr)) return 0;
    hr = ID3D11Device_CreateRenderTargetView(P.dev, (ID3D11Resource*)bb, NULL, &P.back);
    ID3D11Texture2D_Release(bb);
    return SUCCEEDED(hr);
}

static int present_init(HWND h, int w, int ht)
{
    typedef HRESULT (WINAPI *Create_t)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*,
                                       UINT, UINT, const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**,
                                       ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
    HMODULE d3d = LoadLibraryA("d3d11.dll"), dc = LoadLibraryA("d3dcompiler_47.dll");
    Create_t create = d3d ? (Create_t)GetProcAddress(d3d, "D3D11CreateDeviceAndSwapChain") : NULL;
    D3DCompile_t comp = dc ? (D3DCompile_t)GetProcAddress(dc, "D3DCompile") : NULL;
    DXGI_SWAP_CHAIN_DESC sd;
    D3D11_TEXTURE2D_DESC td;
    D3D11_SAMPLER_DESC smp;
    D3D11_BUFFER_DESC bd;
    ID3DBlob *b;
    HRESULT hr;

    if (!create || !comp) { logf_("present: d3d11.dll or d3dcompiler_47.dll is missing"); return 0; }

    ZeroMemory(&sd, sizeof sd);
    sd.BufferDesc.Width = w; sd.BufferDesc.Height = ht;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.OutputWindow = h;
    sd.Windowed = TRUE;
    sd.SwapEffect = 4;   /* DXGI_SWAP_EFFECT_FLIP_DISCARD: takes over what the window shows */
    hr = create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &P.sc, &P.dev, NULL, &P.ctx);
    if (FAILED(hr)) { logf_("present: cannot create the Direct3D 11 device (%08lx)", hr); return 0; }
    {
        /* no Alt+Enter handling by DXGI: the game owns the window */
        IDXGIFactory *f = NULL;
        if (SUCCEEDED(IDXGISwapChain_GetParent(P.sc, &IID_IDXGIFactory, (void**)&f)) && f) {
            IDXGIFactory_MakeWindowAssociation(f, h, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
            IDXGIFactory_Release(f);
        }
    }
    {
        /* never queue more than one finished picture: keeps input lag down */
        IDXGIDevice1 *d1 = NULL;
        if (SUCCEEDED(ID3D11Device_QueryInterface(P.dev, &IID_IDXGIDevice1, (void**)&d1)) && d1) {
            IDXGIDevice1_SetMaximumFrameLatency(d1, 1);
            IDXGIDevice1_Release(d1);
        }
    }
    P.out_w = w; P.out_h = ht;
    if (!make_backbuffer_view()) { logf_("present: no back buffer"); return 0; }

    ZeroMemory(&td, sizeof td);
    td.Width = cfg.game_w; td.Height = cfg.game_h; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DYNAMIC; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = ID3D11Device_CreateTexture2D(P.dev, &td, NULL, &P.game_tex);
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(P.dev, (ID3D11Resource*)P.game_tex, NULL, &P.game_srv);
    td.Width = BLUR_W; td.Height = BLUR_H; td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    for (int i = 0; i < 2 && SUCCEEDED(hr); i++) {
        hr = ID3D11Device_CreateTexture2D(P.dev, &td, NULL, &P.blur_tex[i]);
        if (SUCCEEDED(hr)) hr = ID3D11Device_CreateRenderTargetView(P.dev, (ID3D11Resource*)P.blur_tex[i], NULL, &P.blur_rtv[i]);
        if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(P.dev, (ID3D11Resource*)P.blur_tex[i], NULL, &P.blur_srv[i]);
    }
    if (FAILED(hr)) { logf_("present: cannot create textures (%08lx)", hr); return 0; }

    if (!(b = compile(comp, "vs", "vs_4_0"))) return 0;
    hr = ID3D11Device_CreateVertexShader(P.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &P.vs);
    ID3D10Blob_Release(b);
    if (SUCCEEDED(hr) && (b = compile(comp, "ps_copy", "ps_4_0"))) {
        hr = ID3D11Device_CreatePixelShader(P.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &P.ps_copy);
        ID3D10Blob_Release(b);
    }
    if (SUCCEEDED(hr) && (b = compile(comp, "ps_blur", "ps_4_0"))) {
        hr = ID3D11Device_CreatePixelShader(P.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &P.ps_blur);
        ID3D10Blob_Release(b);
    }
    if (SUCCEEDED(hr) && (b = compile(comp, "ps_final", "ps_4_0"))) {
        hr = ID3D11Device_CreatePixelShader(P.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &P.ps_final);
        ID3D10Blob_Release(b);
    }
    if (FAILED(hr) || !P.vs || !P.ps_copy || !P.ps_blur || !P.ps_final) { logf_("present: cannot create shaders (%08lx)", hr); return 0; }

    ZeroMemory(&smp, sizeof smp);
    smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    smp.MaxLOD = D3D11_FLOAT32_MAX;
    hr = ID3D11Device_CreateSamplerState(P.dev, &smp, &P.samp);
    ZeroMemory(&bd, sizeof bd);
    bd.ByteWidth = 48; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateBuffer(P.dev, &bd, NULL, &P.cb);
    if (FAILED(hr)) { logf_("present: cannot create state (%08lx)", hr); return 0; }
    logf_("present: Direct3D 11 ready, output %dx%d", w, ht);
    return 1;
}

static void present_resize(int w, int ht)
{
    if (P.back) { ID3D11RenderTargetView_Release(P.back); P.back = NULL; }
    ID3D11DeviceContext_OMSetRenderTargets(P.ctx, 0, NULL, NULL);
    if (FAILED(IDXGISwapChain_ResizeBuffers(P.sc, 0, w, ht, DXGI_FORMAT_UNKNOWN, 0)) || !make_backbuffer_view()) {
        logf_("present: resize to %dx%d failed", w, ht);
        return;
    }
    P.out_w = w; P.out_h = ht;
    logf_("present: output is now %dx%d", w, ht);
}

/* copy the game's finished picture into our texture (game thread) */
static int grab(IDirectDrawSurface7 *s)
{
    DDSURFACEDESC2 d;
    D3D11_MAPPED_SUBRESOURCE m;
    static int told;
    int ok = 0;
    ZeroMemory(&d, sizeof d);
    d.dwSize = sizeof d;
    if (FAILED(IDirectDrawSurface7_Lock(s, NULL, &d, DDLOCK_READONLY | DDLOCK_WAIT, NULL))) return 0;
    if (!told) {
        told = 1;
        logf_("present: game surface %lux%lu, %lu bits, pitch %ld, caps %08lx",
              d.dwWidth, d.dwHeight, d.ddpfPixelFormat.dwRGBBitCount, d.lPitch, d.ddsCaps.dwCaps);
    }
    if ((int)d.dwWidth >= cfg.game_w && (int)d.dwHeight >= cfg.game_h && d.ddpfPixelFormat.dwRGBBitCount == 32 &&
        SUCCEEDED(ID3D11DeviceContext_Map(P.ctx, (ID3D11Resource*)P.game_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        for (int y = 0; y < cfg.game_h; y++)
            memcpy((BYTE*)m.pData + (size_t)y * m.RowPitch, (BYTE*)d.lpSurface + (size_t)y * d.lPitch, (size_t)cfg.game_w * 4);
        ID3D11DeviceContext_Unmap(P.ctx, (ID3D11Resource*)P.game_tex, 0);
        ok = 1;
    }
    IDirectDrawSurface7_Unlock(s, NULL);
    return ok;
}

static void pass(ID3D11RenderTargetView *rtv, int w, int ht, ID3D11PixelShader *ps,
                 ID3D11ShaderResourceView *a, ID3D11ShaderResourceView *b, const float *consts)
{
    D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)ht, 0, 1 };
    ID3D11ShaderResourceView *srv[2] = { a, b }, *none[2] = { NULL, NULL };
    ID3D11DeviceContext_UpdateSubresource(P.ctx, (ID3D11Resource*)P.cb, 0, NULL, consts, 0, 0);
    ID3D11DeviceContext_OMSetRenderTargets(P.ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_RSSetViewports(P.ctx, 1, &vp);
    ID3D11DeviceContext_IASetPrimitiveTopology(P.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(P.ctx, P.vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(P.ctx, ps, NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(P.ctx, 0, 1, &P.cb);
    ID3D11DeviceContext_PSSetSamplers(P.ctx, 0, 1, &P.samp);
    ID3D11DeviceContext_PSSetShaderResources(P.ctx, 0, 2, srv);
    ID3D11DeviceContext_Draw(P.ctx, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(P.ctx, 0, 2, none);
}

/* where the 4:3 picture goes in a w x ht window */
static void fit_picture(int w, int ht, int *x0, int *y0, int *x1, int *y1)
{
    double s = fmin((double)w / cfg.game_w, (double)ht / cfg.game_h);
    int pw = (int)(cfg.game_w * s + 0.5), ph = (int)(cfg.game_h * s + 0.5);
    *x0 = (w - pw) / 2; *y0 = (ht - ph) / 2;
    *x1 = *x0 + pw; *y1 = *y0 + ph;
}

static void draw_frame(void)
{
    float c[12];
    int x0, y0, x1, y1;
    fit_picture(P.out_w, P.out_h, &x0, &y0, &x1, &y1);
    ZeroMemory(c, sizeof c);
    c[0] = (float)x0; c[1] = (float)y0; c[2] = (float)x1; c[3] = (float)y1;
    c[4] = (float)P.out_w; c[5] = (float)P.out_h; c[6] = (float)cfg.game_w; c[7] = (float)cfg.game_h;

    if (x0 > 0 || y0 > 0) {
        /* blurred copy for the sides: shrink, then two rounds of blur */
        pass(P.blur_rtv[0], BLUR_W, BLUR_H, P.ps_copy, P.game_srv, NULL, c);
        for (int i = 0; i < 2; i++) {
            float step = i ? 2.5f : 1.3f;
            c[8] = step / BLUR_W; c[9] = 0;
            pass(P.blur_rtv[1], BLUR_W, BLUR_H, P.ps_blur, P.blur_srv[0], NULL, c);
            c[8] = 0; c[9] = step / BLUR_H;
            pass(P.blur_rtv[0], BLUR_W, BLUR_H, P.ps_blur, P.blur_srv[1], NULL, c);
        }
    }
    pass(P.back, P.out_w, P.out_h, P.ps_final, P.game_srv, P.blur_srv[0], c);
}

/* tell the game where its picture is, so that the mouse lands right */
static void set_mouse_rect(int x0, int y0, int x1, int y1)
{
    int want[4] = { x0, y0, x1 - x0, y1 - y0 }, have[4];
    SIZE_T put;
    if (!g_wm || !rd(g_wm + 0xcc, have, sizeof have) || !memcmp(want, have, sizeof want)) return;
    /* only when the layout is the one we know: dest rect (0,0,800,600) right before it */
    if (!rd(g_wm + 0xbc, have, sizeof have) || have[0] || have[1] || have[2] != cfg.game_w || have[3] != cfg.game_h) return;
    WriteProcessMemory(g_proc, (LPVOID)(UINT_PTR)(g_wm + 0xcc), want, sizeof want, &put);
}

static void fit_window(HWND h)
{
    RECT cr;
    GetClientRect(h, &cr);
    if (cfg.borderless) {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        if (!GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) return;
        if (cr.right == mi.rcMonitor.right - mi.rcMonitor.left && cr.bottom == mi.rcMonitor.bottom - mi.rcMonitor.top &&
            !(GetWindowLongA(h, GWL_STYLE) & WS_CAPTION)) return;
        SetWindowLongA(h, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
        SetWindowPos(h, NULL, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        logf_("present: window made borderless, %ldx%ld", mi.rcMonitor.right - mi.rcMonitor.left,
              mi.rcMonitor.bottom - mi.rcMonitor.top);
    } else if (cfg.window_w > 0 && cfg.window_h > 0 && (cr.right != cfg.window_w || cr.bottom != cfg.window_h)) {
        RECT r = { 0, 0, cfg.window_w, cfg.window_h }, wr;
        AdjustWindowRect(&r, GetWindowLongA(h, GWL_STYLE), FALSE);
        GetWindowRect(h, &wr);
        SetWindowPos(h, NULL, wr.right - (r.right - r.left), wr.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        logf_("present: window client set to %dx%d", cfg.window_w, cfg.window_h);
    }
}

/* ---------- taking over the game's own "show the picture" call ----------
 *
 * In windowed mode the game shows a finished picture with
 *     primary->Blt(window rect, picture surface, ...)
 * on its main thread. All its DirectDraw surfaces share one vtable, so we
 * replace the Blt entry (index 5) there. When the target is the primary
 * surface we draw the picture ourselves and skip the game's blit; every
 * other Blt goes on to DirectDraw untouched.
 *
 * Everything here runs on the game's main thread. Its DirectDraw objects are
 * not safe to touch from any other thread (doing so hangs the game).
 */

typedef HRESULT (WINAPI *Blt_t)(void *self, RECT *dst, void *src, RECT *srcrect, DWORD flags, void *fx);

static Blt_t  g_orig_blt;
static HWND   g_present_hwnd;
static volatile DWORD g_primary;      /* the game's primary surface, refreshed by the pad thread */
static int    g_present_failed, g_pacing_done;
static struct { int frames; DWORD since; double copy_ms, draw_ms; } g_stat;

static int show_frame(void *src)
{
    static void *cached_src;
    static IDirectDrawSurface7 *s7;
    static LARGE_INTEGER freq;
    LARGE_INTEGER t0, t1, t2;
    RECT cr;
    DWORD ms = GetTickCount();

    GetClientRect(g_present_hwnd, &cr);
    if (cr.right <= 0 || cr.bottom <= 0) return 1;   /* minimised: nothing to show */
    if (!P.dev) {
        if (!present_init(g_present_hwnd, cr.right, cr.bottom)) return 0;
        QueryPerformanceFrequency(&freq);
        g_stat.since = ms;
    }
    if (cr.right != P.out_w || cr.bottom != P.out_h) present_resize(cr.right, cr.bottom);
    if (!P.back) return 0;

    if (src != cached_src) {
        if (s7) { IDirectDrawSurface7_Release(s7); s7 = NULL; }
        cached_src = src;
        if (FAILED(IUnknown_QueryInterface((IUnknown*)src, &IID_IDirectDrawSurface7, (void**)&s7))) s7 = NULL;
        logf_("present: picture surface %p%s", src, s7 ? "" : " (no IDirectDrawSurface7)");
    }
    if (!s7) return 0;

    QueryPerformanceCounter(&t0);
    if (!grab(s7)) return 0;
    QueryPerformanceCounter(&t1);
    draw_frame();
    IDXGISwapChain_Present(P.sc, cfg.vsync ? 1 : 0, 0);
    QueryPerformanceCounter(&t2);

    g_stat.frames++;
    g_stat.copy_ms += (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
    g_stat.draw_ms += (t2.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
    if (ms - g_stat.since >= 10000) {
        logf_("present: %.1f frames/s, copy %.2f ms, draw+wait %.2f ms per frame",
              g_stat.frames * 1000.0 / (ms - g_stat.since), g_stat.copy_ms / g_stat.frames, g_stat.draw_ms / g_stat.frames);
        g_stat.frames = 0; g_stat.copy_ms = g_stat.draw_ms = 0; g_stat.since = ms;
    }
    return 1;
}

/* ---------- the game's "is the mouse in the window" check ----------
 *
 * Every frame the game asks whether the real cursor is inside its window:
 *     GetCursorPos, WindowFromPoint == window, and
 *     (0,0) <= cursor (client) < (DDInterface display width, height)
 * The display size is 800x600 in windowed mode, so in our large window the
 * cursor over the picture counts as outside: the game calls MouseExit, keeps
 * its mouse-in flag (app+0x4cc) at 0, the widget manager has no widget under
 * the mouse and the board ignores clicks (no shot). Menus and aiming still
 * work, which hid it.
 *
 * Deluxe 1.01, 0x52cafc: the code that loads the far corner of that area
 *     mov eax,[ebx+0x36c]; mov ecx,[eax+0xa0]; mov [ebp-0x24],ecx;
 *     mov edx,[eax+0xa4]; lea eax,[ebp-0x24]      (24 bytes, esi = window)
 * is replaced by a call that puts the client size there instead. The code
 * after it (ClientToScreen, the compare) is unchanged. Patched only when the
 * bytes are exactly these, from the game's main thread (inside its Blt). */

#define MOUSE_AREA_RVA 0x12cafc
static const BYTE mouse_area_orig[24] = {
    0x8b, 0x83, 0x6c, 0x03, 0x00, 0x00,   /* mov eax,[ebx+0x36c] */
    0x8b, 0x88, 0xa0, 0x00, 0x00, 0x00,   /* mov ecx,[eax+0xa0]  */
    0x89, 0x4d, 0xdc,                     /* mov [ebp-0x24],ecx  */
    0x8b, 0x90, 0xa4, 0x00, 0x00, 0x00,   /* mov edx,[eax+0xa4]  */
    0x8d, 0x45, 0xdc,                     /* lea eax,[ebp-0x24]  */
};
static int g_mouse_area_done;

static void WINAPI mouse_area_corner(HWND h, POINT *p)
{
    RECT r;
    if (!GetClientRect(h, &r)) r.right = cfg.game_w, r.bottom = cfg.game_h;
    p->x = r.right;
    p->y = r.bottom;
}

static void patch_mouse_area(void)
{
    BYTE *at = (BYTE*)GetModuleHandleA(NULL) + MOUSE_AREA_RVA, code[24];
    DWORD old, fn = (DWORD)(UINT_PTR)mouse_area_corner;
    int n = 0;
    g_mouse_area_done = 1;
    if (IsBadReadPtr(at, sizeof code) || memcmp(at, mouse_area_orig, sizeof code)) {
        logf_("present: unknown game version, the mouse-in-window check is left alone");
        return;
    }
    code[n++] = 0x8d; code[n++] = 0x45; code[n++] = 0xdc;          /* lea eax,[ebp-0x24] */
    code[n++] = 0x50;                                              /* push eax (POINT*)  */
    code[n++] = 0x56;                                              /* push esi (HWND)    */
    code[n++] = 0xb8; memcpy(code + n, &fn, 4); n += 4;            /* mov eax,helper     */
    code[n++] = 0xff; code[n++] = 0xd0;                            /* call eax           */
    code[n++] = 0x8b; code[n++] = 0x55; code[n++] = 0xe0;          /* mov edx,[ebp-0x20] */
    code[n++] = 0x8d; code[n++] = 0x45; code[n++] = 0xdc;          /* lea eax,[ebp-0x24] */
    while (n < (int)sizeof code) code[n++] = 0x90;
    if (!VirtualProtect(at, sizeof code, PAGE_EXECUTE_READWRITE, &old)) {
        logf_("present: cannot patch the mouse-in-window check (error %lu)", GetLastError());
        return;
    }
    memcpy(at, code, sizeof code);
    VirtualProtect(at, sizeof code, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, sizeof code);
    logf_("present: the game's mouse-in-window check now uses the whole window");
}

static HRESULT WINAPI hook_blt(void *self, RECT *dst, void *src, RECT *srcrect, DWORD flags, void *fx)
{
    if (!g_mouse_area_done) patch_mouse_area();   /* main thread: not inside the code being patched */
    if (src && (DWORD)(UINT_PTR)self == g_primary && !g_present_failed) {
        if (show_frame(src)) return DD_OK;
        g_present_failed = 1;
        logf_("present: off, the game shows its own picture from here on");
    }
    return g_orig_blt(self, dst, src, srcrect, flags, fx);
}

/* Called from the pad thread now and then: keeps track of the game's
   surfaces, installs the hook once, and keeps window and mouse in shape. */
static void present_tick(HWND h)
{
    DWORD surf[3] = { 0, 0, 0 };
    RECT cr;
    int x0, y0, x1, y1;
    if (!cfg.presenter || g_present_failed) return;
    if (find_surfaces(surf) < 1) return;
    g_present_hwnd = h;
    g_primary = surf[0];
    if (!g_orig_blt) {
        DWORD vt = 0, old;
        void **slot;
        if (!rd(surf[0], &vt, 4)) return;
        slot = (void**)(UINT_PTR)(vt + 5 * 4);
        if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
            logf_("present: cannot patch the surface vtable (error %lu)", GetLastError());
            g_present_failed = 1;
            return;
        }
        g_orig_blt = (Blt_t)*slot;
        *slot = (void*)hook_blt;
        VirtualProtect(slot, 4, old, &old);
        logf_("present: took over Blt of the game's surfaces (primary %08lx)", surf[0]);
    }
    if (P.dev && cfg.vsync && g_pacing_done >= 0) {
        /* Frame pacing. SexyAppBase (Deluxe 1.01):
             app+0x344 mIsPhysWindowed, app+0x5b8 mVSyncUpdates,
             app+0x5c8 mWaitForVSync  (registry "WaitForVSync", saved on exit),
             app+0x5c9 mSoftVSyncWait (always 1).
           In windowed mode with mWaitForVSync=1 and mSoftVSyncWait=1 the game
           sleeps after drawing until 10 ms have passed (0x530eab). With
           mWaitForVSync=0 its Process loop paces itself with Sleep(), one
           picture per update, and lands on 90-100 frames/s. With
           mWaitForVSync=1 and mSoftVSyncWait=0 it neither sleeps nor waits,
           and our Present(1) sets the pace: measured 140 frames/s on 144 Hz
           with the game clock still at 100.0 updates/s.
           The game's screen-mode switch (0x405e70) sets mWaitForVSync to 0 in
           windowed mode and the value is saved to the registry on exit, so it
           differs between sessions: set both here, and again if the game
           changes them back. Only when they hold 0/1 as expected. */
        BYTE b[3] = { 0, 0, 0 }, want[2] = { 1, 0 };
        SIZE_T put;
        if (rd(g_app + 0x5c8, b, 2) && rd(g_app + 0x344, b + 2, 1) && b[2] == 1 && b[0] <= 1 && b[1] <= 1) {
            if ((b[0] != 1 || b[1] != 0) &&
                WriteProcessMemory(g_proc, (LPVOID)(UINT_PTR)(g_app + 0x5c8), want, 2, &put)) {
                logf_("present: the game's own frame wait is off, the screen refresh sets the pace "
                      "(WaitForVSync was %d, SoftVSyncWait %d)", b[0], b[1]);
                if (++g_pacing_done > 20) {
                    logf_("present: the game keeps switching its frame wait back, giving up");
                    g_pacing_done = -1;
                }
            }
        } else if (!g_pacing_done) {
            logf_("present: left the game's own frame wait alone (flags %d %d, windowed %d)", b[0], b[1], b[2]);
            g_pacing_done = -1;
        }
    }
    fit_window(h);
    GetClientRect(h, &cr);
    if (cr.right > 0 && cr.bottom > 0) {
        fit_picture(cr.right, cr.bottom, &x0, &y0, &x1, &y1);
        set_mouse_rect(x0, y0, x1, y1);
    }
}