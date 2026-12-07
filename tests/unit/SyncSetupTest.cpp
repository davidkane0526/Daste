#include "SyncSetup.h"
#include <cassert>
int main(){
 using namespace dk::core;
 SyncSetup setup;std::string a(64,'a'),b(64,'b');
 assert(!setup.add({{"bad/id",a},"PC"}));assert(!setup.add({{"pc","bad"},"PC"}));
 assert(!setup.add({{"pc",a},""}));assert(setup.add({{"pc",a},"PC"}));
 assert(!setup.add({{"pc",b},"Duplicate ID"}));assert(!setup.add({{"other",a},"Duplicate pin"}));
 assert(setup.add({{"other",b},"Other"}));assert(!setup.rename(0,"Bad\nName"));assert(setup.rename(0,"Laptop"));
 assert(setup.drafts()[0].name=="Laptop"&&setup.drafts()[0].device.pin==a);
 assert(!setup.remove(2));assert(setup.remove(1));assert(setup.drafts().size()==1);
 for(std::size_t i=1;i<SyncSetup::limit;++i)assert(setup.add({{"pc"+std::to_string(i),std::string(64,char('0'+i))},"PC"}));
 assert(!setup.add({{"extra",std::string(64,'f')},"PC"}));setup.clear();assert(setup.drafts().empty());
}
