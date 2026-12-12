#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace dk {
// A deliberately small regular language. Keep every possible position in
// parallel, with no recursion, backtracking or unbounded repetition expansion.
class ContentPattern {
 static constexpr std::size_t limit=128;
 struct Atom {
  char16_t kind=0;
  bool optional=false,repeat=false,negated=false;
  std::vector<std::pair<char16_t,char16_t>> ranges;
  bool accepts(char16_t c)const noexcept{
   if(kind==u'.')return true;
   if(kind==u'd')return c>=u'0'&&c<=u'9';
   if(kind==u's')return c==u' '||(c>=9&&c<=13);
   if(kind==u'w')return c==u'_'||(c>=u'0'&&c<=u'9')||(c>=u'A'&&c<=u'Z')||(c>=u'a'&&c<=u'z');
   for(auto [lo,hi]:ranges)if(c>=lo&&c<=hi)return !negated;
   return negated;
  }
 };
 bool start_=false,end_=false;
 std::vector<Atom> atoms_;
public:
 static std::optional<ContentPattern> compile(std::u16string_view input){
  if(input.empty()||input.size()>256||input.find(u'\0')!=input.npos)return {};
  ContentPattern result;
  if(input.front()==u'^'){result.start_=true;input.remove_prefix(1);}
  auto take=[&](){auto c=input.front();input.remove_prefix(1);return c;};
  constexpr std::u16string_view special=u"^$.*+?[]{}()|\\";
  while(!input.empty()){
   auto c=take();
   if(c==u'$'&&input.empty()){result.end_=true;break;}
   Atom a;
   if(c==u'['){
    if(input.starts_with(u"^")){a.negated=true;take();}
    while(!input.empty()&&input.front()!=u']'){
     auto lo=take(),hi=lo;
     if(input.size()>=2&&input.front()==u'-'&&input[1]!=u']'){take();hi=take();}
     if(hi<lo||lo==u'\\'||hi==u'\\'||a.ranges.size()>=16)return {};
     a.ranges.emplace_back(lo,hi);
    }
    if(a.ranges.empty()||input.empty()||take()!=u']')return {};
   }else if(c==u'.')a.kind=c;
   else if(c==u'\\'){
    if(input.empty())return {};
    c=take();
    if(c==u'd'||c==u's'||c==u'w')a.kind=c;
    else{
     if(c==u'n')c=u'\n';else if(c==u'r')c=u'\r';else if(c==u't')c=u'\t';
     else if(special.find(c)==special.npos)return {};
     a.ranges.emplace_back(c,c);
    }
   }else{
    if(special.find(c)!=special.npos)return {};
    a.ranges.emplace_back(c,c);
   }
   unsigned copies=1;
   if(input.starts_with(u"{")){
    take();copies=0;
    while(!input.empty()&&input.front()>=u'0'&&input.front()<=u'9'){
     copies=copies*10+take()-u'0';if(copies>limit)return {};
    }
    if(!copies||input.empty()||take()!=u'}')return {};
   }else if(!input.empty()&&(input.front()==u'+'||input.front()==u'*'||input.front()==u'?')){
    const auto q=take();a.optional=q!=u'+';a.repeat=q!=u'?';
   }
   if(result.atoms_.size()+copies>limit)return {};
   result.atoms_.insert(result.atoms_.end(),copies,a);
  }
  if(result.atoms_.empty())return {};
  return result;
 }
 // Wildcards match the entire value. SQLite lower() folds ASCII on both sides.
 static std::optional<ContentPattern> wildcard(std::u16string_view input){
  if(input.empty()||input.size()>limit)return {};
  ContentPattern result;
  result.start_=result.end_=true;
  for(auto c:input){
   Atom a;
   if(c==u'*'||c==u'?')a.kind=u'.';
   else a.ranges.emplace_back(c,c);
   a.optional=a.repeat=c==u'*';
   result.atoms_.push_back(std::move(a));
  }
  return result;
 }
 // Exhausting the shared budget is distinct from a non-match.
 std::optional<bool> search(std::u16string_view text,std::size_t& budget,const std::atomic_bool* cancel=nullptr)const noexcept{
  const auto n=atoms_.size();
  std::array<bool,limit+1> active{},next{};
  for(std::size_t at=0;;++at){
   if(budget<n||(cancel&&at%1024==0&&cancel->load(std::memory_order_relaxed)))return {};
   budget-=n;
   if(!at||!start_)active[0]=true;
   for(std::size_t i=0;i<n;++i)if(active[i]&&atoms_[i].optional)active[i+1]=true;
   if(active[n]&&(!end_||at==text.size()))return true;
   if(at==text.size())return false;
   next.fill(false);
   for(std::size_t i=0;i<n;++i)if(active[i]&&atoms_[i].accepts(text[at])){
    next[i+1]=true;if(atoms_[i].repeat)next[i]=true;
   }
   active=next;
  }
 }
};
}
