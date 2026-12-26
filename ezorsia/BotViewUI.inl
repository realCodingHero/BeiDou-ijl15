// Bot list page of the Maple Helper, the teleport confirmation it shares with the native
// character info window (CUIUserInfo), and the place panel added under that window's footer.
// Included by MapleHelperUI.inl inside its anonymous namespace. The server owns every rule and
// price: a teleport always asks for a fresh quote first, then sends back what was confirmed.

struct BotPlace {int id=0,map=0,channel=0,flags=0;int64_t cost=0;std::wstring name,mapName,reason;};
// v83 AvatarLook: a 12-byte reference-counted header, then packed fields (see 0x004E749A).
#pragma pack(push,1)
struct NativeLook {
    unsigned char header[12];unsigned char gender;int skin,face,cashWeapon,equips[52],covered[52],pets[3];
};
#pragma pack(pop)
static_assert(offsetof(NativeLook,equips)==0x19 && offsetof(NativeLook,covered)==0xE9 && sizeof(NativeLook)==0x1C5,"v83 AvatarLook layout");
struct BotViewState {
    std::vector<MapleProtocol::Row> rows;int online=0,channel=0;std::wstring note;bool loaded=false;DWORD lastRefresh=0;
    // The character whose info window opens next (or is open), with the look for other maps.
    BotPlace profile;NativeLook look{};
    // Confirmation: the quote, the request being waited for and what went wrong.
    BotPlace ask;int waiting=0;DWORD waitingSince=0;bool confirming=false;std::wstring error;
    // Filters and sorting are local to this view. job: 0 all, 1 beginner, 2..6 the five classes.
    // focus: 0 none, 1 name, 2 lowest level, 3 highest level. shown holds indexes into rows.
    std::wstring search,levels[2];int job=0,focus=0;bool sortJob=false,ascending=false;std::vector<int> shown;
    // What the input method is composing for the name box, and the page of words it offers.
    std::wstring composing;std::vector<std::wstring> words;int firstWord=0,chosenWord=0;
};
BotViewState botView;
int BotsWaiting(){return botView.waiting;}

