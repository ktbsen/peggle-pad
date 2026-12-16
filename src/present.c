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
   three pointers in a row with the same vtable inside ddraw.dll: primary,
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
    /* Three pointers in a row with one and the same ddraw vtable. Under Wine
       the DirectDraw and Direct3D objects just before them (+0x58, +0x5c)
       have their vtables in ddraw.dll too; on Windows Steam's overlay wraps
       those two, so a plain "first three" happened to work there. */
    for (int i = 0; i + 2 < (int)(sizeof buf / 4); i++) {
        DWORD vt[3] = { 0, 0, 0 };
        int ok = 1;
        for (int j = 0; j < 3 && ok; j++)
            ok = buf[i + j] >= 0x10000 && !(buf[i + j] & 3) && rd(buf[i + j], &vt[j], 4) &&
                 vt[j] >= lo && vt[j] < hi && vt[j] == vt[0];
        if (ok) {
            for (int j = 0; j < 3; j++) out[n++] = buf[i + j];
            return n;
        }
    }
    return 0;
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
"  return float4(c, 1); }\n"
/* controller UI, drawn over the finished frame with premultiplied alpha */
"cbuffer O : register(b1) {\n"
"  float4 o_box;  /* ring: centre x y, half size x y (output pixels) */\n"
"  float4 o_par;  /* ring: corner radius, half line width, glow radius, overall alpha */\n"
"  float4 o_fx;   /* ring: glow strength (pulse), light inside */\n"
"  float4 o_dst;  /* hints: x y w h of the texture on the output */\n"
"};\n"
"Texture2D t2 : register(t2);\n"
"float sdrr(float2 p, float2 h, float r) {\n"
"  float2 q = abs(p) - h + r; return length(max(q, 0)) + min(max(q.x, q.y), 0) - r; }\n"
/* The ring, back to front (premultiplied): a warm glow outside, a dark band
   hugging both sides of the line (so that it reads on gold, yellow and
   white buttons as well as on dark ones), the light line itself, and a
   little light added inside. */
"float4 ps_ring(V i) : SV_Target {\n"
"  float d = sdrr(i.p.xy - o_box.xy, o_box.zw, o_par.x);\n"
"  float w = o_par.y, g = o_par.z;\n"
"  float core = saturate(w - abs(d) + 0.5);\n"
"  float go = max(d - w, 0) / g;\n"
"  float glow = d > w ? 0.85 * exp(-go * go) * o_fx.x : 0;\n"
"  float e = max(abs(d) - w, 0) / (1.25 * w);\n"
"  float band = 0.66 * exp(-e * e) * (1 - core);\n"
"  float3 c = float3(1.0, 0.80, 0.36) * glow; float a = glow;\n"
"  c *= 1 - band; a = band + a * (1 - band);\n"
"  c = float3(1.0, 0.97, 0.88) * core + c * (1 - core); a = core + a * (1 - core);\n"
"  if (d < -w) c += o_fx.y * saturate((-d - w) / (3 * w));\n"
"  return float4(c, a) * o_par.w; }\n"
"float4 ps_hud(V i) : SV_Target {\n"
"  return t2.Sample(lin, (i.p.xy - o_dst.xy) / o_dst.zw) * o_par.w; }\n";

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
    ID3D11PixelShader *ps_copy, *ps_blur, *ps_final, *ps_ring, *ps_hud;
    ID3D11SamplerState *samp;
    ID3D11Buffer *cb, *cb_ui;
    ID3D11BlendState *blend;   /* premultiplied alpha, for the controller UI */
    ID3D11Query *q_dis[4], *q_a[4], *q_b[4];   /* GPU time of the controller UI */
    int q_i;
    int out_w, out_h;
    int rebuilds;      /* device rebuilds in a row that did not get to a picture */
} P;

static void hud_release(void);   /* the hint texture (below) */

#define RELEASE(p) do { if (p) { IUnknown_Release((IUnknown*)(p)); (p) = NULL; } } while (0)

/* Lets go of the device and everything made on it (main thread). The next
   picture builds it all again: after a lost device (driver reset, display
   sleep, GPU change) or a failed resize. */
static void present_release(void)
{
    if (P.ctx) { ID3D11DeviceContext_ClearState(P.ctx); ID3D11DeviceContext_Flush(P.ctx); }
    hud_release();
    for (int i = 0; i < 4; i++) { RELEASE(P.q_dis[i]); RELEASE(P.q_a[i]); RELEASE(P.q_b[i]); }
    for (int i = 0; i < 2; i++) { RELEASE(P.blur_srv[i]); RELEASE(P.blur_rtv[i]); RELEASE(P.blur_tex[i]); }
    RELEASE(P.blend); RELEASE(P.cb); RELEASE(P.cb_ui); RELEASE(P.samp);
    RELEASE(P.vs); RELEASE(P.ps_copy); RELEASE(P.ps_blur); RELEASE(P.ps_final); RELEASE(P.ps_ring); RELEASE(P.ps_hud);
    RELEASE(P.game_srv); RELEASE(P.game_tex); RELEASE(P.back);
    if (P.sc) {
        ULONG left = IDXGISwapChain_Release(P.sc);
        P.sc = NULL;
        if (left) logf_("present: the swap chain still has %lu other users after release", left);
    }
    RELEASE(P.ctx);
    if (P.dev) {
        ULONG left = ID3D11Device_Release(P.dev);
        P.dev = NULL;
        if (left) logf_("present: the device still has %lu other users after release", left);
    }
    P.out_w = P.out_h = 0; P.q_i = 0;
}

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

    if (cfg.debug_no_d3d) { logf_("present: [debug] NoD3D11=1, acting as if Direct3D 11 were missing"); return 0; }
    {
        static int failed;
        if (P.rebuilds && failed < cfg.debug_rebuild_fails) {
            failed++;
            logf_("present: [debug] RebuildFails, this rebuild fails (%d of %d)", failed, cfg.debug_rebuild_fails);
            return 0;
        }
    }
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
    if (SUCCEEDED(hr) && (b = compile(comp, "ps_ring", "ps_4_0"))) {
        hr = ID3D11Device_CreatePixelShader(P.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &P.ps_ring);
        ID3D10Blob_Release(b);
    }
    if (SUCCEEDED(hr) && (b = compile(comp, "ps_hud", "ps_4_0"))) {
        hr = ID3D11Device_CreatePixelShader(P.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &P.ps_hud);
        ID3D10Blob_Release(b);
    }
    if (FAILED(hr) || !P.vs || !P.ps_copy || !P.ps_blur || !P.ps_final) { logf_("present: cannot create shaders (%08lx)", hr); return 0; }
    {
        D3D11_BLEND_DESC bl;
        ZeroMemory(&bl, sizeof bl);
        bl.RenderTarget[0].BlendEnable = TRUE;
        bl.RenderTarget[0].SrcBlend = bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bl.RenderTarget[0].DestBlend = bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bl.RenderTarget[0].BlendOp = bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(ID3D11Device_CreateBlendState(P.dev, &bl, &P.blend))) P.blend = NULL;
        if (!P.ps_ring || !P.ps_hud || !P.blend) logf_("present: no controller UI in the picture (shader or blend state failed)");
    }
    for (int i = 0; i < 4; i++) {
        D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
        ID3D11Device_CreateQuery(P.dev, &qd, &P.q_dis[i]);
        qd.Query = D3D11_QUERY_TIMESTAMP;
        ID3D11Device_CreateQuery(P.dev, &qd, &P.q_a[i]);
        ID3D11Device_CreateQuery(P.dev, &qd, &P.q_b[i]);
    }

    ZeroMemory(&smp, sizeof smp);
    smp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    smp.MaxLOD = D3D11_FLOAT32_MAX;
    hr = ID3D11Device_CreateSamplerState(P.dev, &smp, &P.samp);
    ZeroMemory(&bd, sizeof bd);
    bd.ByteWidth = 48; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateBuffer(P.dev, &bd, NULL, &P.cb);
    bd.ByteWidth = 64;
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateBuffer(P.dev, &bd, NULL, &P.cb_ui);
    if (FAILED(hr)) { logf_("present: cannot create state (%08lx)", hr); return 0; }
    logf_("present: Direct3D 11 ready, output %dx%d", w, ht);
    return 1;
}

static int present_resize(int w, int ht)
{
    HRESULT hr;
    if (P.back) { ID3D11RenderTargetView_Release(P.back); P.back = NULL; }
    ID3D11DeviceContext_ClearState(P.ctx);
    ID3D11DeviceContext_Flush(P.ctx);
    hr = IDXGISwapChain_ResizeBuffers(P.sc, 0, w, ht, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr) || !make_backbuffer_view()) {
        logf_("present: resize to %dx%d failed (%08lx)", w, ht, hr);
        return 0;
    }
    P.out_w = w; P.out_h = ht;
    logf_("present: output is now %dx%d", w, ht);
    return 1;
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

