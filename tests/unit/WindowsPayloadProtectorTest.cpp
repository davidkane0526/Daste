#include "WindowsPayloadProtector.h"
#include <cassert>
#include <cstdint>
#include <vector>
int main(){
 dk::sync::win::WindowsPayloadProtector p;
 std::vector<std::uint8_t> input{'D','C','P','1',1,2,3,4,5};
 auto encrypted=p.protect(input);assert(encrypted&&!encrypted->empty()&&*encrypted!=input);
 auto plain=p.unprotect(*encrypted);assert(plain&&*plain==input);
 auto damaged=*encrypted;damaged[damaged.size()/2]^=0x40;assert(!p.unprotect(damaged));
 assert(!p.protect({}));assert(!p.unprotect({}));
 std::vector<std::uint8_t> tooLarge(dk::sync::payloadLimit+1,7);assert(!p.protect(tooLarge));
}
