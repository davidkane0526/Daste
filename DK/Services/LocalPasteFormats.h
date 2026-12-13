#pragma once
#include "../Core/LocalNamedClipboard.h"
#include "../Core/FileDrop.h"
#include <algorithm>
#include <string_view>

namespace dk::local_paste {
// Capture prefers Unicode for descriptions. Word can choose that first
// representation on paste and lose list levels, links and emphasis.
inline void preferRichText(std::string_view source,LocalNamedFormats& formats){
 if(formats.empty())return;
 // Word exports a standalone embedded OLE object (e.g. Excel.Sheet.12) with
 // Embedded Object (TYMED_ISTORAGE), self-contained Rich Text Format (\objemb),
 // and a transient HTML Format <img> preview. When pasted from a foreign
 // clipboard owner, Word prefers HTML Format over RTF and degrades the editable
 // OLE object into a static picture. Omit the lossy HTML projection on replay
 // (the archive remains intact) and promote the OLE + RTF representations.
 if(source=="win32:winword.exe"){
  const bool hasEmbeddedStorage=std::any_of(formats.begin(),formats.end(),[](const auto& f){
   return f.name=="Daste.Media.V1/Storage/Embedded Object";
  });
  const bool hasRtf=std::any_of(formats.begin(),formats.end(),[](const auto& f){
   return f.name=="Rich Text Format";
  });
  const bool hasUnicode=std::any_of(formats.begin(),formats.end(),[](const auto& f){
   return f.name=="CF_UNICODETEXT";
  });
  if(hasEmbeddedStorage&&hasRtf&&!hasUnicode){
   std::erase_if(formats,[](const auto& f){return f.name=="HTML Format";});
   std::stable_partition(formats.begin(),formats.end(),[](const auto& f){
    return f.name=="Rich Text Format"||f.name=="Daste.Media.V1/Storage/Embedded Object"||f.name=="Object Descriptor";
   });
   return;
  }
 }
 if(formats.front().name!="CF_UNICODETEXT")return;
 if(source=="win32:winword.exe"){
  const auto rtf=std::find_if(formats.begin(),formats.end(),[](const auto& f){return f.name=="Rich Text Format";});
  if(rtf!=formats.end()){std::rotate(formats.begin(),rtf,rtf+1);return;}
 }
 // When a clip carries OLE compound storage (e.g. OriginLab Copy Page or
 // Excel/Word embedded object), capture rotated CF_UNICODETEXT to ordinal 0
 // for summary extraction; restore OLE compound formats ahead of CF_UNICODETEXT
 // on paste so OLE containers paste the editable object rather than a caption.
 const bool hasStorage=std::any_of(formats.begin(),formats.end(),[](const auto& f){
  return f.name.rfind("Daste.Media.V1/Storage/",0)==0;
 });
 if(hasStorage&&source!="win32:excel.exe"){
  std::stable_partition(formats.begin(),formats.end(),[](const auto& f){
   return f.name.rfind("Daste.Media.V1/Storage/",0)==0||f.name=="Object Descriptor"||f.name=="Link Source Descriptor"||f.name=="Daste.Media.V1/EnhancedMetafile"||f.name=="Daste.Media.V1/Metafile"||f.name=="Rich Text Format";
  });
 }
}

// Ditto's symbolic GDI names do not describe the serialized native media
// used by Daste. Keep the archive intact and never replay stale handles.
inline bool handleOnly(std::string_view name) noexcept {
 return name=="CF_BITMAP" || name=="CF_METAFILEPICT";
}
inline bool requiresProjection(std::string_view name) noexcept {
 return handleOnly(name) || name=="FileGroupDescriptorW";
}

inline void selectReplayable(LocalNamedFormats& formats) {
 // Only use another original rich representation. Never silently fall
 // back to plain text or bypass the writer's other format checks.
 const bool rich=std::any_of(formats.begin(),formats.end(),[](const auto& f){
  return f.name=="CF_DIB" || f.name=="CF_DIBV5" || f.name=="Rich Text Format" || f.name=="HTML Format";
 });
 // Explorer may include a descriptor without indexed virtual contents.
 // Only omit it alongside a complete, independent Unicode file drop.
 const bool fileDrop=std::any_of(formats.begin(),formats.end(),[](const auto& f){
  if(f.name!="CF_HDROP")return false;
  const auto files=dropFiles(f.bytes.data(),f.bytes.size());
  return !files.truncated&&!files.names.empty();
 })&&std::none_of(formats.begin(),formats.end(),[](const auto& f){return f.name=="FileContents";});
 std::erase_if(formats,[&](const auto& f){
  return (rich&&handleOnly(f.name))||(fileDrop&&f.name=="FileGroupDescriptorW");
 });
}
}