static struct { int frames, gpu_n, repaints; DWORD since; double copy_ms, draw_ms, cpu_ms, gpu_ms, gpu_max; } g_stat;

/* ---------- controller UI in our own picture ----------
 *
 * The pad thread decides what is selected and which hints apply, and puts
 * that in g_hud (under g_ov_lock). draw_frame, on the game's main thread,
 * copies it and draws:
 *   - a soft, glowing rounded outline around the selected widget, gliding
 *     from button to button and pulsing slowly (a pixel shader, so it is
 *     sharp at any output size),
 *   - the button hints: round Xbox glyphs with short labels, rendered on the
 *     CPU (GDI text, our own antialiased shapes) into a texture that is only
 *     rebuilt when its content or the output size changes.
 */

#define HUD_SS 3                  /* text supersampling */
#define GL_A 0
#define GL_B 1
#define GL_X 2
#define GL_Y 3
#define GL_DPAD 4
#define GL_LSTICK 5
#define GL_LT 6
#define GL_START 7
#define GL_LBRB 8
#define HUD_GAME 0x100            /* hint sets: HUD_GAME, or HUD_MENU | HB_ flags */
#define HUD_MENU 0x200

typedef struct { int glyph; const char *label; } HUDITEM;

/* the hints for a hint set; returns how many */
static int hud_items(int kind, HUDITEM *it)
{
    int n = 0;
#define ADD(g, s) (it[n].glyph = (g), it[n].label = (s), n++)
#define T(en, no) (cfg.norwegian ? (no) : (en))
    if (kind & HUD_GAME) {
        ADD(GL_LSTICK, T("Aim", "Sikt")); ADD(GL_A, T("Shoot", "Skyt")); ADD(GL_X, T("Fast", "Hurtig"));
        ADD(GL_LT, T("Fine aim", "Finsikt")); ADD(GL_LBRB, T("Small steps", "Sm\xe5 steg")); ADD(GL_START, "Pause");
    } else if (kind & HB_EDIT) {
        ADD(GL_DPAD, T("Up/down: letter", "Opp/ned: bokstav"));
        ADD(GL_DPAD, T("Right: add, left: delete", "H\xf8yre: ny, venstre: slett"));
        ADD(GL_A, T("Done", "Ferdig"));
        if (kind & HB_BACK) ADD(GL_B, T("Cancel", "Avbryt"));
    } else {
        ADD(GL_DPAD, T("Move", "Flytt")); ADD(GL_A, T("Select", "Velg"));
        if (kind & HB_PAGER) ADD(GL_LBRB, T("Page", "Bla"));
        if (kind & HB_BACK) ADD(GL_B, T("Back", "Tilbake"));
        if (kind & HB_MENU) ADD(GL_START, T("Menu", "Meny"));
    }
#undef T
#undef ADD
    return n;
}

static struct {
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv;
    int kind, out_w, out_h, px0, py0, px1, py1;   /* what the texture was built for */
    int x, y, w, h;                               /* where it goes on the output */
    int column;                                   /* 1 = in the side area, 0 = inside the picture */
    float u;                                      /* scale it was built at */
    int spot;                                     /* inside the picture: where it is now (hud_place), -1 = not yet */
} H = { .spot = -1 };

static void hud_release(void)
{
    RELEASE(H.srv);
    RELEASE(H.tex);
    H.kind = 0; H.out_w = H.out_h = 0;
}

/* Inside the picture (no side areas, e.g. a 4:3 screen) the row of hints
   covers part of the game. It goes to whichever of six places along the top
   and bottom edges covers the fewest of the screen's buttons (bottom centre
   first, where the frame has least going on), so the game's Menu/Quit
   buttons in the corners stay free. tr: the buttons, n of them. */
static void hud_place(int x0, int y0, int x1, int y1, const short (*tr)[4], int n, int gameplay)
{
    static const int order[6] = { 1, 4, 0, 2, 3, 5 };   /* bottom: 0 left 1 centre 2 right; top: 3 4 5 */
    float sh = 12 * H.u, m = 8 * H.u, s = (float)(x1 - x0) / cfg.game_w;
    float pw = H.w - 2 * sh, ph = H.h - 2 * sh;          /* the visible panel */
    double best = 1e30, cov[6];
    int spot = 1;
    for (int k = 0; k < 6; k++) {
        int c = order[k];
        float px = c % 3 == 0 ? x0 + m : c % 3 == 1 ? (x0 + x1 - pw) / 2 : x1 - m - pw;
        float py = c < 3 ? y1 - m - ph : y0 + m;
        double cover = 0;
        for (int i = 0; i < n; i++) {
            float bx0 = x0 + tr[i][0] * s, by0 = y0 + tr[i][1] * s;
            float bx1 = bx0 + tr[i][2] * s, by1 = by0 + tr[i][3] * s;
            float ox = fminf(px + pw, bx1) - fmaxf(px, bx0), oy = fminf(py + ph, by1) - fmaxf(py, by0);
            if (ox > 0 && oy > 0) cover += (double)ox * oy;
        }
        /* in a level the top edge has the score and the stage: keep to the bottom */
        if (gameplay && c >= 3) cover += 1e12;
        cov[c] = cover;
        if (cover < best - 1) { best = cover; spot = c; }
    }
    /* stay where it was unless the new place is clearly better (the screens
       before and after often differ by a pixel or two of some button) */
    if (H.spot >= 0 && H.spot < 6 && spot != H.spot && cov[H.spot] <= best * 1.25 + 0.03 * pw * ph) spot = H.spot;
    if (spot != H.spot) logf_("present: button hints moved inside the picture to the %s %s", spot < 3 ? "bottom" : "top",
                              spot % 3 == 0 ? "left" : spot % 3 == 1 ? "centre" : "right");
    H.spot = spot;
    H.x = (int)((spot % 3 == 0 ? x0 + m : spot % 3 == 1 ? (x0 + x1 - pw) / 2 : x1 - m - pw) - sh);
    H.y = (int)((spot < 3 ? y1 - m - ph : y0 + m) - sh);
}

/* animation state, main thread only */
static struct {
    double t_prev;
    float ring_a, hint_a;          /* current alpha 0..1 */
    float cur[4], from[4], to[4];  /* ring rect in game coords: x y w h */
    double glide_t0;
    int have_ring;
    DWORD ptr;                     /* the widget the ring is on */
    float last[4];                 /* where its ring rect was last frame */
    double still_t;                /* since when it has not moved */
    unsigned scr_id, scr_pos;      /* the screen's buttons: which (sizes), and where */
    double scr_still_t;            /* since when none of them has moved */
    int wait;                      /* 1 = new screen: no ring until its buttons stop moving */
    double wait_t0, pop_t0;        /* when the wait began; when the ring last appeared */
    DWORD dw_ptr, dw_vt;           /* the widget the ring is drawn on (followed while fading out) */
    int dw_ww, dw_wh, dw_dx, dw_dy;
    float dw_last[2];
    unsigned hp_id;                /* hints inside the picture: the screen their place was decided for */
    int hp_done;                   /* 1 = placed for hp_id */
} A;

/* Where a widget is right now, in game coordinates (main thread, every
   frame): its own position plus its parents'. 0 if it is no longer the
   widget we were told about (other vtable or size, or hidden). Reading the
   live position lets the ring sit on a button while it slides in. */
static int live_widget_pos(DWORD w, DWORD vt, int ww, int wh, int *x, int *y)
{
    BYTE d[0x58];
    DWORD p = w, parent, v = 0;
    int ax = 0, ay = 0, r[4];
    if (!w || !g_wm || !rd(w, &v, 4) || v != vt) return 0;
    for (int i = 0; i < 10; i++) {
        if (!rd(p, d, sizeof d)) return 0;
        memcpy(r, d + 0x30, sizeof r);
        memcpy(&parent, d + 0x14, 4);
        if (p == w && (r[2] != ww || r[3] != wh || !d[0x54])) return 0;
        ax += r[0]; ay += r[1];
        if (!parent || parent == g_wm) { *x = ax; *y = ay; return 1; }
        p = parent;
    }
    return 0;
}

/* --- a premultiplied float RGBA canvas --- */
static float *cv;
static int cw, chh;

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void cv_over(int x, int y, float r, float g, float b, float a)
{
    float *p, k;
    if (x < 0 || y < 0 || x >= cw || y >= chh || a <= 0) return;
    p = cv + ((size_t)y * cw + x) * 4;
    k = 1 - a;
    p[0] = r * a + p[0] * k; p[1] = g * a + p[1] * k; p[2] = b * a + p[2] * k; p[3] = a + p[3] * k;
}

