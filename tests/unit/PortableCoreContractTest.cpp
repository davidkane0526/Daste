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
