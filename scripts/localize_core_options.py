"""Supplement the pinned Ditto Simplified Chinese XML without removing attribution."""
import re
from xml.sax.saxutils import escape, quoteattr

def localized_chinese(text):
    def put(section, key, english, chinese):
        nonlocal text
        begin='<'+section+'>'
        end='</'+section+'>'
        if text.count(begin)!=1 or text.count(end)!=1:
            raise ValueError('Missing language section '+section)
        left,right=text.split(begin,1)
        body,tail=right.split(end,1)
        pattern=r'(<Item\b[^>]*\bID\s*=\s*'+re.escape('"'+str(key)+'"')+r'[^>]*>)[\s\S]*?(</Item>)'
        matches=list(re.finditer(pattern,body))
        if len(matches)>1: raise ValueError('Ambiguous language ID '+str(key))
        if matches:
            body=re.sub(pattern,lambda m:m[1]+escape(chinese)+m[2],body,count=1)
        else:
            body+='\t<Item English_Text = '+quoteattr(english)+' ID = '+quoteattr(str(key))+'>'+escape(chinese)+'</Item>\n\t'
        text=left+begin+body+end+tail
    general='Ditto_Options_General'
    for key,english,chinese in [
        (2004,'Start Ditto on System Startup','开机自动启动 Daste'),
        (2008,'Maximum Number of Saved Copies','保存记录上限'),
        (2009,'Paste Entries Expire after','记录保留期限'),
        (2175,'Preview','预览'),
        (2172,'Privacy Policy','隐私政策'),
    ]: put(general,key,english,chinese)
    for i,base in [(4,2110),(5,2120)]:
        section='Ditto_Options_CopyBuffers'
        for offset in (0,2,4): put(section,base+offset,'Win','Win')
        for offset,english,chinese in [(5,'Copy','复制'),(6,'Paste','粘贴'),(7,'Cut','剪切'),(8,'Copy Buffer '+str(i),'复制缓冲区 '+str(i))]:
            put(section,base+offset,english,chinese)
        put(section,1041+i,'Play Sound on Copy','复制时播放声音')
    strings='Ditto_String_Table'
    for key,english,chinese in [
        ('DasteOptionsTitle','Options','设置'),
        ('DasteChineseName','Chinese Simplified','简体中文'),
        ('DasteEnglishName','English','英语'),
        ('DasteFontFormat','Font - %s (%d)','字体 - %s (%d)'),
        ('CopyBuffers','Copy Buffers','复制缓冲区'),
        ('KeyboardShortcutsTitle','Keyboard Shortcuts','快捷键'),
        ('QuickPasteKeyboardTitle','Quick Paste Keyboard','快捷粘贴'),
        ('FriendsTitle','Friends','好友'),
        ('AboutTitle','About','关于'),
        ('DasteClick','Click','单击'),
        ('DasteDoubleClick','Double Click','双击'),
        ('DasteRightClick','Right Click','右键单击'),
        ('DasteMiddleClick','Middle Click','中键单击'),
        ('DasteVersion','    Version ','    版本 '),
        ('DasteSqliteVersion','    Sqlite Version ','    SQLite 版本 '),
        ('DasteExePath','    Exe Path ','    程序路径 '),
        ('DasteDbPath','    DB Path ','    数据库路径 '),
        ('Daste64Bit',' 64bit',' 64 位'),
        ('Daste32Bit',' 32bit',' 32 位'),
        ('DasteCredits','Credits','贡献者'),
        ('DasteAddins','Addins','扩展组件'),
        ('DasteConnectClipboard','Connect To Clipboard','连接剪贴板'),
        ('DasteDisconnectClipboard','Disconnect from Clipboard.','断开剪贴板连接'),
    ]: put(strings,key,english,chinese)
    # Visible Chinese translation bodies only; preserve English lookup keys,
    # XML IDs, project credits and URLs. Do not change actual Ditto.db names.
    def brand(m):
        value=m.group(2)
        if any(x in value.lower() for x in ('http','copyright','license','gpl','.db','dao','sqlite')):return m.group(0)
        return m.group(1)+re.sub(r'\bDitto\b','Daste',value)+m.group(3)
    return re.sub(r'(<Item\b[^>]*>)([^<]*)(</Item>)',brand,text)