static float sd_rrect(float px, float py, float cx, float cy, float hx, float hy, float r)
{
    float qx = fabsf(px - cx) - hx + r, qy = fabsf(py - cy) - hy + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

/* Fills a rounded rect (a circle when hx = hy = r). soft > 1 blurs the edge.
   grad: the top is that much lighter, the bottom that much darker. */
static void fill_rr(float cx, float cy, float hx, float hy, float r, float soft,
                    float cr, float cg, float cb, float ca, float grad)
{
    int xa = (int)floorf(cx - hx - soft - 1), xb = (int)ceilf(cx + hx + soft + 1);
    int ya = (int)floorf(cy - hy - soft - 1), yb = (int)ceilf(cy + hy + soft + 1);
    if (soft < 1) soft = 1;
    for (int y = ya; y <= yb; y++) {
        float py = y + 0.5f, t = clamp01((py - (cy - hy)) / (2 * hy));
        float k = 1 + grad * (1 - 2 * t);
        for (int x = xa; x <= xb; x++) {
            float d = sd_rrect(x + 0.5f, py, cx, cy, hx, hy, r);
            float a = clamp01(0.5f - d / soft);
            if (a > 0) cv_over(x, y, clamp01(cr * k), clamp01(cg * k), clamp01(cb * k), a * ca);
        }
    }
}

/* a ring (outline) of a circle */
static void ring_circle(float cx, float cy, float r, float w, float cr, float cg, float cb, float ca)
{
    int xa = (int)(cx - r - w - 2), xb = (int)(cx + r + w + 2), ya = (int)(cy - r - w - 2), yb = (int)(cy + r + w + 2);
    for (int y = ya; y <= yb; y++)
        for (int x = xa; x <= xb; x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float d = fabsf(sqrtf(dx * dx + dy * dy) - r);
            float a = clamp01(w / 2 - d + 0.5f);
            if (a > 0) cv_over(x, y, cr, cg, cb, a * ca);
        }
}

/* paints a coverage map (0..1 per pixel) in one colour, shifted by dx,dy */
static void paint_cov(const float *cov, int dx, int dy, float cr, float cg, float cb, float ca)
{
    for (int y = 0; y < chh; y++)
        for (int x = 0; x < cw; x++) {
            int sx = x - dx, sy = y - dy;
            if (sx < 0 || sy < 0 || sx >= cw || sy >= chh) continue;
            if (cov[(size_t)sy * cw + sx] > 0) cv_over(x, y, cr, cg, cb, cov[(size_t)sy * cw + sx] * ca);
        }
}

static void box_blur(float *m, int w, int h, int r)
{
    float *tmp = (float*)malloc((size_t)w * h * sizeof(float));
    if (!tmp || r < 1) { free(tmp); return; }
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float s = 0;
                for (int k = -r; k <= r; k++) { int xx = x + k; if (xx >= 0 && xx < w) s += m[(size_t)y * w + xx]; }
                tmp[(size_t)y * w + x] = s / (2 * r + 1);
            }
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                float s = 0;
                for (int k = -r; k <= r; k++) { int yy = y + k; if (yy >= 0 && yy < h) s += tmp[(size_t)yy * w + x]; }
                m[(size_t)y * w + x] = s / (2 * r + 1);
            }
    }
    free(tmp);
}

/* --- text, rendered by GDI in white on black at HUD_SS times the size --- */
static HDC tdc;
static HBITMAP tbmp;
static DWORD *tbits;

static int text_begin(void)
{
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = cw * HUD_SS; bi.bmiHeader.biHeight = -chh * HUD_SS;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    tdc = CreateCompatibleDC(NULL);
    tbmp = tdc ? CreateDIBSection(tdc, &bi, DIB_RGB_COLORS, (void**)&tbits, NULL, 0) : NULL;
    if (!tbmp) { if (tdc) DeleteDC(tdc); tdc = NULL; return 0; }
    SelectObject(tdc, tbmp);
    SetBkMode(tdc, TRANSPARENT);
    SetTextColor(tdc, RGB(255, 255, 255));
    ZeroMemory(tbits, (size_t)cw * chh * HUD_SS * HUD_SS * 4);
    return 1;
}

static HFONT hud_font(float size, int bold)
{
    return CreateFontA(-(int)(size * HUD_SS + 0.5f), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                       bold ? "Segoe UI" : "Segoe UI Semibold");
}

/* width of a text in canvas pixels (works before text_begin too) */
static float text_width(const char *s, float size, int bold)
{
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = hud_font(size, bold);
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32A(dc, s, lstrlenA(s), &sz);
    SelectObject(dc, of); DeleteObject(f); DeleteDC(dc);
    return (float)sz.cx / HUD_SS;
}

/* draws s with its capitals centred on cy; x is the left edge, or the centre */
static void text_put(const char *s, float x, float cy, float size, int bold, int centre)
{
    HFONT f = hud_font(size, bold);
    HGDIOBJ of = SelectObject(tdc, f);
    TEXTMETRICA tm;
    SIZE sz;
    float em, top;
    GetTextMetricsA(tdc, &tm);
    GetTextExtentPoint32A(tdc, s, lstrlenA(s), &sz);
    em = (float)(tm.tmHeight - tm.tmInternalLeading);
    top = cy * HUD_SS - tm.tmAscent + 0.35f * em;   /* Segoe UI capitals are about 0.7 em */
    TextOutA(tdc, (int)(x * HUD_SS - (centre ? sz.cx / 2.0f : 0) + 0.5f), (int)(top + 0.5f), s, lstrlenA(s));
    SelectObject(tdc, of);
    DeleteObject(f);
}

/* downsamples what was drawn into a coverage map and clears the text bitmap */
static void text_take(float *cov)
{
    GdiFlush();
    for (int y = 0; y < chh; y++)
        for (int x = 0; x < cw; x++) {
            unsigned s = 0;
            for (int j = 0; j < HUD_SS; j++)
                for (int i = 0; i < HUD_SS; i++)
                    s += (tbits[((size_t)(y * HUD_SS + j)) * cw * HUD_SS + x * HUD_SS + i] >> 8) & 0xff;
            cov[(size_t)y * cw + x] = s / (255.0f * HUD_SS * HUD_SS);
        }
    ZeroMemory(tbits, (size_t)cw * chh * HUD_SS * HUD_SS * 4);
}

static void text_end(void)
{
    if (tdc) DeleteDC(tdc);
    if (tbmp) DeleteObject(tbmp);
    tdc = NULL; tbmp = NULL; tbits = NULL;
}

/* glyph width in canvas pixels, for a glyph of radius R */
static float glyph_w(int g, float R) { return g == GL_LT ? 2.5f * R : g == GL_LBRB ? 3.9f * R : 2 * R; }

/* Paints one glyph centred on cx,cy. Letters are put into the text bitmap
   (white), the caller paints them afterwards with letter_ink. */
static void glyph_paint(int g, float cx, float cy, float R, float u)
{
    static const float col[4][3] = {
        { 0.36f, 0.73f, 0.25f },   /* A green */
        { 0.89f, 0.25f, 0.21f },   /* B red */
        { 0.18f, 0.50f, 0.91f },   /* X blue */
        { 0.98f, 0.76f, 0.13f },   /* Y yellow */
    };
    const float nr = 0.93f, ng = 0.93f, nb = 0.95f;   /* neutral: light grey */
    const float ink = 0.16f;                          /* dark symbol on light grey */
    float hw = glyph_w(g, R) / 2;
    float r = (g == GL_LT || g == GL_LBRB) ? R * 0.62f : R;
    /* soft drop shadow */
    fill_rr(cx, cy + 0.10f * R, hw, R, r, 0.35f * R, 0, 0, 0, 0.45f, 0);
    if (g <= GL_Y) {
        fill_rr(cx, cy, hw, R, r, 1, col[g][0], col[g][1], col[g][2], 1, 0.10f);
        /* a faint darker rim gives the edge some definition on bright backgrounds */
        ring_circle(cx, cy, R - 0.5f * u, 1.0f * u, col[g][0] * 0.6f, col[g][1] * 0.6f, col[g][2] * 0.6f, 0.35f);
        text_put(g == GL_A ? "A" : g == GL_B ? "B" : g == GL_X ? "X" : "Y", cx, cy, 1.18f * R, 1, 1);
        return;
    }
    fill_rr(cx, cy, hw, R, r, 1, nr, ng, nb, 1, 0.06f);
    if (g == GL_DPAD) {
        float a = 0.19f * R, l = 0.62f * R;
        fill_rr(cx, cy, a, l, 0.35f * a, 1, ink, ink, ink + 0.02f, 1, 0);
        fill_rr(cx, cy, l, a, 0.35f * a, 1, ink, ink, ink + 0.02f, 1, 0);
    } else if (g == GL_START) {
        float bw = 0.50f * R, bh = 0.075f * R;
        for (int k = -1; k <= 1; k++) fill_rr(cx, cy + k * 0.30f * R, bw, bh, bh, 1, ink, ink, ink + 0.02f, 1, 0);
    } else if (g == GL_LSTICK) {
        ring_circle(cx, cy, 0.74f * R, 0.11f * R, ink, ink, ink + 0.02f, 0.55f);
        text_put("L", cx, cy, 1.05f * R, 1, 1);
    } else if (g == GL_LT) {
        text_put("LT", cx, cy, 0.98f * R, 1, 1);
    } else if (g == GL_LBRB) {
        text_put("LB  RB", cx, cy, 0.92f * R, 1, 1);
        fill_rr(cx, cy, 0.05f * R, 0.55f * R, 0.04f * R, 1, ink, ink, ink + 0.02f, 0.45f, 0);
    }
}

