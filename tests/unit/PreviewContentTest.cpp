#include "PreviewContent.h"
#include "../../DK/Services/AiTextContract.h"
#include "ReadableHtml.h"
#include "SafeTextRtf.h"
#include <cassert>
int main(){
 using dk::TextTransform;
 assert(dk::aiJsonQuote(L"a\"\\\r\n")==L"\"a\\\"\\\\\\u000d\\u000a\"");
 assert(!dk::aiKeyValid(L"abc\r\nInjected: x"));
 assert(dk::aiKeyValid(L"")&&dk::aiKeyValid(L"local-test-key"));
 assert(dk::aiRequestBody(L"test-model",L"literal \"text\"",21).find(L"literal \\\"text\\\"")!=std::wstring::npos);
 assert(dk::aiRequestBody(L"test",std::wstring(8193,L'x'),21).empty());
 std::wstring ai;
 assert(dk::aiResponseText(LR"({"id":"x","choices":[{"index":0,"message":{"role":"assistant","content":"hello\n\u4e2d"}}]})",ai)&&ai==L"hello\n\u4e2d");
 assert(!dk::aiResponseText(LR"({"choices":[{"message":{"content":null}}]})",ai));
 assert(!dk::aiResponseText(LR"({"choices":[{"message":{"content":"a","content":"b"}}]})",ai));
 assert(!dk::aiResponseText(LR"({"choices":[{"message":{"content":"\u0000"}}]})",ai));
 assert(!dk::aiResponseText(LR"({"choices":[{"message":{"content":"\ud800"}}]})",ai));
 auto reading=dk::makeReadingView(L"# Heading\r\n- item\n\x60\x60\x60python\nreturn 1\n\x60\x60\x60\nliteral <img src=x>",true);
 assert(reading.text==L"Heading\r\u2022 item\rreturn 1\rliteral <img src=x>");
 assert(reading.spans.size()==3&&reading.spans[0].style==dk::ReadingStyle::heading&&reading.spans[0].length==7);
 assert(reading.spans[2].style==dk::ReadingStyle::keyword&&reading.text.substr(reading.spans[2].start,reading.spans[2].length)==L"return");
 auto codeView=dk::makeReadingView(L"def f():\r\n return 1 # comment",false);
 assert(codeView.text==L"def f():\r return 1 # comment");
 assert(dk::makeReadingView(std::wstring(65537,L'x'),true).text.empty());
 std::wstring json=L"unchanged";
 assert(dk::formatJsonText(LR"({"a":[1,true,null],"a":-0.001e+99,"s":"a b \" \\ \u4e2d"})",true,json));
 std::wstring compact;
 assert(dk::formatJsonText(json,false,compact));
 assert(compact==LR"({"a":[1,true,null],"a":-0.001e+99,"s":"a b \" \\ \u4e2d"})");
 assert(dk::formatJsonText(L" { \"a\" : [ ] } ",true,json)&&json==L"{\r\n  \"a\": []\r\n}");
 assert(dk::formatJsonText(L" 900719925474099312345 ",false,json)&&json==L"900719925474099312345");
 for(auto bad:{L"{\"a\":1,}",L"[01]",L"[1e+]",L"{\"a\":}",L"true false",L"\"\\q\"",L"\"\\u12xx\"",L"[1.]",L"[1,,2]",L"//comment\n{}"}){
  json=L"unchanged";assert(!dk::formatJsonText(bad,true,json)&&json==L"unchanged");
 }
 assert(!dk::formatJsonText(std::wstring(34,L'[')+L"0"+std::wstring(34,L']'),true,json));
 assert(!dk::formatJsonText(std::wstring(65537,L' '),true,json));
 assert(dk::transformSelection(L" \t abc  \r\n",TextTransform::trim)==L"abc");
 assert(dk::transformSelection(L" \t",TextTransform::trim).empty());
 assert(dk::transformSelection(L"aBc\u4e2d09",TextTransform::upper)==L"ABC\u4e2d09");
 assert(dk::transformSelection(L"aBc\u4e2d09",TextTransform::lower)==L"abc\u4e2d09");
 assert(dk::transformSelection(L"ID 123-45 \uff10\uff19",TextTransform::maskDigits)==L"ID ***-** **");
 assert(dk::transformSelection(L" a  b ",TextTransform::maskDigits)==L" a  b ");
 assert(dk::safeTextRtf(R"({\rtf1\ansi{\fonttbl{\f0\fswiss Arial;}}{\colortbl;\red255\green0\blue0;}\pard\f0\fs24 \b Bold\b0\par\cf1 Red})"));
 assert(dk::safeTextRtf(R"({\rtf1\ansi\uc1 \u20013? \{x\} \'e9})"));
 assert(!dk::safeTextRtf(R"({\rtf1{\object x}})"));
 assert(!dk::safeTextRtf(R"({\rtf1{\field{\*\fldinst HYPERLINK}}})"));
 assert(!dk::safeTextRtf(R"({\rtf1\bin3 abc})"));
 assert(!dk::safeTextRtf(R"({\rtf1\fs9999 x})"));
 assert(!dk::safeTextRtf(R"({\rtf1\par x}trailing})"));
 assert(!dk::safeTextRtf(R"({\rtf1\unknown x})"));
 assert(!dk::safeTextRtf(std::string(65537,'x')));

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