// ---- Name box ---------------------------------------------------------------------------
// The native edit control gets its text from CWndMan: while one has focus the DirectInput
// keyboard is released, the IME is on, typed text and IME results arrive in OnIMEResult and
// key messages are only passed on to a CCtrlEdit. The name box takes the same route.
constexpr DWORD WndManInstance=0x00BEC20C,InputSystemInstance=0x00BEC33C,EditClass=0x00BED5EC,PlainImeResult=0x0042870C;
void NativeTextInput(bool on) {
    auto manager=*reinterpret_cast<unsigned char**>(WndManInstance);if(!manager)return;
    auto keyboard=*reinterpret_cast<void**>(InputSystemInstance);void* own=helperWindow.native+4;
    auto& focus=*reinterpret_cast<void**>(manager+0x88);
    using Plain=void(__thiscall*)(void*);using Flag=void(__thiscall*)(void*,int);using Focus=void(__thiscall*)(void*,void*);
    if(on && focus!=own)reinterpret_cast<Focus>(0x009E3264)(manager,own);
    // An edit control that has just taken over already set all of this for itself.
    if(!on && focus && focus!=own && (*reinterpret_cast<void***>(focus))[15]!=reinterpret_cast<void*>(PlainImeResult))return;
    reinterpret_cast<Plain>(0x009E85E7)(manager); // drop an unfinished composition
    reinterpret_cast<Flag>(0x009E85F3)(manager,on);
    if(keyboard)reinterpret_cast<Flag>(0x0059A231)(keyboard,!on);
}
void (*BotTextInput)(bool)=NativeTextInput; // tests swap it out
void BotFocus(int box) {
    if(botView.focus==box)return;
    bool was=botView.focus==1;botView.focus=box;botView.composing.clear();botView.words.clear();
    if(was!=(box==1))BotTextInput(box==1);
    HelperDirty();
}
bool BotTyping(){return botView.focus==1;}
void BotsReset() {
    BotFocus(0);botView.search.clear();botView.levels[0].clear();botView.levels[1].clear();botView.job=0;
    botView.loaded=false;botView.rows.clear();botView.lastRefresh=GetTickCount();
}
// Reads the live IME as Unicode, so the system code page does not matter.
std::wstring ImeText(DWORD part) {
    if(!liveResources)return {};
    auto manager=*reinterpret_cast<unsigned char**>(WndManInstance);HWND window=manager?*reinterpret_cast<HWND*>(manager+0xAC):nullptr;
    HIMC ime=window?ImmGetContext(window):nullptr;if(!ime)return {};
    std::wstring text;LONG bytes=ImmGetCompositionStringW(ime,part,nullptr,0);
    if(bytes>0){text.resize(bytes/sizeof(wchar_t));ImmGetCompositionStringW(ime,part,&text[0],bytes);}
    ImmReleaseContext(window,ime);return text;
}
std::vector<std::wstring> ImeWords(int first,int count) {
    std::vector<std::wstring> words;if(!liveResources)return words;
    auto manager=*reinterpret_cast<unsigned char**>(WndManInstance);HWND window=manager?*reinterpret_cast<HWND*>(manager+0xAC):nullptr;
    HIMC ime=window?ImmGetContext(window):nullptr;if(!ime)return words;
    DWORD size=ImmGetCandidateListW(ime,0,nullptr,0);
    if(size>=sizeof(CANDIDATELIST)) {
        std::vector<DWORD> buffer(size/sizeof(DWORD)+2);auto list=reinterpret_cast<CANDIDATELIST*>(buffer.data());
        if(ImmGetCandidateListW(ime,0,list,size))
            for(int i=first;i<first+count && i<int(list->dwCount);++i)
                if(list->dwOffset[i]<size)words.push_back(reinterpret_cast<const wchar_t*>(reinterpret_cast<const char*>(list)+list->dwOffset[i]));
    }
    ImmReleaseContext(window,ime);return words;
}
std::wstring FromNative(const char* text) {
    UINT page=Client::SwitchChinese?936:CP_ACP;int size=text?int(strlen(text)):0;
    std::wstring out(MultiByteToWideChar(page,0,text,size,nullptr,0),L'\0');
    if(!out.empty())MultiByteToWideChar(page,0,text,size,&out[0],int(out.size()));
    return out;
}
void BotSearchChanged(){helper.offset=0;HelperDirty();}
void BotText(const std::wstring& text) {
    botView.composing.clear();botView.words.clear();
    for(auto c:text)if(c>L' ' && c!=0x7F && botView.search.size()<12)botView.search+=c; // names have at most 12 letters
    BotSearchChanged();
}
void __fastcall BotImeResult(void* input,void*,const char* text) {
    if(input!=helperWindow.native+4 || !BotTyping() || !text)return;
    bool typed=text[0] && !text[1] && static_cast<unsigned char>(text[0])<0x80; // one plain key, not an IME result
    auto unicode=typed || !text[0]?std::wstring():ImeText(GCS_RESULTSTR);
    BotText(unicode.empty()?FromNative(text):unicode);
}
// ZList<ZXString<char>>: the count at +8, the first item at +12; the block before an item links the next.
void __fastcall BotImeComposing(void* input,void*,const char* text,void*,unsigned,int,void* list,int first,int count,int chosen) {
    if(input!=helperWindow.native+4 || !BotTyping())return;
    auto unicode=text && text[0]?ImeText(GCS_COMPSTR):std::wstring();
    botView.composing=unicode.empty()?FromNative(text):unicode;botView.words.clear();
    int total=list?*reinterpret_cast<int*>(static_cast<char*>(list)+8):0;
    if(total>0 && first>=0) {
        total=(std::min)(total,10);botView.words=ImeWords(first,total);
        if(botView.words.empty()) {
            auto item=*reinterpret_cast<char**>(static_cast<char*>(list)+12);
            for(int i=0;i<total && item;++i){botView.words.push_back(FromNative(*reinterpret_cast<char**>(item)));auto next=*reinterpret_cast<char**>(item-12);item=next?next+16:nullptr;}
        }
        botView.firstWord=first;botView.chosenWord=chosen;
    }
    HelperDirty();
}
int __fastcall BotWindowFocus(void* input,void*,int focused) {
    if(!focused && input==helperWindow.native+4)BotFocus(0);
    return reinterpret_cast<int(__thiscall*)(void*,int)>(0x009E0369)(input,focused);
}
int __fastcall BotWindowKind(void* input,void*,const void* type) {
    if(input==helperWindow.native+4 && BotTyping() && type==reinterpret_cast<void*>(EditClass))return 1;
    return reinterpret_cast<int(__thiscall*)(void*,const void*)>(0x0045A645)(input,type);
}
// Every key stays in the name box while it is open; its letters come through BotImeResult.
bool BotsKey(unsigned key) {
    if(!botView.focus)return false;
    auto& text=BotTyping()?botView.search:botView.levels[botView.focus-2];
    if(BotTyping() && !botView.composing.empty())return true; // the IME owns these keys
    if(key==VK_RETURN || key==VK_ESCAPE){BotFocus(0);return true;}
    if(key==VK_BACK){if(!text.empty()){text.pop_back();BotSearchChanged();}return true;}
    if(BotTyping())return true;
    int digit=key>='0' && key<='9'?int(key-'0'):key>=VK_NUMPAD0 && key<=VK_NUMPAD9?int(key-VK_NUMPAD0):-1;
    if(digit>=0 && text.size()<3 && !(text.empty() && !digit)){text+=wchar_t(L'0'+digit);BotSearchChanged();}
    return true;
}

// ---- Filter and order -------------------------------------------------------------------
int BotJobGroup(int job){return job/100%10;} // 112, 1112 and 2112 are all warriors
bool BotFiltered(){return botView.job || !botView.search.empty() || !botView.levels[0].empty() || !botView.levels[1].empty();}
void ArrangeBots() {
    auto lower=[](std::wstring s){for(auto& c:s)c=towlower(c);return s;};
    auto wanted=lower(botView.search);int low=_wtoi(botView.levels[0].c_str()),high=botView.levels[1].empty()?INT_MAX:_wtoi(botView.levels[1].c_str());
    botView.shown.clear();
    for(int i=0;i<int(botView.rows.size());++i) {
        const auto& r=botView.rows[i];
        if(r.min<low || r.min>high || (botView.job && BotJobGroup(r.max)!=botView.job-1))continue;
        if(!wanted.empty() && lower(r.label).find(wanted)==std::wstring::npos)continue;
        botView.shown.push_back(i);
    }
    std::stable_sort(botView.shown.begin(),botView.shown.end(),[](int x,int y) {
        const auto& a=botView.rows[x];const auto& b=botView.rows[y];
        if(botView.sortJob) {
            auto left=std::make_pair(BotJobGroup(a.max),a.max),right=std::make_pair(BotJobGroup(b.max),b.max);
            if(left!=right)return botView.ascending?left<right:right<left;
            return a.min>b.min; // the same job: strongest first either way
        }
        return botView.ascending?a.min<b.min:a.min>b.min;
    });
}