/* which glyphs want a dark letter (on light grey or yellow) */
static int glyph_dark_letter(int g) { return g == GL_Y || g >= GL_DPAD; }

/* Builds the hint texture for one set of hints. column = 1: stacked rows
   (for the side area), 0: one row (inside the picture). u = scale. */
static int hud_build(int kind, int column, float u)
{
    HUDITEM it[8];
    int n = hud_items(kind, it);
    float R = 15 * u, rowh = 46 * u, gap = 11 * u, lab = 23 * u, padx = 18 * u, pady = 12 * u, sh = 12 * u;
    float spacing = 26 * u, gcol = 0, lw[8], total = 0, W, Hh;
    float *cov_lab = NULL, *cov_let = NULL;
    BYTE *px = NULL;
    D3D11_TEXTURE2D_DESC td;
    D3D11_SUBRESOURCE_DATA sd;
    HRESULT hr;

    for (int i = 0; i < n; i++) {
        lw[i] = text_width(it[i].label, lab, 0);
        if (glyph_w(it[i].glyph, R) > gcol) gcol = glyph_w(it[i].glyph, R);
        total += glyph_w(it[i].glyph, R) + gap + lw[i] + (i ? spacing : 0);
    }
    if (column) {
        float lmax = 0;
        for (int i = 0; i < n; i++) if (lw[i] > lmax) lmax = lw[i];
        W = 2 * sh + 2 * padx + gcol + gap + lmax;
        Hh = 2 * sh + 2 * pady + n * rowh;
    } else {
        W = 2 * sh + 2 * padx + total;
        Hh = 2 * sh + 2 * pady + rowh;
    }
    cw = (int)ceilf(W); chh = (int)ceilf(Hh);
    cv = (float*)calloc((size_t)cw * chh * 4, sizeof(float));
    cov_lab = (float*)calloc((size_t)cw * chh, sizeof(float));
    cov_let = (float*)calloc((size_t)cw * chh, sizeof(float));
    px = (BYTE*)malloc((size_t)cw * chh * 4);
    if (!cv || !cov_lab || !cov_let || !px || !text_begin()) {
        free(cv); free(cov_lab); free(cov_let); free(px); cv = NULL;
        return 0;
    }

    /* a very light backing, a little stronger inside the picture */
    fill_rr(W / 2, Hh / 2, W / 2 - sh, Hh / 2 - sh, column ? 22 * u : (Hh / 2 - sh), 1.5f * u,
            0.03f, 0.03f, 0.06f, column ? 0.20f : 0.42f, 0);

    /* labels: first their coverage, for the shadow */
    {
        float x = sh + padx;
        for (int i = 0; i < n; i++) {
            float cy = column ? sh + pady + rowh * (i + 0.5f) : Hh / 2;
            float lx = column ? sh + padx + gcol + gap : x + glyph_w(it[i].glyph, R) + gap;
            text_put(it[i].label, lx, cy, lab, 0, 0);
            x += glyph_w(it[i].glyph, R) + gap + lw[i] + spacing;
        }
        text_take(cov_lab);
    }
    {
        /* soft shadow under the labels */
        float *sh_m = (float*)malloc((size_t)cw * chh * sizeof(float));
        if (sh_m) {
            memcpy(sh_m, cov_lab, (size_t)cw * chh * sizeof(float));
            box_blur(sh_m, cw, chh, (int)(1.6f * u + 0.5f));
            paint_cov(sh_m, 0, (int)(1.5f * u + 0.5f), 0, 0, 0, 0.85f);
            free(sh_m);
        }
    }
    /* glyphs; their letters go into the text bitmap and are painted after,
       light or dark depending on the glyph */
    for (int pass = 0; pass < 2; pass++) {
        float x = sh + padx;
        if (pass) text_take(cov_let);
        for (int i = 0; i < n; i++) {
            float cy = column ? sh + pady + rowh * (i + 0.5f) : Hh / 2;
            float gx = column ? sh + padx + gcol / 2 : x + glyph_w(it[i].glyph, R) / 2;
            if (!pass) glyph_paint(it[i].glyph, gx, cy, R, u);
            else {
                float hw = glyph_w(it[i].glyph, R) / 2 + 1;
                int dk = glyph_dark_letter(it[i].glyph);
                float ink = dk ? 0.16f : 1.0f;
                for (int y = (int)(cy - R - 1); y <= (int)(cy + R + 1); y++)
                    for (int xx = (int)(gx - hw); xx <= (int)(gx + hw); xx++)
                        if (y >= 0 && xx >= 0 && y < chh && xx < cw && cov_let[(size_t)y * cw + xx] > 0)
                            cv_over(xx, y, ink, ink, ink + (dk ? 0.02f : 0), cov_let[(size_t)y * cw + xx]);
            }
            x += glyph_w(it[i].glyph, R) + gap + lw[i] + spacing;
        }
    }
    /* the labels themselves */
    paint_cov(cov_lab, 0, 0, 1, 1, 1, 1);
    text_end();

    for (int i = 0; i < cw * chh; i++) {
        const float *p = cv + (size_t)i * 4;
        px[i * 4 + 0] = (BYTE)(clamp01(p[2]) * 255 + 0.5f);
        px[i * 4 + 1] = (BYTE)(clamp01(p[1]) * 255 + 0.5f);
        px[i * 4 + 2] = (BYTE)(clamp01(p[0]) * 255 + 0.5f);
        px[i * 4 + 3] = (BYTE)(clamp01(p[3]) * 255 + 0.5f);
    }
    if (H.srv) { ID3D11ShaderResourceView_Release(H.srv); H.srv = NULL; }
    if (H.tex) { ID3D11Texture2D_Release(H.tex); H.tex = NULL; }
    ZeroMemory(&td, sizeof td);
    td.Width = cw; td.Height = chh; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    sd.pSysMem = px; sd.SysMemPitch = cw * 4; sd.SysMemSlicePitch = 0;
    hr = ID3D11Device_CreateTexture2D(P.dev, &td, &sd, &H.tex);
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(P.dev, (ID3D11Resource*)H.tex, NULL, &H.srv);
    H.w = cw; H.h = chh;
    free(cv); free(cov_lab); free(cov_let); free(px); cv = NULL;
    return SUCCEEDED(hr);
}

/* Makes sure the hint texture fits the current hint set and output size, and
   knows where it goes. */
