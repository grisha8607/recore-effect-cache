#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <string>
#include <random>
#include "dirty_tiles.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <iomanip>
using Microsoft::WRL::ComPtr;
static void check(HRESULT h){if(FAILED(h)) throw std::runtime_error("HRESULT "+std::to_string((unsigned)h));}
constexpr int N=1024, W=1920,H=1080,T=16,R=48;
struct State {int x,y,light,camera;};
using recore::Rect;
Rect full(){return {0,0,N,N};}
std::vector<Rect> dirty(State old,State now){
 recore::DirtyTiles tiles(N,N,T);
 if(old.light!=now.light)tiles.invalidateAll();
 else if(old.x!=now.x||old.y!=now.y){
   auto footprint=[](State s){return Rect{s.x-R,s.y-R,s.x+R+1,s.y+R+1};};
   tiles.changed(footprint(old),footprint(now));
 }
 return tiles.rectangles();
}
const char* shadowShader=R"HLSL(
cbuffer Params:register(b0){int2 origin;int2 mover;int light;int camera;int2 unused;}
RWTexture2D<uint> shadow:register(u0);
uint coverage(int2 delta,int radius) {
 int d=dot(delta,delta), r2=radius*radius;
 return d>=r2?0:(uint)((r2-d)*255/r2);
}
[numthreads(16,16,1)]void main(uint3 t:SV_DispatchThreadID){
 int2 p=int2(t.xy)+origin;if(any(p>=1024))return;
 uint s=0;
 // Stationary world-space occluders, fixed map resolution and exact integer shading.
 [loop] for(int i=0;i<32;++i){
  int2 c=int2((137*i+39)%1024,(239*i+81)%1024)+int2(light,light/2);
  s=max(s,coverage(p-c,22+(i*13)%49));
 }
 s=max(s,coverage(p-mover,48));
 shadow[p]=s;
}
)HLSL";
const char* composeShader=R"HLSL(
cbuffer Params:register(b0){int2 origin;int2 mover;int light;int camera;int2 unused;}
Texture2D<uint> shadow:register(t0);RWTexture2D<uint> frame:register(u0);
[numthreads(16,16,1)]void main(uint3 t:SV_DispatchThreadID){
 if(t.x>=1920||t.y>=1080)return;
 int2 p=int2((t.x/2+camera)%1024,(t.y*1024/1080)%1024);
 uint s=shadow[p], shade=255-s*3/4;
 uint terrain=((p.x/24+p.y/24)%2)*20+110;
 uint r=terrain*shade/255, g=(terrain+40)*shade/255, b=(terrain-35)*shade/255;
 frame[t.xy]=r|(g<<8)|(b<<16)|0xff000000;
}
)HLSL";
struct Params {int ox,oy,x,y,light,camera,z1,z2;};
struct Surface {ComPtr<ID3D11Texture2D> tex,read;ComPtr<ID3D11UnorderedAccessView> uav;ComPtr<ID3D11ShaderResourceView> srv;int w,h;};
struct GPU {
 ComPtr<ID3D11Device>d; ComPtr<ID3D11DeviceContext>c;ComPtr<ID3D11ComputeShader>shadow,compose;ComPtr<ID3D11Buffer>cb;
 GPU(){
  D3D_FEATURE_LEVEL fl;
  check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,&fl,&c));
  ComPtr<IDXGIDevice> gd;ComPtr<IDXGIAdapter> ad;check(d.As(&gd));check(gd->GetAdapter(&ad));DXGI_ADAPTER_DESC desc;check(ad->GetDesc(&desc));std::wcout<<L"adapter="<<desc.Description<<L"\n";
  shadow=compile(shadowShader);compose=compile(composeShader);
  D3D11_BUFFER_DESC b{};b.ByteWidth=sizeof(Params);b.Usage=D3D11_USAGE_DEFAULT;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;check(d->CreateBuffer(&b,nullptr,&cb));
 }
 ComPtr<ID3D11ComputeShader> compile(const char*src){
  ComPtr<ID3DBlob> code,err;HRESULT h=D3DCompile(src,strlen(src),nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&err);
  if(FAILED(h)&&err)std::cerr<<(const char*)err->GetBufferPointer()<<"\n";
  check(h);ComPtr<ID3D11ComputeShader>s;check(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&s));return s;
 }
 Surface surface(int w,int h){
  Surface s{};s.w=w;s.h=h;D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.MipLevels=1;t.ArraySize=1;t.Format=DXGI_FORMAT_R32_UINT;t.SampleDesc.Count=1;t.Usage=D3D11_USAGE_DEFAULT;t.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
  check(d->CreateTexture2D(&t,nullptr,&s.tex));check(d->CreateUnorderedAccessView(s.tex.Get(),nullptr,&s.uav));check(d->CreateShaderResourceView(s.tex.Get(),nullptr,&s.srv));
  t.Usage=D3D11_USAGE_STAGING;t.BindFlags=0;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;check(d->CreateTexture2D(&t,nullptr,&s.read));return s;
 }
 void constants(State s,Rect r){Params p{r.x0,r.y0,s.x,s.y,s.light,s.camera,0,0};c->UpdateSubresource(cb.Get(),0,nullptr,&p,0,0);ID3D11Buffer*b=cb.Get();c->CSSetConstantBuffers(0,1,&b);}
 void shadowPass(Surface&s,State st,Rect r){
  if(r.x1<=r.x0||r.y1<=r.y0)return;
  constants(st,r);c->CSSetShader(shadow.Get(),nullptr,0);ID3D11UnorderedAccessView*u=s.uav.Get();c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
  c->Dispatch((r.x1-r.x0)/T,(r.y1-r.y0)/T,1);u=nullptr;c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
 }
 void composePass(Surface&s,Surface&f,State st){
  constants(st,full());c->CSSetShader(compose.Get(),nullptr,0);ID3D11UnorderedAccessView*u=f.uav.Get();ID3D11ShaderResourceView*t=s.srv.Get();c->CSSetShaderResources(0,1,&t);c->CSSetUnorderedAccessViews(0,1,&u,nullptr);c->Dispatch((W+T-1)/T,(H+T-1)/T,1);u=nullptr;t=nullptr;c->CSSetUnorderedAccessViews(0,1,&u,nullptr);c->CSSetShaderResources(0,1,&t);
 }
 ComPtr<ID3D11Query> query(D3D11_QUERY type){D3D11_QUERY_DESC q{type,0};ComPtr<ID3D11Query>r;check(d->CreateQuery(&q,&r));return r;}
 template<typename X> void wait(ID3D11Query*q,X&x){auto start=GetTickCount64();for(;;){auto r=c->GetData(q,&x,sizeof(x),0);if(r==S_OK)return;if(r!=S_FALSE)check(r);if(GetTickCount64()-start>10000)throw std::runtime_error("GPU timeout");Sleep(1);}}
 double measure(Surface&s,Surface&f,State st,const std::vector<Rect>& rs){
  auto dis=query(D3D11_QUERY_TIMESTAMP_DISJOINT),a=query(D3D11_QUERY_TIMESTAMP),b=query(D3D11_QUERY_TIMESTAMP);
  c->Begin(dis.Get());c->End(a.Get());for(auto r:rs)shadowPass(s,st,r);composePass(s,f,st);c->End(b.Get());c->End(dis.Get());c->Flush();
  D3D11_QUERY_DATA_TIMESTAMP_DISJOINT q{};UINT64 t0=0,t1=0;wait(dis.Get(),q);wait(a.Get(),t0);wait(b.Get(),t1);
  if(q.Disjoint||!q.Frequency)return -1;return double(t1-t0)*1000.0/double(q.Frequency);
 }
 size_t mismatches(Surface&a,Surface&b){
  c->CopyResource(a.read.Get(),a.tex.Get());c->CopyResource(b.read.Get(),b.tex.Get());
  D3D11_MAPPED_SUBRESOURCE ma{},mb{};check(c->Map(a.read.Get(),0,D3D11_MAP_READ,0,&ma));check(c->Map(b.read.Get(),0,D3D11_MAP_READ,0,&mb));size_t bad=0;
  for(int y=0;y<a.h;++y){auto pa=(const UINT*)((const char*)ma.pData+y*ma.RowPitch);auto pb=(const UINT*)((const char*)mb.pData+y*mb.RowPitch);for(int x=0;x<a.w;++x)bad+=(pa[x]!=pb[x]);}
  c->Unmap(b.read.Get(),0);c->Unmap(a.read.Get(),0);return bad;
 }
};
int main(){
 try{
  GPU g;auto a=g.surface(N,N),b=g.surface(N,N),fa=g.surface(W,H),fb=g.surface(W,H);
  State last{0,0,0,0};size_t errors=0;double sumA=0,sumB=0;int samples=0;uint64_t totalTexels=0;int frames=0; bool stress=(GetCommandLineW()&&wcsstr(GetCommandLineW(),L"--stress"));
  // warmup and cold cache are checked but not used in steady-state average.
  std::vector<State> seq={{250,250,0,0},{250,250,0,4},{250,250,0,9},{252,254,0,12},{258,257,0,20},{300,280,0,24},{300,280,0,30},{300,280,12,35},{301,281,12,40},{301,281,12,44},{1000,1000,12,49},{1023,1023,12,56},{1023,1023,12,60},{1023,1023,-9,65},{0,0,-9,72},{1,1,-9,80}};
  if(stress){std::mt19937 rng(9821);for(int i=0;i<80;i++){State s=seq.back();s.camera=(s.camera+7)%1024;if(i%4==0)s.light=int(rng()%101)-50;else if(i%4!=1){s.x=int(rng()%1024);s.y=int(rng()%1024);}seq.push_back(s);}}
  for(size_t i=0;i<seq.size();++i){
   State st=seq[i];auto rs=i==0?std::vector<Rect>{full()}:dirty(last,st);double x,y;
   if(i%2==0){x=g.measure(a,fa,st,{full()});y=g.measure(b,fb,st,rs);}else{y=g.measure(b,fb,st,rs);x=g.measure(a,fa,st,{full()});}
   auto bad=g.mismatches(a,b)+g.mismatches(fa,fb);errors+=bad;
   uint64_t texels=0;for(auto r:rs)texels+=uint64_t(r.x1-r.x0)*(r.y1-r.y0);
   std::cout<<"frame "<<i<<" updated="<<texels<<" reference_ms="<<std::fixed<<std::setprecision(3)<<x<<" cached_ms="<<y<<" mismatches="<<bad<<"\n";
   if(i>0){++frames;totalTexels+=texels;if(x>0&&y>0){sumA+=x;sumB+=y;++samples;}}
   last=st;
  }
  std::cout<<"verified_frames="<<seq.size()<<" mismatched_pixels="<<errors<<" timestamp_pairs="<<samples<<" dirty_texel_fraction="<<(double(totalTexels)/(frames*N*N))<<"\n";
  if(samples)std::cout<<"reference_mean_ms="<<sumA/samples<<" cached_mean_ms="<<sumB/samples<<" gpu_time_saved_percent="<<100*(1-sumB/sumA)<<"\n";
  return errors||!samples?2:0;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}

