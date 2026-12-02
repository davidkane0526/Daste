#pragma once
#include <bitset>
#include <cstddef>
#include <algorithm>
namespace dk {
class PageSelection {
 static constexpr std::size_t limit=248,maxSelected=48;
 std::bitset<limit> selected_;
 std::size_t count_=0,anchor_=0;
public:
 void reset(std::size_t count) noexcept{count_=(std::min)(count,limit);selected_.reset();anchor_=0;if(count_)selected_.set(0);}
 bool contains(std::size_t i)const noexcept{return i<count_&&selected_[i];}
 std::size_t size()const noexcept{return selected_.count();}
 void click(std::size_t i,bool control=false,bool shift=false)noexcept{
  if(i>=count_)return;
  if(shift){if(!control)selected_.reset();for(auto k=(std::min)(anchor_,i);k<=(std::max)(anchor_,i)&&selected_.count()<maxSelected;++k)selected_.set(k);return;}
  if(!control){selected_.reset();selected_.set(i);}else{if(selected_[i]||selected_.count()<maxSelected)selected_.flip(i);if(selected_.none())selected_.set(i);}
  anchor_=i;
 }
 void all(std::size_t start=0)noexcept{selected_.reset();for(std::size_t i=start;i<count_&&i-start<maxSelected;++i)selected_.set(i);if(start<count_)anchor_=start;}
};
}