static void hud_layout(int kind, int x0, int y0, int x1, int y1)
{
    float u = P.out_h / 1080.0f * 1.15f, sh, margin;
    int column = 0;
    LARGE_INTEGER f, a, b;
    if (kind == H.kind && P.out_w == H.out_w && P.out_h == H.out_h && x0 == H.px0 && y0 == H.py0 &&
        x1 == H.px1 && y1 == H.py1 && H.srv) return;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    H.kind = kind; H.out_w = P.out_w; H.out_h = P.out_h; H.px0 = x0; H.py0 = y0; H.px1 = x1; H.py1 = y1;
    if (u < 0.55f) u = 0.55f;
    /* A column of hints in the side area when it fits there, if need be a
       little smaller; otherwise one small row inside the picture. */
    if (x0 > 0 && hud_build(kind, 1, u)) {
        float panel = H.w - 2 * 12 * u, room = x0 - 2 * fmaxf(10, 8 * u);
        if (panel <= room) column = 1;
        else if (panel * 0.72f <= room && hud_build(kind, 1, u * room / panel)) { u = u * room / panel; column = 1; }
    }
    if (!column) {
        u = 0.85f * (y1 - y0) / 1080.0f;   /* a compact row */
        if (u < 0.5f) u = 0.5f;
        if (!hud_build(kind, 0, u)) { logf_("present: cannot build the button hints"); return; }
    }
    H.column = column;
    H.u = u;
    sh = 12 * u;
    if (column) {
        float panel = H.w - 2 * sh;
        margin = fminf(44 * u, (x0 - panel) / 2);
        H.x = (int)(margin - sh);
        H.y = (int)(y1 - fmaxf(margin, 16 * u) - (H.h - sh));
    } else {
        /* placed by hud_place, away from the screen's buttons */
        H.x = (int)(x0 + 16 * u - sh);
        H.y = (int)(y1 - 16 * u - (H.h - sh));
    }
    QueryPerformanceCounter(&b);
    logf_("present: button hints %d built, %dx%d at %d,%d (%s), %.1f ms", kind, H.w, H.h, H.x, H.y,
          column ? "side area" : "in the picture", (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart);
}

static void ui_pass(int vx, int vy, int vw, int vh, ID3D11PixelShader *ps, ID3D11ShaderResourceView *srv, const float *c)
{
    D3D11_VIEWPORT vp;
    if (vx < 0) { vw += vx; vx = 0; }
    if (vy < 0) { vh += vy; vy = 0; }
    if (vx + vw > P.out_w) vw = P.out_w - vx;
    if (vy + vh > P.out_h) vh = P.out_h - vy;
    if (vw <= 0 || vh <= 0) return;
    vp.TopLeftX = (float)vx; vp.TopLeftY = (float)vy; vp.Width = (float)vw; vp.Height = (float)vh;
    vp.MinDepth = 0; vp.MaxDepth = 1;
    ID3D11DeviceContext_UpdateSubresource(P.ctx, (ID3D11Resource*)P.cb_ui, 0, NULL, c, 0, 0);
    ID3D11DeviceContext_RSSetViewports(P.ctx, 1, &vp);
    ID3D11DeviceContext_PSSetShader(P.ctx, ps, NULL, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(P.ctx, 1, 1, &P.cb_ui);
    ID3D11DeviceContext_PSSetShaderResources(P.ctx, 2, 1, &srv);
    ID3D11DeviceContext_Draw(P.ctx, 3, 0);
}

static float approach(float v, float target, float dt, float secs)
{
    float step = secs > 0 ? dt / secs : 1;
    if (v < target) { v += step; if (v > target) v = target; }
    else if (v > target) { v -= step; if (v < target) v = target; }
    return v;
}

/* draws the controller UI over the finished frame (main thread) */
static void draw_ui(int x0, int y0, int x1, int y1)
{
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    double t;
    float dt, c[16], s = (float)(x1 - x0) / cfg.game_w, u = P.out_h / 1080.0f;
    int hints_on, kind, want_ring, live, lx = 0, ly = 0;
    unsigned scr_id, scr_pos;
    float to[4];
    static struct {
        int active, gameplay, has_back, hints, ring, ntargets; int r[4]; DWORD last_input; short tr[MAX_TARGETS][4];
        DWORD ring_ptr, ring_vt; int ring_ww, ring_wh, ring_dx, ring_dy;
    } st;
    static int shown_kind, prev_off[2];
    static DWORD kind_since;
    ID3D11ShaderResourceView *none = NULL;

    if (!P.ps_ring || !P.ps_hud || !P.blend || !cfg.overlay) return;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    t = (double)now.QuadPart / freq.QuadPart;
    dt = A.t_prev ? (float)(t - A.t_prev) : 0;
    if (dt > 0.1f) dt = 0.1f;
    A.t_prev = t;

    EnterCriticalSection(&g_ov_lock);
    st.active = g_hud.active; st.gameplay = g_hud.gameplay; st.has_back = g_hud.has_back;
    st.ring = g_hud.ring; st.ntargets = g_hud.ntargets; st.last_input = g_hud.last_input;
    st.hints = g_hud.hints;
    st.r[0] = g_hud.rx; st.r[1] = g_hud.ry; st.r[2] = g_hud.rw; st.r[3] = g_hud.rh;
    memcpy(st.tr, g_hud.tr, sizeof st.tr);
    st.ring_ptr = g_hud.ring_ptr; st.ring_vt = g_hud.ring_vt; st.ring_ww = g_hud.ring_ww; st.ring_wh = g_hud.ring_wh;
    st.ring_dx = g_hud.ring_dx; st.ring_dy = g_hud.ring_dy;
    LeaveCriticalSection(&g_ov_lock);

    /* The screen's buttons: which ones (their sizes, which do not change
       while a dialog slides in) and where they are. A new screen gets no
       ring until its buttons have stopped moving, and its hints inside the
       picture get their place once, after that. */
    scr_id = 2166136261u ^ (unsigned)st.ntargets ^ (st.gameplay ? 0x5a5a : 0);
    scr_pos = 2166136261u;
    for (int i = 0; i < st.ntargets && i < MAX_TARGETS; i++) {
        scr_id = (scr_id ^ (unsigned)(st.tr[i][2] * 1021 + st.tr[i][3])) * 16777619u;
        scr_pos = (scr_pos ^ (unsigned)(st.tr[i][0] * 1021 + st.tr[i][1])) * 16777619u;
    }
    if (scr_pos != A.scr_pos) { A.scr_pos = scr_pos; A.scr_still_t = t; }
    if (scr_id != A.scr_id) {
        A.scr_id = scr_id; A.scr_still_t = t;
        if (!A.wait) { A.wait = 1; A.wait_t0 = t; }
    }

    /* the selected widget where it is in this very frame */
    to[0] = (float)st.r[0]; to[1] = (float)st.r[1]; to[2] = (float)st.r[2]; to[3] = (float)st.r[3];
    live = st.ring && live_widget_pos(st.ring_ptr, st.ring_vt, st.ring_ww, st.ring_wh, &lx, &ly);
    if (live) { to[0] = (float)(lx + st.ring_dx); to[1] = (float)(ly + st.ring_dy); }
    if (st.ring_ptr != A.ptr || memcmp(to, A.last, sizeof to)) A.still_t = t;
    if (A.wait && ((t - A.still_t >= 0.12 && t - A.scr_still_t >= 0.12) || t - A.wait_t0 > 1.5)) A.wait = 0;

    /* hints: while the controller is in use; in a level only for a while after the last input */
    kind = st.gameplay ? HUD_GAME : HUD_MENU | st.hints;
    if (kind != shown_kind) { shown_kind = kind; kind_since = GetTickCount(); }
    /* inside the picture they cover part of the game, so there they show for
       a while after the last input or after the screen changed, in menus too */
    hints_on = st.active && (st.gameplay || (H.srv && !H.column) ?
                             GetTickCount() - st.last_input < 4000 || GetTickCount() - kind_since < 4000 : 1) &&
               (st.gameplay || st.ntargets > 0);
    /* the texture for a new set of hints is made once the old one has faded out */
    if (hints_on && (kind == H.kind || A.hint_a <= 0.02f)) hud_layout(kind, x0, y0, x1, y1);
    if (kind != H.kind || !H.srv) hints_on = 0;
    if (H.srv && !H.column) {
        /* inside the picture: the place is decided once per screen, after it
           has settled, and only while the hints are not showing */
        unsigned id = scr_id * 31u + (unsigned)kind;
        if (id != A.hp_id) { A.hp_id = id; A.hp_done = 0; }
        if (!A.hp_done && A.hint_a <= 0.02f && t - A.scr_still_t >= 0.3 && !A.wait) {
            hud_place(x0, y0, x1, y1, st.tr, st.ntargets, st.gameplay);
            A.hp_done = 1;
            kind_since = GetTickCount();
        }
        if (!A.hp_done) hints_on = 0;
    }
    A.hint_a = approach(A.hint_a, hints_on ? 1.0f : 0.0f, dt, hints_on ? 0.25f : 0.6f);

    /* ring: glides to a newly selected widget, sits on a widget that moves,
       fades in once a new screen has settled and out when it goes */
    want_ring = st.active && st.ring && !A.wait;
    if (want_ring) {
        if (!A.have_ring || A.ring_a <= 0.01f) {
            memcpy(A.cur, to, sizeof to); memcpy(A.from, to, sizeof to); memcpy(A.to, to, sizeof to);
            A.glide_t0 = t - 1;
            A.pop_t0 = t;
        } else if (live && st.ring_ptr == A.ptr && st.ring_dx == prev_off[0] && st.ring_dy == prev_off[1]) {
            /* the same widget, moved by the game (sliding in): follow it
               exactly, also in the middle of a glide */
            float mx = to[0] - A.last[0], my = to[1] - A.last[1];
            A.from[0] += mx; A.to[0] += mx; A.from[1] += my; A.to[1] += my;
            if (to[2] != A.to[2] || to[3] != A.to[3]) { A.to[2] = to[2]; A.to[3] = to[3]; }
        } else if (memcmp(to, A.to, sizeof to)) {
            memcpy(A.from, A.cur, sizeof A.cur); memcpy(A.to, to, sizeof to);
            A.glide_t0 = t;
        }
        A.have_ring = 1;
    }
    else if (A.ring_a > 0 && A.dw_ptr) {
        /* fading out: stay on the widget it was on while that slides away,
           and go quickly if it has gone */
        int ox, oy;
        if (live_widget_pos(A.dw_ptr, A.dw_vt, A.dw_ww, A.dw_wh, &ox, &oy)) {
            float mx = (float)(ox + A.dw_dx) - A.dw_last[0], my = (float)(oy + A.dw_dy) - A.dw_last[1];
            A.from[0] += mx; A.to[0] += mx; A.from[1] += my; A.to[1] += my;
            A.dw_last[0] += mx; A.dw_last[1] += my;
        } else A.dw_ptr = 0;
    }
    if (want_ring) {
        /* the widget the ring is drawn on */
        A.dw_ptr = live ? st.ring_ptr : 0; A.dw_vt = st.ring_vt; A.dw_ww = st.ring_ww; A.dw_wh = st.ring_wh;
        A.dw_dx = st.ring_dx; A.dw_dy = st.ring_dy; A.dw_last[0] = to[0]; A.dw_last[1] = to[1];
    }
    A.ptr = st.ring_ptr; memcpy(A.last, to, sizeof to);
    prev_off[0] = st.ring_dx; prev_off[1] = st.ring_dy;
    {
        float k = (float)((t - A.glide_t0) / 0.11);
        if (k > 1) k = 1;
        k = 1 - (1 - k) * (1 - k) * (1 - k);   /* ease out */
        for (int i = 0; i < 4; i++) A.cur[i] = A.from[i] + (A.to[i] - A.from[i]) * k;
    }
    A.ring_a = approach(A.ring_a, want_ring ? 1.0f : 0.0f, dt, want_ring ? 0.15f : (A.wait || !A.dw_ptr) ? 0.08f : 0.18f);
    if (A.ring_a <= 0) A.have_ring = 0;

    if (A.ring_a <= 0 && A.hint_a <= 0) return;
    ID3D11DeviceContext_OMSetBlendState(P.ctx, P.blend, NULL, 0xffffffff);
    ID3D11DeviceContext_OMSetRenderTargets(P.ctx, 1, &P.back, NULL);

    if (A.ring_a > 0) {
        /* appearing: it starts a little larger and settles onto the button */
        float kp = (float)((t - A.pop_t0) / 0.22), pop;
        float off, hx, hy, cx, cy, rad, glow = 14 * u, m;
        float wave = (float)sin(t * 2 * PI / 1.2);
        if (kp > 1) kp = 1;
        pop = (1 - kp) * (1 - kp) * 9 * u;
        off = 3.0f * s + pop;
        hx = A.cur[2] * s / 2 + off; hy = A.cur[3] * s / 2 + off;
        cx = x0 + (A.cur[0] + A.cur[2] / 2) * s; cy = y0 + (A.cur[1] + A.cur[3] / 2) * s;
        rad = (hx < hy ? hx : hy) * 0.92f;
        if (rad > 40 * s) rad = 40 * s;   /* big panels: rounded corners, not a pill */
        ZeroMemory(c, sizeof c);
        c[0] = cx; c[1] = cy; c[2] = hx; c[3] = hy;
        c[4] = rad; c[5] = 2.1f * u; c[6] = glow; c[7] = A.ring_a;
        c[8] = 0.80f + 0.20f * wave;            /* glow pulse */
        c[9] = 0.05f + 0.02f * wave;            /* light inside */
        m = glow * 3 + 4;
        ui_pass((int)(cx - hx - m), (int)(cy - hy - m), (int)(2 * (hx + m)), (int)(2 * (hy + m)), P.ps_ring, NULL, c);
    }
    if (A.hint_a > 0) {
        if (H.srv) {
            float e = A.hint_a * A.hint_a * (3 - 2 * A.hint_a);
            ZeroMemory(c, sizeof c);
            c[7] = e;
            c[12] = (float)H.x; c[13] = (float)H.y; c[14] = (float)H.w; c[15] = (float)H.h;
            ui_pass(H.x, H.y, H.w, H.h, P.ps_hud, H.srv, c);
        }
    }
    ID3D11DeviceContext_PSSetShaderResources(P.ctx, 2, 1, &none);
    ID3D11DeviceContext_OMSetBlendState(P.ctx, NULL, NULL, 0xffffffff);
}

static void draw_frame(void)
{
    float c[12];
    int x0, y0, x1, y1;
    /* Start every frame from the default pipeline state. Something hooking
       Present (Steam's overlay, recorders) may leave its own blend,
       rasterizer or scissor state behind, and every pass below sets all
       that it relies on from there. */
    ID3D11DeviceContext_ClearState(P.ctx);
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
    if (P.q_dis[0] && P.q_a[3] && P.q_b[3]) {
        /* GPU time of the controller UI, read back a few frames later */
        int i = P.q_i, j = (P.q_i + 1) & 3;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
        UINT64 ta, tb;
        ID3D11DeviceContext_Begin(P.ctx, (ID3D11Asynchronous*)P.q_dis[i]);
        ID3D11DeviceContext_End(P.ctx, (ID3D11Asynchronous*)P.q_a[i]);
        draw_ui(x0, y0, x1, y1);
        ID3D11DeviceContext_End(P.ctx, (ID3D11Asynchronous*)P.q_b[i]);
        ID3D11DeviceContext_End(P.ctx, (ID3D11Asynchronous*)P.q_dis[i]);
        P.q_i = j;
        if (g_stat.gpu_n >= 0 &&
            ID3D11DeviceContext_GetData(P.ctx, (ID3D11Asynchronous*)P.q_dis[j], &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            ID3D11DeviceContext_GetData(P.ctx, (ID3D11Asynchronous*)P.q_a[j], &ta, sizeof ta, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            ID3D11DeviceContext_GetData(P.ctx, (ID3D11Asynchronous*)P.q_b[j], &tb, sizeof tb, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
            !dj.Disjoint && dj.Frequency) {
            double ms = (double)(tb - ta) * 1000.0 / (double)dj.Frequency;
            g_stat.gpu_ms += ms;
            if (ms > g_stat.gpu_max) g_stat.gpu_max = ms;
            g_stat.gpu_n++;
        }
    } else draw_ui(x0, y0, x1, y1);
}

/* tell the game where its picture is, so that the mouse lands right */
/* what the window and the mouse source rect were before we changed them, so
   that they can be put back if the presenter has to give up */
static struct { int saved; LONG style, exstyle; RECT wr; } g_win0;
static struct { int saved; int r[4]; DWORD wm; } g_mouse0;

static void set_mouse_rect(int x0, int y0, int x1, int y1)
{
    int want[4] = { x0, y0, x1 - x0, y1 - y0 }, have[4], src[4];
    SIZE_T put;
    if (!g_wm || !rd(g_wm + 0xcc, src, sizeof src) || !memcmp(want, src, sizeof want)) return;
    /* only when the layout is the one we know: dest rect (0,0,800,600) right before it */
    if (!rd(g_wm + 0xbc, have, sizeof have) || have[0] || have[1] || have[2] != cfg.game_w || have[3] != cfg.game_h) return;
    if (!g_mouse0.saved || g_mouse0.wm != g_wm) { memcpy(g_mouse0.r, src, sizeof src); g_mouse0.wm = g_wm; g_mouse0.saved = 1; }
    WriteProcessMemory(g_proc, (LPVOID)(UINT_PTR)(g_wm + 0xcc), want, sizeof want, &put);
}

/* The presenter gave up: the game's own picture is back, in the window the
   game made. Put back its style and size, and the game's mouse source rect. */
static void undo_window(HWND h)
{
    SIZE_T put;
    if (g_win0.saved) {
        g_win0.saved = 0;
        SetWindowLongA(h, GWL_STYLE, g_win0.style);
        SetWindowLongA(h, GWL_EXSTYLE, g_win0.exstyle);
        SetWindowPos(h, NULL, g_win0.wr.left, g_win0.wr.top, g_win0.wr.right - g_win0.wr.left, g_win0.wr.bottom - g_win0.wr.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        logf_("present: window put back as the game made it (%ldx%ld)", g_win0.wr.right - g_win0.wr.left,
              g_win0.wr.bottom - g_win0.wr.top);
    }
    if (g_mouse0.saved && g_mouse0.wm == g_wm && g_wm) {
        g_mouse0.saved = 0;
        WriteProcessMemory(g_proc, (LPVOID)(UINT_PTR)(g_wm + 0xcc), g_mouse0.r, sizeof g_mouse0.r, &put);
        logf_("present: the game's mouse area put back (%d,%d %dx%d)", g_mouse0.r[0], g_mouse0.r[1], g_mouse0.r[2], g_mouse0.r[3]);
    }
}

static void fit_window(HWND h)
{
    RECT cr;
    GetClientRect(h, &cr);
    if (!g_win0.saved && (cfg.borderless || (cfg.window_w > 0 && cfg.window_h > 0))) {
        g_win0.style = GetWindowLongA(h, GWL_STYLE);
        g_win0.exstyle = GetWindowLongA(h, GWL_EXSTYLE);
        GetWindowRect(h, &g_win0.wr);
        g_win0.saved = 1;
    }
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

#define SHOW_OFF  0    /* the presenter cannot work: the game shows its own picture from now on */
#define SHOW_DONE 1    /* shown (or nothing to show): skip the game's own blit */
#define SHOW_PASS (-1) /* not this time: let the game's blit run (it sees a lost surface and restores it) */

/* Our Direct3D 11 context is used from two threads: the game's main thread
   (in its Blt) and the repaint thread below. This lock keeps them apart. */
static CRITICAL_SECTION g_d3d_lock;
static volatile LONG g_d3d_lock_ready;
static volatile DWORD g_game_frame_ms;   /* when the game last handed us a picture */

static void d3d_lock_init(void)
{
    if (!g_d3d_lock_ready) { InitializeCriticalSection(&g_d3d_lock); g_d3d_lock_ready = 1; }
}

/* The game only draws when something on screen changes: a still dialog or
   the pause menu gets 2 pictures a second. The controller UI (ring pulse,
   fades, glides) would then move in jumps. This thread shows the last
   picture again with fresh UI whenever the game has not drawn for 40 ms.
   It never resizes (that needs the window's thread): wrong size = skip. */
static DWORD WINAPI repaint_thread(LPVOID unused)
{
    int skipped = 0;
    (void)unused;
    logf_("present: repaint thread running");
    for (;;) {
        DWORD ms;
        RECT cr;
        Sleep(3);
        ms = GetTickCount();
        if (g_present_failed) break;
        if (!g_presenter_on || ms - g_game_frame_ms < 40) continue;
        if (!g_present_hwnd || IsIconic(g_present_hwnd) || !GetClientRect(g_present_hwnd, &cr)) continue;
        if (!TryEnterCriticalSection(&g_d3d_lock)) continue;
        if (P.dev && P.sc && P.back && P.game_tex && cr.right == P.out_w && cr.bottom == P.out_h) {
            draw_frame();
            /* errors (lost device) are left to the main thread's next Present */
            IDXGISwapChain_Present(P.sc, cfg.vsync ? 1 : 0, 0);
            g_frame_ms = GetTickCount();
            g_stat.repaints++;
        } else if (skipped++ < 3) {
            logf_("present: repaint skipped (%ldx%ld, output %dx%d)", cr.right, cr.bottom, P.out_w, P.out_h);
        }
        LeaveCriticalSection(&g_d3d_lock);
    }
    return 0;
}

static int show_frame_locked(void *src);

static int show_frame(void *src)
{
    int r, spins = 0;
    /* Never block the game's thread for long: if the repaint thread were
       stuck in a Present that waits for this thread's window messages, a
       plain EnterCriticalSection would hang both. Skip the frame instead. */
    while (!TryEnterCriticalSection(&g_d3d_lock)) {
        if (++spins > 100) return SHOW_DONE;
        Sleep(0 + (spins > 10));
    }
    r = show_frame_locked(src);
    g_game_frame_ms = GetTickCount();
    LeaveCriticalSection(&g_d3d_lock);
    return r;
}

static int show_frame_locked(void *src)
{
    static void *cached_src;
    static IDirectDrawSurface7 *s7;
    static LARGE_INTEGER freq;
    static DWORD grab_fails, next_try;
    LARGE_INTEGER t0, t1, t2, t3;
    RECT cr;
    HRESULT hr;
    DWORD ms = GetTickCount();

    GetClientRect(g_present_hwnd, &cr);
    if (cr.right <= 0 || cr.bottom <= 0) return SHOW_DONE;   /* minimised: nothing to show */
    if (!P.dev) {
        if (P.rebuilds && (int)(ms - next_try) < 0) return SHOW_PASS;
        if (!present_init(g_present_hwnd, cr.right, cr.bottom)) {
            present_release();
            /* never started: off (no Direct3D 11 here). After a lost device:
               try again for a while, the game's own picture meanwhile */
            if (!P.rebuilds) return SHOW_OFF;
            /* A window that has had a flip-model swap chain never shows the
               game's own Blt again (tested: releasing everything, toggling
               WS_EX_LAYERED, hiding and showing the window). So after the
               first picture, giving up would freeze the picture for good:
               keep trying instead, every second, then every 5 seconds. */
            ++P.rebuilds;
            next_try = ms + (P.rebuilds > 8 ? 5000 : 1000);
            if (P.rebuilds <= 8 || P.rebuilds % 12 == 0)
                logf_("present: rebuilding failed, trying again (%d)", P.rebuilds);
            return SHOW_PASS;
        }
        if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
        ZeroMemory(&g_stat, sizeof g_stat);   /* frames from before a rebuild must not count */
        g_stat.since = ms;
    }
    if ((cr.right != P.out_w || cr.bottom != P.out_h) && !present_resize(cr.right, cr.bottom)) {
        logf_("present: rebuilding the device after a failed resize");
        present_release();
        P.rebuilds++;
        return SHOW_PASS;
    }
    if (!P.back) {
        if (!g_presenter_on) return SHOW_OFF;
        present_release();
        P.rebuilds++;
        return SHOW_PASS;
    }

    if (src != cached_src) {
        if (s7) { IDirectDrawSurface7_Release(s7); s7 = NULL; }
        cached_src = src;
        if (FAILED(IUnknown_QueryInterface((IUnknown*)src, &IID_IDirectDrawSurface7, (void**)&s7))) s7 = NULL;
        logf_("present: picture surface %p%s", src, s7 ? "" : " (no IDirectDrawSurface7)");
    }
    if (!s7) return SHOW_OFF;

    QueryPerformanceCounter(&t0);
    if (!grab(s7)) {
        /* The surface could not be read (lost after a display change or
           Alt+Tab, or busy). The game's own blit then reports the lost
           surface to the game, which restores it; it is hidden behind our
           swap chain, so nothing flashes. */
        if (grab_fails++ % 500 == 0) logf_("present: the game's picture could not be read (%lu times), passing it on", grab_fails);
        return SHOW_PASS;
    }
    if (grab_fails) { logf_("present: the game's picture can be read again (after %lu frames)", grab_fails); grab_fails = 0; }
    QueryPerformanceCounter(&t1);
    draw_frame();
    QueryPerformanceCounter(&t3);
    hr = IDXGISwapChain_Present(P.sc, cfg.vsync ? 1 : 0, 0);
    QueryPerformanceCounter(&t2);
    {
        /* test switches ([debug] LoseDevice / OffAfter in the ini) */
        static DWORD first;
        static int lost_once;
        if (!first) first = ms;
        if (cfg.debug_lose_s && !lost_once && ms - first > (DWORD)cfg.debug_lose_s * 1000) {
            lost_once = 1;
            hr = DXGI_ERROR_DEVICE_REMOVED;
            logf_("present: [debug] acting as if the device was lost");
        }
    }
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG ||
        hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR) {
        HRESULT why = ID3D11Device_GetDeviceRemovedReason(P.dev);
        logf_("present: the Direct3D device was lost (%08lx, reason %08lx), building it again", hr, why);
        present_release();
        P.rebuilds++;
        return SHOW_DONE;
    }
    P.rebuilds = 0;
    g_frame_ms = ms;
    g_presenter_on = 1;

    g_stat.frames++;
    g_stat.copy_ms += (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
    g_stat.cpu_ms += (t3.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
    g_stat.draw_ms += (t2.QuadPart - t1.QuadPart) * 1000.0 / freq.QuadPart;
    if (ms - g_stat.since >= 10000) {
        logf_("present: %.1f frames/s, copy %.2f ms, draw %.2f ms, draw+wait %.2f ms per frame; "
              "controller UI on the GPU %.3f ms (max %.3f); %.1f/s more shown again while the game stood still",
              g_stat.frames * 1000.0 / (ms - g_stat.since), g_stat.copy_ms / g_stat.frames,
              g_stat.cpu_ms / g_stat.frames, g_stat.draw_ms / g_stat.frames,
              g_stat.gpu_n > 0 ? g_stat.gpu_ms / g_stat.gpu_n : 0.0, g_stat.gpu_max,
              g_stat.repaints * 1000.0 / (ms - g_stat.since));
        g_stat.frames = 0; g_stat.copy_ms = g_stat.draw_ms = g_stat.cpu_ms = g_stat.gpu_ms = g_stat.gpu_max = 0;
        g_stat.gpu_n = 0; g_stat.repaints = 0; g_stat.since = ms;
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
 * The code that loads the far corner of that area (esi = window):
 *   Deluxe 1.01, 0x52cafc, ebp frame (24 bytes):
 *     8b 83 6c 03 00 00   mov eax,[ebx+0x36c]      (DDInterface)
 *     8b 88 a0 00 00 00   mov ecx,[eax+0xa0]
 *     89 4d dc            mov [ebp-0x24],ecx
 *     8b 90 a4 00 00 00   mov edx,[eax+0xa4]
 *     8d 45 dc            lea eax,[ebp-0x24]
 *     then 50 56 89 55 e0 (push eax; push esi; mov [ebp-0x20],edx; call ClientToScreen)
 *   Nights, 0x54b131, esp frame (26 bytes), the same with
 *     89 4c 24 28 / 8d 44 24 28 and then 50 56 89 54 24 34.
 * is replaced by a call that puts the client size there instead. The code
 * after it (ClientToScreen, the compare) is unchanged. Patched only when the
 * bytes have exactly one of these shapes, from the game's main thread (inside
 * its Blt). A known build names the place; otherwise the game's code is
 * searched for the shape and patched only if it occurs exactly once. */

static int g_mouse_area_done;

static void WINAPI mouse_area_corner(HWND h, POINT *p)
{
    RECT r;
    if (!GetClientRect(h, &r)) r.right = cfg.game_w, r.bottom = cfg.game_h;
    p->x = r.right;
    p->y = r.bottom;
}

/* Length of the code to replace at p (24 or 26), 0 if p does not hold it.
   *esp_frame: 1 = esp-based locals; *disp: the POINT's displacement. */
static int mouse_area_match(const BYTE *p, int *esp_frame, BYTE *disp)
{
    static const BYTE ld_x[6] = { 0x8b, 0x88, 0xa0, 0, 0, 0 }, ld_y[6] = { 0x8b, 0x90, 0xa4, 0, 0, 0 };
    BYTE d;
    if (p[0] != 0x8b || p[1] != 0x83 || p[4] != 0 || p[5] != 0 || memcmp(p + 6, ld_x, 6)) return 0;
    if (p[12] == 0x89 && p[13] == 0x4d) {                                   /* ebp frame */
        d = p[14];
        if (memcmp(p + 15, ld_y, 6) || p[21] != 0x8d || p[22] != 0x45 || p[23] != d ||
            p[24] != 0x50 || p[25] != 0x56 || p[26] != 0x89 || p[27] != 0x55 || p[28] != (BYTE)(d + 4)) return 0;
        *esp_frame = 0; *disp = d;
        return 24;
    }
    if (p[12] == 0x89 && p[13] == 0x4c && p[14] == 0x24) {                  /* esp frame */
        d = p[15];
        if (d > 0x70 || memcmp(p + 16, ld_y, 6) || p[22] != 0x8d || p[23] != 0x44 || p[24] != 0x24 || p[25] != d ||
            p[26] != 0x50 || p[27] != 0x56 || p[28] != 0x89 || p[29] != 0x54 || p[30] != 0x24 ||
            p[31] != (BYTE)(d + 12)) return 0;
        *esp_frame = 1; *disp = d;
        return 26;
    }
    return 0;
}

/* the place of that code in the game exe, or NULL (logged) */
static BYTE *mouse_area_find(int *len, int *esp_frame, BYTE *disp)
{
    BYTE *base = (BYTE*)GetModuleHandleA(NULL), *hit = NULL;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    int hits = 0;
    if (g_build->mouse_area && !IsBadReadPtr(base + g_build->mouse_area, 32) &&
        (*len = mouse_area_match(base + g_build->mouse_area, esp_frame, disp)))
        return base + g_build->mouse_area;
    if (g_build->mouse_area) logf_("present: the mouse-in-window code is not where this build has it, searching");
    for (int s = 0; s < nt->FileHeader.NumberOfSections; s++) {
        BYTE *p = base + sec[s].VirtualAddress;
        DWORD n = sec[s].Misc.VirtualSize;
        int e, l;
        BYTE dd;
        if (!(sec[s].Characteristics & IMAGE_SCN_MEM_EXECUTE) || n < 40 || IsBadReadPtr(p, n)) continue;
        for (DWORD i = 0; i + 40 < n; i++)
            if (p[i] == 0x8b && p[i + 1] == 0x83 && (l = mouse_area_match(p + i, &e, &dd))) {
                if (!hits++) { hit = p + i; *len = l; *esp_frame = e; *disp = dd; }
            }
    }
    if (hits != 1) {
        logf_("present: the mouse-in-window code was found %d times, left alone "
              "(A may not click in a window larger than 800x600)", hits);
        return NULL;
    }
    logf_("present: the mouse-in-window code found by search at %08lx", (DWORD)(UINT_PTR)hit);
    return hit;
}

static void patch_mouse_area(void)
{
    BYTE code[26], disp = 0, *at;
    DWORD old, fn = (DWORD)(UINT_PTR)mouse_area_corner;
    int n = 0, len = 0, esp_frame = 0;
    g_mouse_area_done = 1;
    if (!(at = mouse_area_find(&len, &esp_frame, &disp))) return;
    /* lea eax,[frame+disp] (the POINT); push eax; push esi (window); mov eax,helper; call eax;
       mov edx,[frame+disp+4] (the y the code after it stores again); lea eax,[frame+disp] */
#define LEA_EAX() do { code[n++] = 0x8d; code[n++] = esp_frame ? 0x44 : 0x45; \
                       if (esp_frame) code[n++] = 0x24; code[n++] = disp; } while (0)
    LEA_EAX();
    code[n++] = 0x50;
    code[n++] = 0x56;
    code[n++] = 0xb8; memcpy(code + n, &fn, 4); n += 4;
    code[n++] = 0xff; code[n++] = 0xd0;
    if (esp_frame) { code[n++] = 0x8b; code[n++] = 0x54; code[n++] = 0x24; code[n++] = (BYTE)(disp + 4); }
    else           { code[n++] = 0x8b; code[n++] = 0x55; code[n++] = (BYTE)(disp + 4); }
    LEA_EAX();
#undef LEA_EAX
    while (n < len) code[n++] = 0x90;
    if (!VirtualProtect(at, len, PAGE_EXECUTE_READWRITE, &old)) {
        logf_("present: cannot patch the mouse-in-window check (error %lu)", GetLastError());
        return;
    }
    memcpy(at, code, len);
    VirtualProtect(at, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, len);
    logf_("present: the game's mouse-in-window check at %08lx now uses the whole window (%s frame)",
          (DWORD)(UINT_PTR)at, esp_frame ? "esp" : "ebp");
}

static HRESULT WINAPI hook_blt(void *self, RECT *dst, void *src, RECT *srcrect, DWORD flags, void *fx)
{
    if (!g_mouse_area_done) patch_mouse_area();   /* main thread: not inside the code being patched */
    if (src && (DWORD)(UINT_PTR)self == g_primary && !g_present_failed) {
        int r = show_frame(src);
        if (r == SHOW_DONE) return DD_OK;
        if (r == SHOW_OFF) {
            /* let go of the swap chain, or it would keep hiding what the game
               blits into its window; the pad thread puts the window back */
            EnterCriticalSection(&g_d3d_lock);
            present_release();
            g_present_failed = 1;
            LeaveCriticalSection(&g_d3d_lock);
            g_presenter_on = 0;
            logf_("present: off, the game shows its own picture from here on");
        }
    }
    if (g_present_failed && src && (DWORD)(UINT_PTR)self == g_primary) {
        static int n;
        HRESULT hr = g_orig_blt(self, dst, src, srcrect, flags, fx);
        if (n < 3 || (FAILED(hr) && n < 20)) {
            n++;
            logf_("present: the game's own Blt to the window: %08lx (to %ld,%ld %ldx%ld)", (unsigned long)hr,
                  dst ? dst->left : -1, dst ? dst->top : -1, dst ? dst->right - dst->left : 0, dst ? dst->bottom - dst->top : 0);
        }
        return hr;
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
    if (!cfg.presenter) return;
    if (g_present_failed) { undo_window(h); return; }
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
        d3d_lock_init();   /* before the hook can run */
        g_orig_blt = (Blt_t)*slot;
        *slot = (void*)hook_blt;
        VirtualProtect(slot, 4, old, &old);
        {
            HANDLE t = CreateThread(NULL, 0, repaint_thread, NULL, 0, NULL);
            if (t) CloseHandle(t);
        }
        {
            /* whose Blt we call on (ddraw's own, or a hook such as Steam's overlay) */
            HMODULE m = NULL;
            char mn[MAX_PATH] = "?", *b;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)g_orig_blt, &m) && m)
                GetModuleFileNameA(m, mn, sizeof mn);
            b = strrchr(mn, '\\');
            logf_("present: took over Blt of the game's surfaces (primary %08lx, Blt was in %s)", surf[0], b ? b + 1 : mn);
        }
    }
    if (P.dev && cfg.vsync && g_pacing_done >= 0) {
        /* Frame pacing. SexyAppBase (Deluxe 1.01; Nights has the same offsets, g_build):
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
        DWORD wv = g_build->wait_vsync, win = g_build->windowed;   /* Deluxe 1.01 and Nights: 0x5c8, 0x344 */
        if (!wv) {
            logf_("present: unknown build, the game's own frame wait is left alone (frames/s may be 90-100)");
            g_pacing_done = -1;
        } else if (rd(g_app + wv, b, 2) && rd(g_app + win, b + 2, 1) && b[2] == 1 && b[0] <= 1 && b[1] <= 1) {
            if ((b[0] != 1 || b[1] != 0) &&
                WriteProcessMemory(g_proc, (LPVOID)(UINT_PTR)(g_app + wv), want, 2, &put)) {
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
    /* the window and the mouse area are changed only once our picture is
       shown: if Direct3D 11 cannot start, the game keeps its own window */
    if (!g_presenter_on) return;
    if (IsIconic(h)) return;   /* minimised: leave it so (resizing would undo it) */
    fit_window(h);
    GetClientRect(h, &cr);
    if (cr.right > 0 && cr.bottom > 0) {
        fit_picture(cr.right, cr.bottom, &x0, &y0, &x1, &y1);
        set_mouse_rect(x0, y0, x1, y1);
    }
}