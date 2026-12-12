#include "ContentExclusions.h"
#include "HistoryRepository.h"
#include "HistoryViewRepository.h"
#include "SettingsStore.h"
#include "ApplicationBackend.h"
#include "ClipboardPayloadWriter.h"
#include "ClipboardCaptureSource.h"
#include "ClipboardLoadPort.h"
#include "CaptureStamp.h"
#include "FocusPastePolicy.h"
#include "ShortcutPolicy.h"
#include "TextModel.h"
#include "PairingSession.h"
#include <cassert>
#include <limits>
#include <type_traits>
int main(){
 using namespace dk;
 {
  std::size_t budget=4096;
  auto p=ContentPattern::compile(u"^ID[0-9]+\\s验证码\\d{6}$");
  assert(p&&p->search(u"ID17 验证码123456",budget).value());
  assert(!p->search(u"ID17 验证码12345",budget).value());
  auto q=ContentPattern::compile(u"ab*c?d\\.");
  assert(q&&q->search(u"xxabbbd.",budget).value()&&q->search(u"ad.",budget).value());
  assert(!q->search(u"ad!",budget).value());
  assert(!ContentPattern::compile(u"(?=x)")&&!ContentPattern::compile(u"[9-0]")&&!ContentPattern::compile(u".{999}"));
  auto cost=ContentPattern::compile(u"a*a*a*a*a*b");budget=128;
  assert(cost&&!cost->search(std::u16string(1000,u'a'),budget).has_value());
  LocalClipboardRecord rec;rec.source="win32:%41%20%42%2e%65%78%65";
  rec.named={{"CF_UNICODETEXT",{65,0,0,0}}};
  assert(!rules::allows(u"a b.exe=A",rec)&&rules::allows(u"other.exe=A",rec));
  rec.uncertainSource=true;assert(!rules::allows(u"other.exe=A",rec));
  rec.named={{"CF_TEXT",{65,0}}};assert(!rules::allows(u"*=A",rec));
  rec.named={{"CF_UNICODETEXT",{65,0}}};assert(!rules::allows(u"*=B",rec));
  rec.named={{"PNG",{1,2}}};assert(rules::allows(u"*=A",rec));
 }
 static_assert(sizeof(ClipId)==8);
 static_assert(std::has_virtual_destructor<IHistoryRepository>::value);
 static_assert(std::has_virtual_destructor<IHistoryViewRepository>::value);
 static_assert(std::has_virtual_destructor<IApplicationBackend>::value);
 static_assert(std::has_virtual_destructor<IHistoryReadSession>::value);
 static_assert(std::has_virtual_destructor<IClipboardPayloadWriter>::value);
 static_assert(std::has_virtual_destructor<IClipboardCaptureSource>::value);
 assert(appSettingKey(u"DasteLanguage")&&!appSettingKey(u"LegacyOption")&&!appSettingKey(u"Daste"));
 struct Writer: IClipboardPayloadWriter{int calls=0;ClipboardWriteResult writeValid(const ClipboardPayload&)noexcept override{++calls;return {ClipboardWriteStatus::written};}} writer;
 ClipboardPayload payload;assert(!writer.write(payload).written()&&writer.calls==0);
 assert(payload.add(ClipboardFormatId::unicodeText,{65,0,0,0})==ClipboardPayloadStatus::ok);
 assert(writer.write(payload).written()&&writer.calls==1);
 const auto large=std::numeric_limits<std::int64_t>::max();
 assert(validHistoryMutation({HistoryMutationKind::favorite,{large},0,true}));
 assert(validHistoryMutation({HistoryMutationKind::removeBoard,{1}}));
 assert(!validHistoryMutation({HistoryMutationKind::removeBoard,{1,2}}));
 assert(!validHistoryMutation({HistoryMutationKind::favorite,{1,1},0,true}));
 assert(!validHistoryMutation({static_cast<HistoryMutationKind>(999),{1}}));
 assert(!validHistoryMutation({HistoryMutationKind::moveBoard,{1},0}));
 assert(validHistoryMutation({HistoryMutationKind::moveBoard,{1},-1}));
 assert(validHistoryMutation({HistoryMutationKind::createBoard,{},0,false,u"\u4e2d\u6587"}));
 assert(!validHistoryMutation({HistoryMutationKind::createBoard,{1},0,false,u"Board"}));
 assert(validHistoryQuery({"",0,200}));
 assert(!validHistoryQuery({"",0,201}));
 assert(validClipboardLoad({{large},PasteMode::PlainText}));
 assert((CaptureStamp{42,7}.matches({42,7})));
 assert((!CaptureStamp{42,7}.matches({43,7})));
 core::TextEvent event{"e","device","object",1,{0x2d,0x4e,0,0}};
 assert(core::validTextEvent(event));
 event.bytes={0x3d,0xd8,0,0};
 assert(!core::validTextEvent(event));
}
