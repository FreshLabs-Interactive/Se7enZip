// Main_Xbox.cpp - entry point and Direct3D presentation of the software UI.
// The UI is drawn into a 1280x720 ARGB buffer, copied into one of two linear
// textures (alternating, so the GPU never reads a texture being written) and
// drawn as a fullscreen quad. The hardware scaler handles 480p/1080i output.
#include <xtl.h>
#include <d3dx9.h>
#include <stdlib.h>
#include <string.h>
#include "../App.h"

static IDirect3DDevice9*            s_dev;
static IDirect3DTexture9*           s_tex[2];
static IDirect3DVertexShader9*      s_vs;
static IDirect3DPixelShader9*       s_ps;
static IDirect3DVertexDeclaration9* s_decl;

static const char* kShader =
    "struct VSIN { float4 pos : POSITION0; float2 uv : TEXCOORD0; };"
    "struct VSOUT { float4 pos : POSITION0; float2 uv : TEXCOORD0; };"
    "VSOUT VSMain(VSIN i) { VSOUT o; o.pos = i.pos; o.uv = i.uv; return o; }"
    "sampler Screen : register(s0);"
    "float4 PSMain(VSOUT i) : COLOR0 { return tex2D(Screen, i.uv); }";

static bool Compile(const char* entry, const char* profile, ID3DXBuffer** code)
{
    ID3DXBuffer* errors = NULL;
    HRESULT hr = D3DXCompileShader(kShader, (UINT)strlen(kShader), NULL, NULL, entry, profile, 0,
                                   code, &errors, NULL);
    if (FAILED(hr) && errors) Plat::Log("Shader %s: %s", entry, (const char*)errors->GetBufferPointer());
    if (errors) errors->Release();
    return SUCCEEDED(hr);
}

static bool Renderer_Init()
{
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) return false;

    D3DPRESENT_PARAMETERS pp;
    ZeroMemory(&pp, sizeof(pp));
    pp.BackBufferWidth = SCREEN_W;
    pp.BackBufferHeight = SCREEN_H;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.BackBufferCount = 1;
    pp.MultiSampleType = D3DMULTISAMPLE_NONE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    if (FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &s_dev)))
        return false;

    for (int i = 0; i < 2; ++i)
        if (FAILED(s_dev->CreateTexture(SCREEN_W, SCREEN_H, 1, 0, D3DFMT_LIN_A8R8G8B8, D3DPOOL_DEFAULT, &s_tex[i], NULL)))
            return false;

    ID3DXBuffer* code = NULL;
    if (!Compile("VSMain", "vs_3_0", &code)) return false;
    s_dev->CreateVertexShader((const DWORD*)code->GetBufferPointer(), &s_vs);
    code->Release();
    if (!Compile("PSMain", "ps_3_0", &code)) return false;
    s_dev->CreatePixelShader((const DWORD*)code->GetBufferPointer(), &s_ps);
    code->Release();

    D3DVERTEXELEMENT9 el[] =
    {
        { 0,  0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 16, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        D3DDECL_END()
    };
    s_dev->CreateVertexDeclaration(el, &s_decl);
    return s_vs && s_ps && s_decl;
}

static void Renderer_Present(const u32* pixels, int frame)
{
    IDirect3DTexture9* tex = s_tex[frame & 1];
    D3DLOCKED_RECT lr;
    if (SUCCEEDED(tex->LockRect(0, &lr, NULL, 0)))
    {
        for (int y = 0; y < SCREEN_H; ++y)
            memcpy((u8*)lr.pBits + y * lr.Pitch, pixels + y * SCREEN_W, SCREEN_W * 4);
        tex->UnlockRect(0);
    }

    struct V { float x, y, z, w, u, v; };
    V quad[4] =
    {
        { -1.0f,  1.0f, 0.0f, 1.0f, 0.0f, 0.0f },
        {  1.0f,  1.0f, 0.0f, 1.0f, 1.0f, 0.0f },
        { -1.0f, -1.0f, 0.0f, 1.0f, 0.0f, 1.0f },
        {  1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    };
    s_dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
    s_dev->BeginScene();
    s_dev->SetRenderState(D3DRS_HALFPIXELOFFSET, TRUE);       // exact 1:1 texel mapping
    s_dev->SetVertexDeclaration(s_decl);
    s_dev->SetVertexShader(s_vs);
    s_dev->SetPixelShader(s_ps);
    s_dev->SetTexture(0, tex);
    s_dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    s_dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    s_dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    s_dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    s_dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(V));
    s_dev->EndScene();
    s_dev->SetTexture(0, NULL);
    s_dev->Present(NULL, NULL, NULL, NULL);                   // waits for vsync
}

void __cdecl main()
{
    Plat::Log(APP_NAME " " APP_VERSION " starting");
    if (!Renderer_Init())
    {
        Plat::Log("Direct3D initialisation failed");
        Plat::ExitToLauncher();
        return;
    }

    u32* fb = (u32*)malloc(SCREEN_W * SCREEN_H * 4);
    Canvas canvas;
    Gfx_Init(canvas, fb, SCREEN_W, SCREEN_H);
    App_Init();

    for (int frame = 0; ; ++frame)
    {
        PadState pad;
        Plat::ReadPad(&pad);
        App_Update(pad, Plat::TickMs());
        if (App_ExitRequested()) break;
        App_Draw(canvas);
        Renderer_Present(fb, frame);
    }

    App_Shutdown();
    Plat::ExitToLauncher();
}
