#include "UiStyle.h"
#include <fstream>
#include <string>
int main(int argc,char** argv){
 if(argc!=2)return 2;
 std::ifstream file(argv[1],std::ios::binary);if(!file)return 2;
 std::string data(dk::uiConfigMaxBytes+1,'\0');file.read(data.data(),static_cast<std::streamsize>(data.size()));data.resize(static_cast<std::size_t>(file.gcount()));
 dk::UiStyle style;return dk::parseUiStyle(data,style)?0:1;
}
