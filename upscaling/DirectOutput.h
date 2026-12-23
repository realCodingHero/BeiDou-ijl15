#pragma once
#include "UpscaleRenderer.h"
#include "LoginViewportBridge.h"
#include "BorderlessViewport.h"
#include "NeuralShaders.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace NeuralUpscale {
// Keep the D3D8/game coordinate system intact. Rasterize its projected geometry
// into an output-sized surface instead of enlarging an already rasterized frame.
class DirectOutput {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    IDirect3DDevice9* device;
    Ptr<IDirect3DSurface9> nativeColor,nativeDepth,color,depth;
    Ptr<IDirect3DPixelShader9> smooth;
    UINT lw=0,lh=0,pw=0,ph=0;
    ULONG refs=0;
    bool bound=false,frame=false;
    ULONG References() {device->AddRef();return device->Release();}
    D3DVIEWPORT9 Convert(D3DVIEWPORT9 v,bool physical) const {
        const double sx=physical?double(pw)/lw:double(lw)/pw;
        const double sy=physical?double(ph)/lh:double(lh)/ph;
        const UINT right=UINT(std::lround((v.X+v.Width)*sx)),bottom=UINT(std::lround((v.Y+v.Height)*sy));
        v.X=UINT(std::lround(v.X*sx));v.Y=UINT(std::lround(v.Y*sy));
        v.Width=right-v.X;v.Height=bottom-v.Y;return v;
    }
public:
    explicit DirectOutput(IDirect3DDevice9* d):device(d){}
    ~DirectOutput(){Reset();}
    ULONG InternalReferences() const {return refs;}
    bool Active() const {return bound;}
    IDirect3DSurface9* Source() const {return frame?color.Get():nullptr;}
    void Reset() {
        if(bound) {
            D3DVIEWPORT9 v{};device->GetViewport(&v);v=Convert(v,false);
            device->SetDepthStencilSurface(nullptr);device->SetRenderTarget(0,nativeColor.Get());
            device->SetDepthStencilSurface(nativeDepth.Get());device->SetViewport(&v);
        }
        bound=frame=false;depth.Reset();color.Reset();nativeDepth.Reset();nativeColor.Reset();
        smooth.Reset();lw=lh=pw=ph=0;refs=0;
    }
    void Prepare() {
        if(!Configuration().enabled || !Configuration().directOutput) {Reset();return;}
        Ptr<IDirect3DSwapChain9> chain;D3DPRESENT_PARAMETERS params{};
        if(FAILED(device->GetSwapChain(0,&chain)) || FAILED(chain->GetPresentParameters(&params))) return;
        char name[64]{};GetClassNameA(params.hDeviceWindow,name,sizeof(name));RECT client{},login{};
        if(!params.Windowed || strcmp(name,"MapleStoryClass") || IsIconic(params.hDeviceWindow) ||
           !GetClientRect(params.hDeviceWindow,&client) || client.right<=0 || client.bottom<=0 ||
           LoginViewportBridge::Query(params.BackBufferWidth,params.BackBufferHeight,&login)) {Reset();return;}
        RECT fit{0,0,client.right,client.bottom};
        BorderlessViewport::Query(params.hDeviceWindow,params.BackBufferWidth,params.BackBufferHeight,fit);
        UINT w=fit.right-fit.left,h=fit.bottom-fit.top;
        if(pw!=w || ph!=h || lw!=params.BackBufferWidth || lh!=params.BackBufferHeight) Reset();
        const ULONG external=References()-refs;
        if(!color) {
            D3DCAPS9 caps{};device->GetDeviceCaps(&caps);
            if(w>caps.MaxTextureWidth || h>caps.MaxTextureHeight) return;
            if(FAILED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&nativeColor))) return;
            Ptr<IDirect3DSurface9> current;device->GetRenderTarget(0,&current);
            if(current.Get()!=nativeColor.Get()){nativeColor.Reset();return;}
            device->GetDepthStencilSurface(&nativeDepth);
            D3DSURFACE_DESC desc{};nativeColor->GetDesc(&desc);
            HRESULT hr=device->CreateRenderTarget(w,h,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&color,nullptr);
            if(SUCCEEDED(hr) && nativeDepth) {
                nativeDepth->GetDesc(&desc);
                hr=device->CreateDepthStencilSurface(w,h,desc.Format,D3DMULTISAMPLE_NONE,0,TRUE,&depth,nullptr);
            }
            if(FAILED(hr)){Reset();return;}
            if(FAILED(device->CreatePixelShader(reinterpret_cast<const DWORD*>(NeuralShaders::SmoothSprite.data),&smooth))) {Reset();return;}
            lw=params.BackBufferWidth;lh=params.BackBufferHeight;pw=w;ph=h;
            Log("direct-output: logical=%ux%u raster=%ux%u; fixed game coordinates",lw,lh,pw,ph);
        }
        if(!bound) {
            Ptr<IDirect3DSurface9> current;device->GetRenderTarget(0,&current);
            if(current.Get()!=nativeColor.Get())return;
            D3DVIEWPORT9 v{};device->GetViewport(&v);
            device->SetDepthStencilSurface(nullptr);
            if(FAILED(device->SetRenderTarget(0,color.Get()))) {Reset();return;}
            device->SetDepthStencilSurface(depth.Get());v=Convert(v,true);device->SetViewport(&v);
            bound=true;
        }
        frame=true;refs=References()-external;
    }
    D3DRECT Rectangle(D3DRECT r) const {
        r.x1=LONG(std::lround(double(r.x1)*pw/lw));r.x2=LONG(std::lround(double(r.x2)*pw/lw));
        r.y1=LONG(std::lround(double(r.y1)*ph/lh));r.y2=LONG(std::lround(double(r.y2)*ph/lh));return r;
    }
    HRESULT SetViewport(const D3DVIEWPORT9* v) {
        if(!v)return D3DERR_INVALIDCALL;
        if(!bound)return device->SetViewport(v);
        if(v->X>lw || v->Y>lh || v->Width>lw-v->X || v->Height>lh-v->Y)return D3DERR_INVALIDCALL;
        auto physical=Convert(*v,true);return device->SetViewport(&physical);
    }
    HRESULT GetViewport(D3DVIEWPORT9* v) {
        HRESULT hr=device->GetViewport(v);if(SUCCEEDED(hr)&&bound)*v=Convert(*v,false);return hr;
    }
    IDirect3DSurface9* Target(IDirect3DSurface9* s) {
        if(!color)return s;
        bound=s==nativeColor.Get();return bound?color.Get():s;
    }
    IDirect3DSurface9* Depth(IDirect3DSurface9* s) {return bound && s==nativeDepth.Get()?depth.Get():s;}
    void LogicalSurface(IDirect3DSurface9*& s,bool z=false) {
        auto physical=z?depth.Get():color.Get();auto logical=z?nativeDepth.Get():nativeColor.Get();
        if(s && s==physical && logical){logical->AddRef();s->Release();s=logical;}
    }
    void Resolve(IDirect3DSurface9* requested) {
        if(frame && requested==nativeColor.Get())device->StretchRect(color.Get(),nullptr,nativeColor.Get(),nullptr,D3DTEXF_LINEAR);
    }
    void Fallback() {
        if(!bound)return;
        Resolve(nativeColor.Get());Reset();
    }
    // Gr2D uses untransformed XYZ quads. Preserve compatibility for callers
    // submitting screen-space UP vertices, including the D3D8 half pixel.
    const void* Vertices(const void* data,UINT count,UINT stride,std::vector<unsigned char>& storage) {
        DWORD fvf=0;device->GetFVF(&fvf);
        if(!bound || (fvf&D3DFVF_POSITION_MASK)!=D3DFVF_XYZRHW || !data || stride<16 || count>1000000)return data;
        storage.resize(size_t(count)*stride);memcpy(storage.data(),data,storage.size());
        for(UINT i=0;i<count;++i){float* p=reinterpret_cast<float*>(storage.data()+size_t(i)*stride);
            p[0]=float((p[0]+.5)*pw/lw-.5);p[1]=float((p[1]+.5)*ph/lh-.5);}
        return storage.data();
    }
    void BufferedVertices() {DWORD fvf=0;device->GetFVF(&fvf);if(bound && (fvf&D3DFVF_POSITION_MASK)==D3DFVF_XYZRHW)Fallback();}
    class SmoothScope {
        IDirect3DDevice9* d=nullptr;
        float constants[4]{};DWORD min=0,mag=0;
    public:
        SmoothScope(DirectOutput& owner,const void* vertices,UINT count,UINT stride) {
            if(!owner.bound || !owner.smooth || !vertices || count!=4 || stride!=24)return;
            auto device=owner.device;DWORD fvf=0;device->GetFVF(&fvf);
            if(fvf!=(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1))return;
            Ptr<IDirect3DPixelShader9> existing;device->GetPixelShader(&existing);if(existing)return;
            Ptr<IDirect3DBaseTexture9> base;device->GetTexture(0,&base);
            if(!base || base->GetType()!=D3DRTYPE_TEXTURE)return;
            D3DSURFACE_DESC desc{};static_cast<IDirect3DTexture9*>(base.Get())->GetLevelDesc(0,&desc);
            float bounds[4]={1e9f,1e9f,-1e9f,-1e9f};
            for(UINT i=0;i<4;++i){const float* p=reinterpret_cast<const float*>(static_cast<const char*>(vertices)+i*stride);
                bounds[0]=std::min(bounds[0],p[4]);bounds[1]=std::min(bounds[1],p[5]);
                bounds[2]=std::max(bounds[2],p[4]);bounds[3]=std::max(bounds[3],p[5]);}
            // Clamp to the valid source texel centers of each raw-canvas chunk.
            // Bilinear filtering must not mix in its unallocated padding.
            bounds[0]+=.5f/desc.Width;bounds[1]+=.5f/desc.Height;
            bounds[2]-=.5f/desc.Width;bounds[3]-=.5f/desc.Height;
            if(bounds[0]>bounds[2] || bounds[1]>bounds[3])return;
            d=device;d->GetPixelShaderConstantF(0,constants,1);
            d->GetSamplerState(0,D3DSAMP_MINFILTER,&min);d->GetSamplerState(0,D3DSAMP_MAGFILTER,&mag);
            d->SetPixelShaderConstantF(0,bounds,1);d->SetPixelShader(owner.smooth.Get());
            d->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);d->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
        }
        ~SmoothScope(){if(d){d->SetPixelShader(nullptr);d->SetPixelShaderConstantF(0,constants,1);
            d->SetSamplerState(0,D3DSAMP_MINFILTER,min);d->SetSamplerState(0,D3DSAMP_MAGFILTER,mag);}}
    };
};
}
