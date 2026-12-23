#include "DirectOutput.h"
#include <cassert>
#include <fstream>
#include <filesystem>
using namespace NeuralUpscale;
using Microsoft::WRL::ComPtr;
static void Check(HRESULT h){assert(SUCCEEDED(h));}
int main(){
    _set_abort_behavior(0,_WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    char exe[MAX_PATH];GetModuleFileNameA(nullptr,exe,MAX_PATH);
    auto path=std::filesystem::path(exe).parent_path()/"config.ini";
    std::ofstream(path)<<"[upscaling]\nenabled=true\nalgorithm=linear\ndirect_output=true\n";
    WNDCLASSA c{};c.lpfnWndProc=DefWindowProcA;c.hInstance=GetModuleHandle(nullptr);c.lpszClassName="MapleStoryClass";RegisterClassA(&c);
    HWND window=CreateWindowA(c.lpszClassName,"Direct raster test",WS_POPUP,0,0,480,270,nullptr,nullptr,c.hInstance,nullptr);
    ComPtr<IDirect3D9> api;api.Attach(Direct3DCreate9(D3D_SDK_VERSION));assert(api);
    D3DPRESENT_PARAMETERS p{};p.Windowed=TRUE;p.hDeviceWindow=window;p.SwapEffect=D3DSWAPEFFECT_DISCARD;
    p.BackBufferWidth=320;p.BackBufferHeight=180;p.BackBufferFormat=D3DFMT_X8R8G8B8;
    p.EnableAutoDepthStencil=TRUE;p.AutoDepthStencilFormat=D3DFMT_D16;
    ComPtr<IDirect3DDevice9> d;Check(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&p,&d));
    DirectOutput direct(d.Get());Renderer renderer(d.Get());
    ComPtr<IDirect3DTexture9> tex;Check(d->CreateTexture(4,4,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&tex,nullptr));
    D3DLOCKED_RECT lock{};Check(tex->LockRect(0,&lock,nullptr,0));
    // Only the left two columns are the sprite. Right half is poison padding.
    for(int y=0;y<4;++y)for(int x=0;x<4;++x)reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits)+y*lock.Pitch)[x]=x<2?(x?0xffffffff:0xff000000):0xffff0000;
    tex->UnlockRect(0);
    struct V {float x,y,z;DWORD color;float u,v;};
    V quad[]={{-1,1,.5f,0xffffffff,0,0},{1,1,.5f,0xffffffff,.5f,0},{-1,-1,.5f,0xffffffff,0,1},{1,-1,.5f,0xffffffff,.5f,1}};
    D3DMATRIX identity{};identity._11=identity._22=identity._33=identity._44=1;
    for(auto state:{D3DTS_WORLD,D3DTS_VIEW,D3DTS_PROJECTION})Check(d->SetTransform(state,&identity));
    d->SetRenderState(D3DRS_LIGHTING,FALSE);d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);d->SetRenderState(D3DRS_ZENABLE,FALSE);
    d->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1);d->SetTexture(0,tex.Get());
    for(SIZE size:{SIZE{480,270},SIZE{640,360},SIZE{401,227}}){
        SetWindowPos(window,nullptr,0,0,size.cx,size.cy,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOZORDER);
        direct.Prepare();assert(direct.Source() && direct.Active());
        D3DSURFACE_DESC desc{};direct.Source()->GetDesc(&desc);assert(desc.Width==size.cx && desc.Height==size.cy);
        D3DVIEWPORT9 logical{0,0,320,180,0,1},got{};Check(direct.SetViewport(&logical));Check(direct.GetViewport(&got));assert(!memcmp(&logical,&got,sizeof(got)));
        Check(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff000000,1,0));Check(d->BeginScene());
        {DirectOutput::SmoothScope smooth(direct,quad,4,sizeof(V));ComPtr<IDirect3DPixelShader9> active;d->GetPixelShader(&active);printf("shader=%p ",active.Get());
Check(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(V)));}
        Check(d->EndScene());
        ComPtr<IDirect3DSurface9> read;Check(d->CreateOffscreenPlainSurface(size.cx,size.cy,desc.Format,D3DPOOL_SYSTEMMEM,&read,nullptr));
        Check(d->GetRenderTargetData(direct.Source(),read.Get()));Check(read->LockRect(&lock,nullptr,D3DLOCK_READONLY));
        int mixed=0;for(int x=0;x<size.cx;++x){DWORD a=reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits)+(size.cy/2)*lock.Pitch)[x];
            int r=(a>>16)&255,g=(a>>8)&255,b=a&255;assert(r==g && g==b);mixed+=r>0 && r<255;}
        printf("raster %ld mixed=%d first=%08lx center=%08lx last=%08lx\n",size.cx,mixed,reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits)+(size.cy/2)*lock.Pitch)[0],reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits)+(size.cy/2)*lock.Pitch)[size.cx/2],reinterpret_cast<DWORD*>(static_cast<char*>(lock.pBits)+(size.cy/2)*lock.Pitch)[size.cx-1]);fflush(stdout);
        assert(mixed>size.cx/3);read->UnlockRect(); // Smooth ramp, no red padding or hard nearest blocks.
        ComPtr<IDirect3DSurface9> output;Check(d->CreateRenderTarget(size.cx,size.cy,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&output,nullptr));
        Settings s;s.enabled=true;s.algorithm=Algorithm::Linear;Check(renderer.Render(direct.Source(),output.Get(),s));
        D3DVIEWPORT9 clip{20,30,160,90,0,1};Check(direct.SetViewport(&clip));Check(direct.GetViewport(&got));assert(!memcmp(&clip,&got,sizeof(got)));
        printf("PASS direct-output %ldx%ld: fixed 320x180 logical viewport, smooth sprite, padding clamp, 1:1 output\n",size.cx,size.cy);
        Check(direct.SetViewport(&logical));
    }
    renderer.Reset();direct.Reset();tex.Reset();Check(d->Reset(&p));
    d->AddRef();assert(d->Release()==1);d.Reset();api.Reset();DestroyWindow(window);std::filesystem::remove(path);
    puts("PASS direct-output reset and reference release");
}