void BotStatusError(const std::wstring& text) {
    // The native info window has no status line: the small dialog says what went wrong.
    if(warpAskWindow.shown || !helperWindow.shown){botView.error=text;Show(warpAskWindow);}
    else HelperStatus(text,Palette::Red);
    HelperDirty();
}
// These requests skip the helper's queue: that window may be closed while the info window is open.
int BotSend(int action,int arg,int arg2=0,int64_t arg3=0) {
    int seq=++helper.sequence;auto bytes=MapleProtocol::Request(action,seq,arg,arg2,arg3);
    helper.pending[seq]={action,GetTickCount()};helper.lastSend=GetTickCount();HelperSendNow(bytes);return seq;
}
void AskBotWarp(int id) {
    if(botView.waiting && GetTickCount()-botView.waitingSince<10000)return;
    botView.confirming=false;botView.error.clear();
    botView.waiting=BotSend(MapleProtocol::Profile,id,MapleProtocol::ProfilePlaceOnly);botView.waitingSince=GetTickCount();
}
void CloseBotAsk(){botView.waiting=0;botView.confirming=false;botView.error.clear();Hide(warpAskWindow);}
bool BotAskReady() {
    return !botView.waiting && botView.error.empty() && (botView.ask.flags&MapleProtocol::PlaceWarpable) && helper.meso>=botView.ask.cost;
}
void ConfirmBotWarp() {
    if(!BotAskReady())return;
    const auto& a=botView.ask;botView.confirming=true;
    botView.waiting=BotSend(MapleProtocol::BotWarp,a.id,a.map,a.cost);botView.waitingSince=GetTickCount();Invalidate(warpAskWindow);
}
std::wstring MapWithId(const std::wstring& name,int map){return name+L" <"+std::to_wstring(map)+L">";}
std::wstring ChannelText(int channel){return Format(Text(L"bvChannel"),std::to_wstring(channel));}
std::wstring BotPart(const MapleProtocol::Row& r,int part){return TalismanPart(r,part);}

