#include "PreviewContent.h"
#include "ReadableHtml.h"
#include <cassert>
int main(){
 std::vector<std::uint8_t> b(20);b[0]=20;b[16]=1;
 auto add=[&](char16_t c){b.push_back(c&255);b.push_back(c>>8);};
 for(auto c:std::u16string(u"C:\\test.txt"))add(c);add(0);
 for(auto c:std::u16string(u"\\\\server\\file"))add(c);add(0);add(0);
 auto list=dk::dropFiles(b.data(),b.size());assert(list.names.size()==2&&list.names[0]==u"C:\\test.txt");
 assert(dk::dropFiles(b.data(),b.size()-2).names.empty());b[16]=0;assert(dk::dropFiles(b.data(),b.size()).names.empty());b[16]=1;b[0]=21;assert(dk::dropFiles(b.data(),b.size()).names.empty());
 auto spans=dk::codeSpans(L"def f():\n return \"return\" # comment");
 assert(spans.size()==3&&spans[0].start==0&&spans[0].length==3&&spans[2].comment);
 assert(dk::codeSpans(L"returning").empty());
 assert(dk::readableHtml("Version:1.0\r\n<!--StartFragment--><h2>Heading &amp; notes</h2><p>First <b>line</b><br>Second</p><ul><li>One</li><li>Two</li></ul><!--EndFragment-->")=="Heading & notes\nFirst line\nSecond\n- One\n- Two");
 assert(dk::readableHtml("<a href=\"https://example.org/?x=>\">Link</a>")=="Link");
 assert(dk::readableHtml("<script>alert(1)</script>").empty());
 assert(dk::readableHtml("<img src=\"https://example.org\">").empty());
 assert(dk::readableHtml("<p incomplete=\"").empty());
 assert(dk::readableHtml("Version:1.0\r\nnot a fragment").empty());
 assert(dk::readableHtml(std::string(65537,'x')).empty());
 assert(dk::previewNewlines(L"a\nb\r\nc\rd")==L"a\r\nb\r\nc\r\nd");
}
