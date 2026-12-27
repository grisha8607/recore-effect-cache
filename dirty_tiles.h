#pragma once
#include <algorithm>
#include <vector>
#include <cstdint>
namespace recore {
struct Rect {int x0,y0,x1,y1;};
inline bool empty(Rect a){return a.x0>=a.x1||a.y0>=a.y1;}
// Caller must supply conservative effect-space footprints for every changed dependency.
// Unknown dependencies or global changes must invalidate everything; never reuse on a guess.
class DirtyTiles {
 int w_,h_,t_,nx_,ny_;
 std::vector<uint8_t> bits_;
public:
 DirtyTiles(int w,int h,int tile):w_(w),h_(h),t_(tile),nx_((w+tile-1)/tile),ny_((h+tile-1)/tile),bits_(nx_*ny_){}
 void invalidateAll(){std::fill(bits_.begin(),bits_.end(),1);}
 void invalidate(Rect a){
  a.x0=std::clamp(a.x0,0,w_);a.x1=std::clamp(a.x1,0,w_);
  a.y0=std::clamp(a.y0,0,h_);a.y1=std::clamp(a.y1,0,h_);
  if(empty(a))return;
  for(int y=a.y0/t_;y<(a.y1+t_-1)/t_;++y)for(int x=a.x0/t_;x<(a.x1+t_-1)/t_;++x)bits_[y*nx_+x]=1;
 }
 void changed(Rect previous,Rect next){invalidate(previous);invalidate(next);}
 std::vector<Rect> rectangles()const{
  if(std::all_of(bits_.begin(),bits_.end(),[](uint8_t b){return b!=0;}))return {{0,0,w_,h_}};
  std::vector<Rect> ret;
  for(int y=0;y<ny_;++y)for(int x=0;x<nx_;){
   if(!bits_[y*nx_+x]){++x;continue;}
   int left=x;while(x<nx_&&bits_[y*nx_+x])++x;
   Rect r{left*t_,y*t_,std::min(w_,x*t_),std::min(h_,(y+1)*t_)};
   auto it=std::find_if(ret.begin(),ret.end(),[&](Rect q){return q.x0==r.x0&&q.x1==r.x1&&q.y1==r.y0;});
   if(it==ret.end())ret.push_back(r);else it->y1=r.y1;
  }
  return ret;
 }
};
}