// ---- List page ------------------------------------------------------------------------
void BotInput(Window& w,HDC dc,int id,RECT box,int focus,const std::wstring& text,const wchar_t* hint) {
    bool active=botView.focus==focus;Fill(dc,box,RGB(255,255,255));
    {HBRUSH edge=CreateSolidBrush(active?Palette::SelectEdge:Palette::StripEdge);FrameRect(dc,&box,edge);DeleteObject(edge);}
    w.buttons.push_back({box,id,Text(hint),true});
    if(text.empty() && !active){Write(dc,{box.left+4,box.top,box.right-3,box.bottom},Text(hint),Palette::Faint);return;}
    const std::wstring composing=active && focus==1?botView.composing:std::wstring();
    // Long text keeps its end, where the caret is, in view.
    std::wstring shown=text;int room=box.right-box.left-10;
    while(!shown.empty() && TextWidth(dc,shown+composing)>room)shown.erase(0,1);
    int x=box.left+4+TextWidth(dc,shown);Write(dc,{box.left+4,box.top,box.right-3,box.bottom},shown,Palette::Ink);
    if(!composing.empty()) {
        int width=(std::min)(TextWidth(dc,composing),int(box.right)-3-x);Write(dc,{x,box.top,box.right-3,box.bottom},composing,Palette::Blue);
        Fill(dc,{x,box.bottom-3,x+width,box.bottom-2},Palette::Blue);x+=width;
    }
    if(active && (GetTickCount()/500)%2==0)Fill(dc,{x+1,box.top+3,x+2,box.bottom-3},Palette::Ink);
}
void PaintBotTools(Window& w,HDC dc) {
    const wchar_t* jobs[]={L"bvJobAll",L"bvJob0",L"bvJob1",L"bvJob2",L"bvJob3",L"bvJob4",L"bvJob5"};
    for(int i=0;i<7;++i)DrawTab(w,dc,BotJobTab+i,{7+i*52,108,7+i*52+51,127},Text(jobs[i]),botView.job==i);
    RedRule(dc,127);
    constexpr int Top=132,Bottom=149;
    BotInput(w,dc,BotNameBox,{10,Top,122,Bottom},1,botView.search,L"bvSearch");
    Write(dc,{130,Top,156,Bottom},Text(L"bvLevel"),Palette::Muted);
    BotInput(w,dc,BotLowBox,{158,Top,190,Bottom},2,botView.levels[0],L"bvLow");
    Write(dc,{190,Top,200,Bottom},L"-",Palette::Muted,false,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    BotInput(w,dc,BotHighBox,{200,Top,232,Bottom},3,botView.levels[1],L"bvHigh");
    auto order=[&](int id,int left,const wchar_t* label,bool chosen) {
        CaptionButton(w,dc,id,{left,Top,left+62,Bottom},Text(label)+(chosen?botView.ascending?L" \x25B2":L" \x25BC":L""),true);
    };
    order(BotSortLevel,242,L"bvSortLevel",!botView.sortJob);order(BotSortJob,306,L"bvSortJob",botView.sortJob);
}
// The game draws no IME window of its own for this box: list the words under it.
void PaintBotWords(HDC dc) {
    if(!BotTyping() || botView.words.empty())return;
    int width=60;std::vector<std::wstring> lines;
    for(size_t i=0;i<botView.words.size();++i){lines.push_back(std::to_wstring((i+1)%10)+L" "+botView.words[i]);width=(std::max)(width,TextWidth(dc,lines.back())+14);}
    width=(std::min)(width,HelperWidth-30);RECT box{10,150,10+width,150+int(lines.size())*17+4};
    Fill(dc,box,RGB(255,255,255));{HBRUSH edge=CreateSolidBrush(Palette::SelectEdge);FrameRect(dc,&box,edge);DeleteObject(edge);}
    for(int i=0;i<int(lines.size());++i) {
        bool chosen=botView.firstWord+i==botView.chosenWord;RECT line{box.left+2,box.top+2+i*17,box.right-2,box.top+19+i*17};
        if(chosen)Fill(dc,line,Palette::Blue);
        Write(dc,{line.left+4,line.top,line.right,line.bottom},lines[i],chosen?RGB(255,255,255):Palette::Ink);
    }
}
void PaintBotRows(Window& w,HDC dc,int bottom);
void PaintBots(Window& w,HDC dc,int bottom){PaintBotTools(w,dc);PaintBotRows(w,dc,bottom);PaintBotWords(dc);}
void PaintBotRows(Window& w,HDC dc,int bottom) {
    int top=152;
    if(botView.shown.empty()) {
        if(botView.loaded)TextBlock(dc,{14,top+6,HelperWidth-14,top+40},botView.rows.empty()?botView.note:Text(L"bvNoMatch"),Palette::Muted);
        helper.offset=0;return;
    }
    constexpr int RowHeight=38;int visible=(bottom-top)/RowHeight,maximum=(std::max)(0,int(botView.shown.size())-visible);
    helper.offset=(std::min)(helper.offset,maximum);
    constexpr int InfoLeft=HelperWidth-68,WarpLeft=InfoLeft-46,TextRight=WarpLeft-8;
    int y=top;
    for(int at=helper.offset;at<int(botView.shown.size()) && at<helper.offset+visible;++at,y+=RowHeight) {
        int i=botView.shown[at];const auto& r=botView.rows[i];bool warpable=(r.flags&MapleProtocol::PlaceWarpable)!=0;
        Write(dc,{12,y+4,96,y+18},r.label,Palette::Ink);
        Write(dc,{98,y+4,140,y+18},L"Lv."+std::to_wstring(r.min),Palette::Blue);
        Write(dc,{142,y+4,TextRight-44,y+18},BotPart(r,0),Palette::Ink);
        constexpr UINT Right=DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX;
        Write(dc,{TextRight-44,y+4,TextRight,y+18},ChannelText(r.kind),(r.flags&MapleProtocol::PlaceOtherChannel)?Palette::Amber:Palette::Muted,false,Right);
        // Second line: the map with its id, then the price or why teleporting is off.
        auto state=!warpable?BotPart(r,2):r.cost?Amount(r.cost)+L" "+Text(L"costColumn"):Text(L"bvFree");
        int stateWidth=TextWidth(dc,state);
        Write(dc,{12,y+19,TextRight-stateWidth-6,y+33},MapWithId(BotPart(r,1),r.icon),Palette::Muted);
        Write(dc,{TextRight-stateWidth,y+19,TextRight,y+33},state,!warpable?Palette::Faint:helper.meso>=r.cost?Palette::Green:Palette::Red,false,Right);
        ButtonAt(w,dc,BotWarpRow+i,{WarpLeft,y+10,WarpLeft+43,y+27},L"bvWarp",warpable);
        ButtonAt(w,dc,BotInfoRow+i,{InfoLeft,y+10,InfoLeft+43,y+27},L"bvDetail");
        Dotted(dc,10,HelperWidth-24,y+RowHeight-1);
    }
    if(maximum>0)ScrollbarAt(w,dc,{HelperWidth-18,top,HelperWidth-6,bottom},helper.offset,maximum,(std::max)(1,visible),true,1,108);
}
bool BotClick(int id) {
    if(id>=BotNameBox && id<=BotHighBox){BotFocus(id-BotNameBox+1);return true;}
    if(id>=BotJobTab && id<BotJobTab+7){botView.job=id-BotJobTab;BotSearchChanged();return true;}
    if(id==BotSortLevel || id==BotSortJob) {
        // The first click picks a natural order, the next ones turn it around.
        bool job=id==BotSortJob;botView.ascending=job==botView.sortJob?!botView.ascending:job;botView.sortJob=job;
        BotSearchChanged();return true;
    }
    int index=id>=BotInfoRow?id-BotInfoRow:id-BotWarpRow;
    if(id<BotWarpRow || id>=BotInfoRow+200 || index>=200)return false;
    if(index>=int(botView.rows.size()))return true;
    helper.status.clear();
    if(id>=BotInfoRow)BotSend(MapleProtocol::Profile,botView.rows[index].id);else AskBotWarp(botView.rows[index].id);
    HelperDirty();return true;
}
void OpenBots(){helper.page=BotsPage;helper.offset=0;BotsReset();HelperRequest(MapleProtocol::Bots);HelperDirty();}
// Bots walk around: the open list follows them every ten seconds.
void BotsUpdate(DWORD now) {
    if(helper.page!=BotsPage || helper.loading || now-botView.lastRefresh<10000)return;
    botView.lastRefresh=now;HelperRequest(MapleProtocol::Bots);
}

// ---- Teleport confirmation --------------------------------------------------------------
void PaintBotAsk(Window& w) {
    int width=BotAskWidth,height=BotAskHeight;
    if(!w.image)w.image=std::make_unique<Bitmap>(width,height);
    if(!w.image->pixels)return;
    auto& img=*w.image;HDC dc=img.dc;w.buttons.clear();w.tabs.clear();w.scrollbars.clear();
    GdiFlush();std::fill(img.pixels,img.pixels+width*height,0);
    auto frame=Skin(L"UI/UIWindow.img/Quest/backgrnd");Nine(img,{0,0,width,height},frame,MainX,ModalY,true);
    std::vector<unsigned char> shape(size_t(width)*height,255);
    if(frame){GdiFlush();for(int i=0;i<width*height;++i)shape[i]=static_cast<unsigned char>(img.pixels[i]>>24);}
    else Fill(dc,{0,0,width,height},RGB(240,240,240));
    Fill(dc,{5,5,width-5,19},RGB(255,255,255));Write(dc,{10,5,width-24,19},Text(L"mhAskTitle"));CloseButton(w,dc,width-20);
    const auto& a=botView.ask;int y=32;bool warpable=(a.flags&MapleProtocol::PlaceWarpable)!=0;
    if(!botView.error.empty())TextBlock(dc,{16,y,width-16,y+84},botView.error,Palette::Red);
    else {
        bool market=(a.flags&MapleProtocol::PlaceFreeMarket)!=0;
        y+=TextBlock(dc,{16,y,width-16,y+30},!warpable?a.reason:market?Text(L"bvAskMarket"):Format(Text(L"mhAskWarp"),MapWithId(a.mapName,a.map)),Palette::Ink)+3;
        Write(dc,{16,y,width-16,y+14},Format(Text(L"bvTarget"),a.name),Palette::Muted);y+=16;
        if(warpable && (a.flags&MapleProtocol::PlaceOtherChannel)){Write(dc,{16,y,width-16,y+14},Format(Text(L"bvOtherChannel"),std::to_wstring(a.channel)),Palette::Amber);y+=16;}
        if(warpable) {
            Dotted(dc,16,width-16,y+2,Palette::StripEdge);y+=7;
            Write(dc,{16,y,width-16,y+14},Text(L"cost")+L": "+(a.cost?Amount(a.cost):Text(L"bvFree")),Palette::Red);
            Write(dc,{16,y+16,width-16,y+30},botView.confirming?Text(L"processing"):Text(L"meso")+L": "+Amount(helper.meso),helper.meso>=a.cost?Palette::Muted:Palette::Red);
        }
    }
    int bar=height-26;
    if(botView.error.empty())ButtonAt(w,dc,HelperAskYes,{width/2-84,bar,width/2-4,bar+17},L"mhAskYes",BotAskReady());
    ButtonAt(w,dc,HelperAskNo,{width/2+4,bar,width/2+84,bar+17},botView.error.empty()?L"cancel":L"close");
    GdiFlush();for(int i=0;i<width*height;++i)img.pixels[i]=(img.pixels[i]&0xFFFFFF)|(DWORD(shape[i])<<24);
}
void BotAskClick(int id){if(id==HelperAskYes)ConfirmBotWarp();else if(id==HelperAskNo || id==1)CloseBotAsk();}
void BotAskKey(unsigned key){if(key==VK_ESCAPE)CloseBotAsk();else if(key==VK_RETURN)ConfirmBotWarp();}
void BotAskUpdate() {
    if(!InField()){CloseBotAsk();return;}
    if(botView.waiting && GetTickCount()-botView.waitingSince>10000){botView.waiting=0;botView.confirming=false;botView.error=Text(L"bvTimeout");Invalidate(warpAskWindow);}
}

// ---- Native character info window -----------------------------------------------------------
// CWvsContext::OnCharacterInfo (0xA2370E) fills CUIUserInfo from the character on this field and
// falls back to the player's own name and look when there is none, so a bot elsewhere needs both
// replaced. Its two calls and five virtual methods are redirected; the window stays native.
constexpr DWORD UserInfoInstance=0x00BEDCCC,UserPoolAddress=0x00BEBFA8;
constexpr DWORD UserInfoSetCall=0x00A23818,UserInfoLookCall=0x00A2382A;
constexpr DWORD UserInfoMethods=0x00B3BE64,UserInfoInput=0x00B3BE18;
// The window is PlaceExtra pixels taller than its artwork: the native code builds its canvas from
// these four heights (one per page), so moving, hit testing and page changes stay native.
constexpr int PlaceExtra=40,PlaceEdge=5,PlaceWidth=275,PlaceHeight=PlaceExtra+PlaceEdge,PlaceButtonId=1;
constexpr DWORD PlacePageHeight[]={0x008FFB62,0x008FFA72,0x008FF9F4,0x008FF970};
constexpr int NativePageHeight[]={199,400,362,404},PlaceArtHeight[]={199,399,361,404};
constexpr RECT PlaceLabel{8,2,57,18},PlaceStreet{59,2,215,18},PlaceStreetWide{59,2,267,18},PlaceName{8,21,267,37},PlaceButton{219,1,267,18};
using UserInfoSetFn=void(__thiscall*)(void*,int,const char*,int,int,int,int,int,int,int);
using UserInfoLookFn=int(__thiscall*)(void*,const void*);
using UserInfoButtonFn=void(__thiscall*)(void*,unsigned,unsigned,int,int);
using UserInfoMoveFn=int(__thiscall*)(void*,int,int);
using UserInfoEnterFn=void(__thiscall*)(void*,int);
using UserInfoHitFn=int(__thiscall*)(void*,int,int,void**);
UserInfoSetFn userInfoSet=reinterpret_cast<UserInfoSetFn>(0x00903B86);
UserInfoLookFn userInfoLook=reinterpret_cast<UserInfoLookFn>(0x00903E24);
NativeDraw userInfoDraw=reinterpret_cast<NativeDraw>(0x00901185);
UserInfoButtonFn userInfoButton=reinterpret_cast<UserInfoButtonFn>(0x00424443);
UserInfoMoveFn userInfoMove=reinterpret_cast<UserInfoMoveFn>(0x00903827);
UserInfoEnterFn userInfoEnter=reinterpret_cast<UserInfoEnterFn>(0x008FF595);
UserInfoHitFn userInfoHit=reinterpret_cast<UserInfoHitFn>(0x009037F9);
bool CharacterOnField(int id) {
    auto local=*reinterpret_cast<char**>(LocalUserAddress);
    if(local && *reinterpret_cast<int*>(local+0x11A8)==id)return true;
    void* pool=*reinterpret_cast<void**>(UserPoolAddress);
    return pool && reinterpret_cast<void*(__thiscall*)(void*,int)>(0x00971709)(pool,id)!=nullptr;
}
bool (*OnField)(int)=CharacterOnField;
Window placeButton; // hover, press and the button's rectangle; never a native window itself
bool userInfoRemote=false;
int& UserInfoField(void* self,int offset){return *reinterpret_cast<int*>(static_cast<char*>(self)+offset);}
bool PlaceShown(void* self){return botView.profile.id && UserInfoField(self,0x664)==botView.profile.id;}
int PlacePage(void* self){return (std::max)(0,(std::min)(3,UserInfoField(self,0x660)));}
int PlaceTop(int page){return PlaceArtHeight[page]-PlaceEdge;} // the panel replaces the footer's own bottom edge
const wchar_t* PlaceBackground(int page) {
    return page==0?L"UI/UIWindow.img/UserInfo/backgrnd":page==1?L"UI/UIWindow.img/UserInfo/backgrnd2"
        :page==2?L"UI/UIWindow.img/UserInfo/backgrnd5":L"UI/UIWindow.img/UserInfo/backgrnd7";
}
std::unique_ptr<Bitmap> placePanel;
// Lengthens the footer with its own pixels: footer rows repeat, then comes the original bottom edge.
// Without a place only that edge is put back and the added rows are cleared again.
bool PlaceFooter(int page,bool shown) {
    auto back=Skin(PlaceBackground(page));
    if(!back || back->width!=PlaceWidth || back->height!=PlaceArtHeight[page])return false;
    if(!placePanel)placePanel=std::make_unique<Bitmap>(PlaceWidth,PlaceHeight);
    if(!placePanel->pixels)return false;
    int footer=back->height-14,edge=back->height-PlaceEdge;
    GdiFlush();for(int y=0;y<PlaceHeight;++y) {
        auto out=placePanel->pixels+y*PlaceWidth;int row=shown?y<PlaceExtra?footer+y%6:edge+y-PlaceExtra:y<PlaceEdge?edge+y:-1;
        if(row<0)std::fill(out,out+PlaceWidth,0);else memcpy(out,back->pixels+row*PlaceWidth,PlaceWidth*4);
    }
    return true;
}
// The first table row of the window, stretched: the pink label without its word and the value cell.
void PlaceCell(const RECT& to,bool label) {
    auto back=Skin(PlaceBackground(0));if(!back)return;
    int left=label?104:155,right=label?152:266,flat=label?107:158,cap=3,width=to.right-to.left;
    GdiFlush();for(int y=0;y<to.bottom-to.top;++y)for(int x=0;x<width;++x) {
        int from=x<cap?left+x:x>=width-cap?right-(width-1-x):label?flat:flat+(x-cap)%100;
        placePanel->pixels[(to.top+y)*PlaceWidth+to.left+x]=back->pixels[(76+y)*back->width+from];
    }
}
// "Street - map" becomes two lines, so that neither has to be cut off.
std::pair<std::wstring,std::wstring> PlaceNames(const std::wstring& name) {
    for(const wchar_t* mark:{L" \x2013 ",L" - "}){auto at=name.find(mark);if(at!=std::wstring::npos)return {name.substr(0,at),name.substr(at+3)};}
    return {L"",name};
}
bool PaintPlace(int page) {
    if(!PlaceFooter(page,true))return false;
    const auto& p=botView.profile;bool self=(p.flags&MapleProtocol::PlaceSelf)!=0;auto names=PlaceNames(p.mapName);
    std::vector<unsigned char> shape(size_t(PlaceWidth)*PlaceHeight);
    for(size_t i=0;i<shape.size();++i)shape[i]=static_cast<unsigned char>(placePanel->pixels[i]>>24);
    RECT street=self?PlaceStreetWide:PlaceStreet;PlaceCell(PlaceLabel,true);PlaceCell(street,false);PlaceCell(PlaceName,false);
    HDC dc=placePanel->dc;auto inner=[](RECT r){r.left+=4;r.right-=2;return r;};
    Outlined(dc,PlaceLabel,Text(L"bvPlace"),RGB(255,255,255),RGB(153,51,102));
    auto channel=ChannelText(p.channel),where=names.first.empty()?channel:channel+L" "+names.first;RECT box=inner(street);
    if(TextWidth(dc,where)>box.right-box.left)where=channel;
    Write(dc,box,where,(p.flags&MapleProtocol::PlaceOtherChannel)?Palette::Amber:Palette::Ink);
    // The id is the only part that may be left out: the name itself is always complete.
    auto text=MapWithId(names.second,p.map);box=inner(PlaceName);
    if(TextWidth(dc,text)>box.right-box.left)text=names.second;
    Write(dc,box,text,Palette::Ink);
    placeButton.buttons.clear();
    if(!self) {
        if(!placeButton.image)placeButton.image=std::make_unique<Bitmap>(PlaceWidth,PlaceHeight);
        if(!placeButton.image->pixels)return false;
        GdiFlush();std::fill(placeButton.image->pixels,placeButton.image->pixels+PlaceWidth*PlaceHeight,0);
        memcpy(placeButton.image->pixels,placePanel->pixels,size_t(PlaceWidth)*PlaceHeight*4);
        ButtonAt(placeButton,placeButton.image->dc,PlaceButtonId,PlaceButton,L"bvWarp",(p.flags&MapleProtocol::PlaceWarpable)!=0);
        GdiFlush();memcpy(placePanel->pixels,placeButton.image->pixels,size_t(PlaceWidth)*PlaceHeight*4);
    }
    GdiFlush();for(size_t i=0;i<shape.size();++i)placePanel->pixels[i]=(placePanel->pixels[i]&0xFFFFFF)|(DWORD(shape[i])<<24);
    return true;
}
void __fastcall UserInfoDraw(void* self,void*,RECT* rect) {
    userInfoDraw(self,rect);
    void* layer=*reinterpret_cast<void**>(static_cast<char*>(self)+0x18);if(!layer)return;
    int page=PlacePage(self);VARIANT index{};index.vt=VT_I4;void* canvas=nullptr;
    if(SUCCEEDED(Method<GetCanvas>(layer,0x100)(layer,index,&canvas)) && canvas) {
        if(PlaceShown(self)?PaintPlace(page):PlaceFooter(page,false))UploadAt(canvas,*placePanel,0,PlaceTop(page));
        Method<Release>(canvas,8)(canvas);
    }
}
bool OnPlaceButton(void* self,int x,int y) {
    if(!PlaceShown(self) || (botView.profile.flags&(MapleProtocol::PlaceSelf|MapleProtocol::PlaceWarpable))!=MapleProtocol::PlaceWarpable)return false;
    POINT p{x,y-PlaceTop(PlacePage(self))};return PtInRect(&PlaceButton,p)!=0;
}
// The native body is one drag handle (1); over the button the press must reach the window (2).
int __fastcall UserInfoHit(void* self,void*,int x,int y,void** control) {
    if(!PlaceShown(self) && y>=PlaceArtHeight[PlacePage(self)]){if(control)*control=nullptr;return 0;} // nothing is drawn there
    int hit=userInfoHit(self,x,y,control);
    return hit==1 && OnPlaceButton(self,x,y)?2:hit;
}
void PlaceButtonState(void* self,int hover,int pressed) {
    if(placeButton.hover==hover && placeButton.pressed==pressed)return;
    placeButton.hover=hover;placeButton.pressed=pressed;invalidateRect(self,nullptr);
}
void __fastcall UserInfoMouse(void* input,void*,unsigned msg,unsigned state,int x,int y) {
    void* self=static_cast<char*>(input)-4;bool over=OnPlaceButton(self,x,y);
    if(msg==WM_LBUTTONDOWN && over){PlaceButtonState(self,PlaceButtonId,PlaceButtonId);return;}
    if(msg==WM_LBUTTONUP && placeButton.pressed==PlaceButtonId) {
        PlaceButtonState(self,over?PlaceButtonId:-1,-1);if(over)AskBotWarp(botView.profile.id);return;
    }
    userInfoButton(input,msg,state,x,y);
}
int __fastcall UserInfoMouseMove(void* input,void*,int x,int y) {
    void* self=static_cast<char*>(input)-4;
    PlaceButtonState(self,OnPlaceButton(self,x,y)?PlaceButtonId:-1,placeButton.pressed);
    return userInfoMove(input,x,y);
}
void __fastcall UserInfoMouseEnter(void* input,void*,int entered) {
    if(!entered)PlaceButtonState(static_cast<char*>(input)-4,-1,-1);
    userInfoEnter(input,entered);
}
std::string NativeText(const std::wstring& text) {
    UINT page=Client::SwitchChinese?936:CP_ACP;
    int count=WideCharToMultiByte(page,0,text.c_str(),int(text.size()),nullptr,0,nullptr,nullptr);
    std::string out(count,'\0');if(count)WideCharToMultiByte(page,0,text.c_str(),int(text.size()),&out[0],count,nullptr,nullptr);
    return out;
}
void __fastcall UserInfoSet(void* self,void*,int id,const char* name,int level,int job,int fame,int a6,int a7,int a8,int a9) {
    userInfoRemote=botView.profile.id==id && !OnField(id);
    std::string remote;if(userInfoRemote){remote=NativeText(botView.profile.name);name=remote.c_str();}
    userInfoSet(self,id,name,level,job,fame,a6,a7,a8,a9);
}
int __fastcall UserInfoLook(void* self,void*,const void* look) {
    if(userInfoRemote)look=&botView.look;
    userInfoRemote=false;return userInfoLook(self,look);
}
// All or nothing: every address must still hold what the verified v83 executable has there.
bool InstallUserInfo() {
    struct Patch {DWORD address,expected,value;};
    auto call=[](DWORD at,void* target){return static_cast<DWORD>(reinterpret_cast<uintptr_t>(target))-(at+5);};
    auto pointer=[](void* target){return static_cast<DWORD>(reinterpret_cast<uintptr_t>(target));};
    const Patch patches[]={
        {UserInfoSetCall+1,0x00903B86-(UserInfoSetCall+5),call(UserInfoSetCall,reinterpret_cast<void*>(UserInfoSet))},
        {UserInfoLookCall+1,0x00903E24-(UserInfoLookCall+5),call(UserInfoLookCall,reinterpret_cast<void*>(UserInfoLook))},
        {UserInfoMethods+9*4,0x009037F9,pointer(reinterpret_cast<void*>(UserInfoHit))},
        {UserInfoMethods+11*4,0x00901185,pointer(reinterpret_cast<void*>(UserInfoDraw))},
        {UserInfoInput+2*4,0x00424443,pointer(reinterpret_cast<void*>(UserInfoMouse))},
        {UserInfoInput+3*4,0x00903827,pointer(reinterpret_cast<void*>(UserInfoMouseMove))},
        {UserInfoInput+5*4,0x008FF595,pointer(reinterpret_cast<void*>(UserInfoMouseEnter))},
        {PlacePageHeight[0],DWORD(NativePageHeight[0]),DWORD(PlaceArtHeight[0]+PlaceExtra)},
        {PlacePageHeight[1],DWORD(NativePageHeight[1]),DWORD(PlaceArtHeight[1]+PlaceExtra)},
        {PlacePageHeight[2],DWORD(NativePageHeight[2]),DWORD(PlaceArtHeight[2]+PlaceExtra)},
        {PlacePageHeight[3],DWORD(NativePageHeight[3]),DWORD(PlaceArtHeight[3]+PlaceExtra)}};
    if(*reinterpret_cast<BYTE*>(UserInfoSetCall)!=0xE8 || *reinterpret_cast<BYTE*>(UserInfoLookCall)!=0xE8)return false;
    for(const auto& p:patches)if(*reinterpret_cast<DWORD*>(p.address)!=p.expected)return false;
    for(const auto& p:patches) {
        DWORD old=0;if(!VirtualProtect(reinterpret_cast<void*>(p.address),4,PAGE_EXECUTE_READWRITE,&old))return false;
        *reinterpret_cast<DWORD*>(p.address)=p.value;VirtualProtect(reinterpret_cast<void*>(p.address),4,old,&old);
    }
    FlushInstructionCache(GetCurrentProcess(),nullptr,0);return true;
}

// ---- Replies ------------------------------------------------------------------------------
BotPlace PlaceOf(const MapleProtocol::Snapshot& s) {
    BotPlace p;
    for(const auto& r:s.rows)if(r.kind==MapleProtocol::ProfilePlace) {
        p.id=r.id;p.map=r.icon;p.channel=r.max;p.flags=r.flags;p.cost=r.cost;p.name=r.label;p.mapName=r.info;p.reason=s.message;
    }
    return p;
}
NativeLook LookOf(const MapleProtocol::Snapshot& s) {
    NativeLook look{};
    for(const auto& r:s.rows) {
        int value=int(r.cost);
        if(r.kind==MapleProtocol::ProfilePart)switch(r.id) {
            case 0:look.gender=static_cast<unsigned char>(value);break;
            case 1:look.skin=value;break;case 2:look.face=value;break;
            case 3:look.equips[0]=value;break; // slot 0 is the hair
            case 4:look.cashWeapon=value;break;
        } else if(r.id>0 && r.id<52) {
            if(r.kind==MapleProtocol::ProfileEquip)look.equips[r.id]=value;
            else if(r.kind==MapleProtocol::ProfileCovered)look.covered[r.id]=value;
        }
    }
    return look;
}
void InvalidateUserInfo() {
    if(!liveResources)return; // tests have no client memory
    if(void* window=*reinterpret_cast<void**>(UserInfoInstance))invalidateRect(window,nullptr);
}
void BotsOnProfile(const MapleProtocol::Snapshot& s) {
    auto place=PlaceOf(s);if(!place.id)return;
    bool quote=botView.waiting && s.sequence==botView.waiting;
    if(!quote || botView.profile.id==place.id){botView.profile=place;botView.look=LookOf(s);InvalidateUserInfo();}
    if(quote){botView.waiting=0;botView.ask=place;botView.error.clear();Show(warpAskWindow);}
}
void BotsOnList(MapleProtocol::Snapshot& s) {
    botView.rows=std::move(s.rows);botView.online=s.value;botView.channel=s.extra;botView.note=s.message;botView.loaded=true;botView.lastRefresh=GetTickCount();
}
void BotsOnError(int action,const MapleProtocol::Snapshot& s) {
    if(s.sequence==botView.waiting)botView.waiting=0;
    botView.confirming=false;BotStatusError(s.message);
    // The bot moved, left or costs something else now: show where everyone is.
    if(helperWindow.shown && helper.page==BotsPage && action!=MapleProtocol::Bots)HelperRequest(MapleProtocol::Bots);
}
void BotsFieldChange(){CloseBotAsk();botView.profile={};userInfoRemote=false;InvalidateUserInfo();}
