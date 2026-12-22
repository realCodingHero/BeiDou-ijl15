// Bot list page of the Maple Helper, the teleport confirmation it shares with the native
// character info window (CUIUserInfo), and that window's map line and teleport button.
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
};
BotViewState botView;
int BotsWaiting(){return botView.waiting;}
void BotsReset(){botView.loaded=false;botView.rows.clear();botView.lastRefresh=GetTickCount();}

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
void PaintBots(Window& w,HDC dc,int bottom) {
    int top=110;
    if(botView.rows.empty()) {
        if(botView.loaded)TextBlock(dc,{14,top+6,HelperWidth-14,top+40},botView.note,Palette::Muted);
        return;
    }
    constexpr int RowHeight=38;int visible=(bottom-top)/RowHeight,maximum=(std::max)(0,int(botView.rows.size())-visible);
    helper.offset=(std::min)(helper.offset,maximum);
    constexpr int InfoLeft=HelperWidth-68,WarpLeft=InfoLeft-46,TextRight=WarpLeft-8;
    int y=top;
    for(int i=helper.offset;i<int(botView.rows.size()) && i<helper.offset+visible;++i,y+=RowHeight) {
        const auto& r=botView.rows[i];bool warpable=(r.flags&MapleProtocol::PlaceWarpable)!=0;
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
constexpr int PlaceLeft=64,PlaceTop=5,PlaceWidth=186,PlaceHeight=13,PlaceButtonLeft=199,PlaceButtonWidth=48,PlaceButtonHeight=17,PlaceButtonId=1;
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
int PlaceButtonTop(int page){return page==0?177:page==1?378:page==2?340:382;}
const wchar_t* PlaceBackground(int page) {
    return page==0?L"UI/UIWindow.img/UserInfo/backgrnd":page==1?L"UI/UIWindow.img/UserInfo/backgrnd2"
        :page==2?L"UI/UIWindow.img/UserInfo/backgrnd5":L"UI/UIWindow.img/UserInfo/backgrnd7";
}
// Starts a strip from the window's own background, so it can replace those pixels as a whole.
bool PlaceStrip(std::unique_ptr<Bitmap>& strip,int page,int left,int top,int width,int height) {
    auto back=Skin(PlaceBackground(page));if(!back || back->width<left+width || back->height<top+height)return false;
    if(!strip)strip=std::make_unique<Bitmap>(width,height);
    if(!strip->pixels)return false;
    GdiFlush();for(int y=0;y<height;++y)memcpy(strip->pixels+y*width,back->pixels+(top+y)*back->width+left,width*4);
    return true;
}
void SealStrip(Bitmap& strip){GdiFlush();for(int i=0;i<strip.width*strip.height;++i)strip.pixels[i]|=0xFF000000;}
std::unique_ptr<Bitmap> placeLine;
bool PaintPlaceLine(int page) {
    if(!PlaceStrip(placeLine,page,PlaceLeft,PlaceTop,PlaceWidth,PlaceHeight))return false;
    const auto& p=botView.profile;auto text=MapWithId(p.mapName,p.map);
    if(p.flags&MapleProtocol::PlaceOtherChannel)text=ChannelText(p.channel)+L" "+text;
    HDC dc=placeLine->dc;bool fits=TextWidth(dc,text)<=PlaceWidth;
    Write(dc,{0,0,PlaceWidth,PlaceHeight},text,Palette::Heading,false,(fits?DT_RIGHT:DT_LEFT|DT_END_ELLIPSIS)|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    SealStrip(*placeLine);return true;
}
bool PaintPlaceButton(int page) {
    if(botView.profile.flags&MapleProtocol::PlaceSelf)return false;
    if(!PlaceStrip(placeButton.image,page,PlaceButtonLeft,PlaceButtonTop(page),PlaceButtonWidth,PlaceButtonHeight))return false;
    placeButton.buttons.clear();
    ButtonAt(placeButton,placeButton.image->dc,PlaceButtonId,{0,0,PlaceButtonWidth,PlaceButtonHeight},L"bvWarp",(botView.profile.flags&MapleProtocol::PlaceWarpable)!=0);
    SealStrip(*placeButton.image);return true;
}
void __fastcall UserInfoDraw(void* self,void*,RECT* rect) {
    userInfoDraw(self,rect);if(!PlaceShown(self))return;
    void* layer=*reinterpret_cast<void**>(static_cast<char*>(self)+0x18);if(!layer)return;
    int page=UserInfoField(self,0x660);VARIANT index{};index.vt=VT_I4;void* canvas=nullptr;
    if(SUCCEEDED(Method<GetCanvas>(layer,0x100)(layer,index,&canvas)) && canvas) {
        if(PaintPlaceLine(page))UploadAt(canvas,*placeLine,PlaceLeft,PlaceTop);
        if(PaintPlaceButton(page))UploadAt(canvas,*placeButton.image,PlaceButtonLeft,PlaceButtonTop(page));
        Method<Release>(canvas,8)(canvas);
    }
}
bool OnPlaceButton(void* self,int x,int y) {
    if(!PlaceShown(self) || (botView.profile.flags&(MapleProtocol::PlaceSelf|MapleProtocol::PlaceWarpable))!=MapleProtocol::PlaceWarpable)return false;
    int top=PlaceButtonTop(UserInfoField(self,0x660));
    return x>=PlaceButtonLeft && x<PlaceButtonLeft+PlaceButtonWidth && y>=top && y<top+PlaceButtonHeight;
}
// The native body is one drag handle (1); over the button the press must reach the window (2).
int __fastcall UserInfoHit(void* self,void*,int x,int y,void** control) {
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
        {UserInfoInput+5*4,0x008FF595,pointer(reinterpret_cast<void*>(UserInfoMouseEnter))}};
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
