#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <winsock2.h>
#include <ws2bth.h>
#include <windows.h>
#include <bluetoothapis.h>
#include <commctrl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "translations.h"

using Bytes = std::vector<unsigned char>;
constexpr UINT Completed = WM_APP + 1;
constexpr wchar_t AppTitle[] = L"北溟鱼 轻量版 / Beimingyu Lite R1.0";
int language = 0;
std::wstring T(const wchar_t* key) {
    if (language > 0)
        for (const auto& row : translations)
            if (wcscmp(row.key, key) == 0) return row.values[language-1];
    return key;
}
std::wstring SupportText() {
    static const wchar_t* labels[] = {
        L"系统目标：Windows 10 1809 及以上、Windows 11，x64。无需安装 .NET。各系统版本尚未逐一实机验证。",
        L"Target systems: Windows 10 1809 or later and Windows 11, x64. No .NET installation required. Individual OS versions have not all been tested.",
        L"対象環境：Windows 10 1809 以降および Windows 11、x64。.NET のインストールは不要です。各 OS バージョンの実機検証は未完了です。",
        L"대상 환경: Windows 10 1809 이상 및 Windows 11, x64. .NET 설치가 필요 없습니다. 각 OS 버전에 대한 실기기 검증은 완료되지 않았습니다."
    };
    return labels[language];
}
struct Failure { const wchar_t* key; };
void Require(bool ok, const wchar_t* key) { if (!ok) throw Failure{key}; }

Bytes Frame(int feature, int command, const Bytes& payload = {}) {
    Bytes result{255,4,0,static_cast<unsigned char>(payload.size()),0,29,
        static_cast<unsigned char>(feature*2),static_cast<unsigned char>(command)};
    result.insert(result.end(), payload.begin(), payload.end());
    return result;
}
unsigned Read16(const Bytes& data, size_t offset) { return (data.at(offset)<<8)|data.at(offset+1); }
void Put16(Bytes& data, size_t offset, int value) {
    data.at(offset)=static_cast<unsigned char>(value>>8);
    data.at(offset+1)=static_cast<unsigned char>(value);
}
bool ValidCurve(const Bytes& data) {
    if (data.size()!=39 || data[0]!=0 || data[1]!=4) return false;
    for(size_t i=4;i<39;i+=7)
        if (data[i+4]!=0 || Read16(data,i)<20 || Read16(data,i)>20000 || !Read16(data,i+2)) return false;
    return true;
}
struct State {
    int mode=-1, battery=-1, active=-1;
    std::wstring firmware;
    Bytes presets, curve;
};
class Link {
    SOCKET socket = INVALID_SOCKET;
    void Wait(bool writing, ULONGLONG deadline) {
        auto now=GetTickCount64();
        Require(now<deadline,L"耳机未应答");
        auto milliseconds=deadline-now;
        timeval timeout{static_cast<long>(milliseconds/1000),static_cast<long>((milliseconds%1000)*1000)};
        fd_set ready;
        FD_ZERO(&ready); FD_SET(socket,&ready);
        Require(select(0,writing?nullptr:&ready,writing?&ready:nullptr,nullptr,&timeout)>0,L"耳机未应答");
    }
    Bytes Read(size_t count, ULONGLONG deadline) {
        Bytes bytes(count);
        size_t offset=0;
        while(offset<count) {
            Wait(false,deadline);
            int n=recv(socket,reinterpret_cast<char*>(bytes.data()+offset),static_cast<int>(count-offset),0);
            Require(n>0,L"耳机连接已中断");
            offset+=n;
        }
        return bytes;
    }
public:
    Link() {
        BLUETOOTH_DEVICE_SEARCH_PARAMS search{};
        search.dwSize=sizeof(search); search.fReturnConnected=TRUE;
        BLUETOOTH_DEVICE_INFO device{}; device.dwSize=sizeof(device);
        auto handle=BluetoothFindFirstDevice(&search,&device);
        ULONGLONG address=0;
        if(handle) {
            do {
                std::wstring name=device.szName;
                name.erase(std::remove(name.begin(),name.end(),L' '),name.end());
                if(device.fConnected && _wcsicmp(name.c_str(),L"MOONDROPEDGE2")==0) {
                    address=device.Address.ullLong; break;
                }
            } while(BluetoothFindNextDevice(handle,&device));
            BluetoothFindDeviceClose(handle);
        }
        Require(address!=0,L"未找到已连接的 EDGE 2");
        socket=::socket(AF_BTH,SOCK_STREAM,BTHPROTO_RFCOMM);
        Require(socket!=INVALID_SOCKET,L"蓝牙连接失败");
        try {
            u_long nonblocking=1;
            Require(ioctlsocket(socket,FIONBIO,&nonblocking)==0,L"蓝牙连接失败");
            SOCKADDR_BTH endpoint{}; endpoint.addressFamily=AF_BTH; endpoint.btAddr=address; endpoint.port=1;
            int result=connect(socket,reinterpret_cast<sockaddr*>(&endpoint),sizeof(endpoint));
            if(result!=0) {
                Require(WSAGetLastError()==WSAEWOULDBLOCK,L"蓝牙连接失败");
                Wait(true,GetTickCount64()+5000);
                int error=0,len=sizeof(error);
                Require(getsockopt(socket,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&len)==0 && error==0,L"蓝牙连接失败");
            }
        } catch(...) { closesocket(socket); socket=INVALID_SOCKET; throw; }
    }
    ~Link() { if(socket!=INVALID_SOCKET)closesocket(socket); }
    Link(const Link&)=delete;
    void Send(int feature,int command,const Bytes& payload={}) {
        auto bytes=Frame(feature,command,payload);
        size_t offset=0;
        auto deadline=GetTickCount64()+1800;
        while(offset<bytes.size()) {
            Wait(true,deadline);
            int n=send(socket,reinterpret_cast<const char*>(bytes.data()+offset),static_cast<int>(bytes.size()-offset),0);
            Require(n>0,L"耳机连接已中断"); offset+=n;
        }
    }
    Bytes Query(int feature,int command,const Bytes& payload={}) {
        Send(feature,command,payload);
        auto deadline=GetTickCount64()+1800;
        for(;;) {
            auto header=Read(8,deadline);
            Require(header[0]==255 && header[1]==4 && !header[2],L"耳机返回的数据帧不完整");
            auto response=Read(header[3],deadline);
            if(header[4]!=0 || header[5]!=29 || header[6]!=(feature*2+1))continue;
            if(header[7]==command)return response;
            if(header[7]==(command|128))return {};
        }
    }
    State Load() {
        auto name=Query(0,4);
        std::string model(name.begin(),name.end());
        model.erase(std::remove_if(model.begin(),model.end(),[](char c){return c==' '||c=='\0';}),model.end());
        Require(_stricmp(model.c_str(),"MOONDROPEDGE2")==0,L"未能确认 Edge 2 型号");
        State s;
        auto firmware=Query(0,5); s.firmware.assign(firmware.begin(),firmware.end());
        auto battery=Query(13,1,{0});
        if(battery.size()==2 && battery[0]==0 && battery[1]<=100)s.battery=battery[1];
        auto mode=Query(32,3);
        if(mode.size()==1 && mode[0]<=4)s.mode=mode[0];
        auto presets=Query(5,1);
        if(presets.size()>1 && presets[0]==presets.size()-1)
            for(size_t i=1;i<presets.size();i++)
                if(presets[i]<=4 || presets[i]==63)s.presets.push_back(presets[i]);
        auto active=Query(5,2); if(active.size()==1)s.active=active[0];
        if(std::find(s.presets.begin(),s.presets.end(),63)!=s.presets.end()) {
            auto curve=Query(5,5,{0,4}); if(ValidCurve(curve))s.curve=curve;
        }
        return s;
    }
    void Preset(int id) {
        Send(5,3,{static_cast<unsigned char>(id)}); Sleep(230);
        auto active=Query(5,2);
        Require(active.size()==1 && active[0]==id,L"耳机未确认预设，请重新同步");
    }
};

HWND window, statusLabel, modeCombo, presetCombo, languageCombo, preampEdit;
HFONT font=nullptr;
std::vector<HWND> widgets;
struct Caption { HWND control; const wchar_t* key; };
std::vector<Caption> captions;
std::array<std::array<HWND,3>,5> editors{};
State state;
bool busy=false, closing=false;
int dpi=96;
std::wstring settingsPath;
int Scale(int value) {return MulDiv(value,dpi,96);}
HWND Control(const wchar_t* type,const wchar_t* caption,int id,int x,int y,int w,int h,DWORD style=0) {
    HWND item=CreateWindowExW(wcscmp(type,L"EDIT")==0?WS_EX_CLIENTEDGE:0,type,caption,
        WS_CHILD|WS_VISIBLE|style,x,y,w,h,window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandle(nullptr),nullptr);
    SendMessage(item,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    widgets.push_back(item);return item;
}
HWND Label(const wchar_t* key,int x,int y,int w,int h) {
    auto item=Control(L"STATIC",T(key).c_str(),0,Scale(x),Scale(y),Scale(w),Scale(h));
    captions.push_back({item,key});return item;
}
HWND Button(const wchar_t* key,int id,int x,int y,int w) {
    auto item=Control(L"BUTTON",T(key).c_str(),id,Scale(x),Scale(y),Scale(w),Scale(30),WS_TABSTOP);
    captions.push_back({item,key});return item;
}
void Text(HWND item,const std::wstring& text) {SetWindowText(item,text.c_str());}
std::wstring Number(double value) {
    wchar_t buffer[64];swprintf(buffer,64,L"%.10g",value);return buffer;
}
double Input(HWND item) {
    wchar_t buffer[64]{};GetWindowText(item,buffer,64);wchar_t* end;
    double value=wcstod(buffer,&end);
    Require(end!=buffer && *end==0 && std::isfinite(value),L"请检查各频段参数");return value;
}
const wchar_t* modeNames[]={L"关闭",L"基础降噪",L"通透",L"抗风噪",L"自适应"};
std::wstring PresetName(int id) {
    if(id==0)return T(L"默认");
    if(id==63)return T(L"自定义");
    return T(L"内置预设")+L" "+std::to_wstring(id);
}
void FillCombos() {
    SendMessage(modeCombo,CB_RESETCONTENT,0,0);
    for(auto name:modeNames)SendMessage(modeCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(T(name).c_str()));
    SendMessage(modeCombo,CB_SETCURSEL,state.mode,0);
    SendMessage(presetCombo,CB_RESETCONTENT,0,0);
    for(size_t i=0;i<state.presets.size();i++) {
        SendMessage(presetCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(PresetName(state.presets[i]).c_str()));
        if(state.presets[i]==state.active)SendMessage(presetCombo,CB_SETCURSEL,i,0);
    }
}
void EnableActions() {
    for(auto item:widgets)EnableWindow(item,!busy);
    EnableWindow(GetDlgItem(window,102),!busy && state.mode>=0);
    EnableWindow(GetDlgItem(window,103),!busy && !state.presets.empty());
    EnableWindow(GetDlgItem(window,104),!busy && ValidCurve(state.curve));
}
void ShowState() {
    FillCombos();
    bool valid=ValidCurve(state.curve);
    EnableWindow(preampEdit,valid);
    if(valid)Text(preampEdit,Number(static_cast<int16_t>(Read16(state.curve,2))/60.0));
    for(size_t i=0;i<5;i++)for(size_t j=0;j<3;j++) {
        EnableWindow(editors[i][j],valid);
        if(valid) {
            size_t offset=4+i*7;
            double n=j==0?Read16(state.curve,offset):j==1?
                static_cast<int16_t>(Read16(state.curve,offset+5))/60.0:Read16(state.curve,offset+2)/4096.0;
            Text(editors[i][j],Number(n));
        }
    }
}
struct Outcome {State next;std::wstring message;bool ok=false;};
void Run(int action, int choice=-1, Bytes draft={}) {
    if(busy)return;
    busy=true;EnableActions();Text(statusLabel,T(L"正在读取耳机设置…"));
    auto original=state.curve;
    std::thread([action,choice,draft,original]{
        auto result=std::make_unique<Outcome>();
        try {
            Link link;
            auto fresh=link.Load();
            if(action==102) {
                Require(fresh.mode>=0 && choice>=0 && choice<=4,L"请先读取耳机设置");
                link.Send(32,4,{static_cast<unsigned char>(choice)});Sleep(230);
                auto mode=link.Query(32,3);
                Require(mode.size()==1 && mode[0]==choice,L"耳机未确认降噪模式，请重试");
            }
            if(action==103) {
                Require(std::find(fresh.presets.begin(),fresh.presets.end(),choice)!=fresh.presets.end(),L"耳机未确认预设，请重新同步");
                link.Preset(choice);
            }
            if(action==104) {
                Require(ValidCurve(draft) && fresh.curve==original,L"耳机曲线已变化，请先重新读取");
                link.Send(5,6,draft);Sleep(260);
                Require(link.Query(5,5,{0,4})==draft,L"曲线回读不一致，请重新读取后核对");
                link.Preset(63);
            }
            result->next=link.Load();result->ok=true;
            result->message=T(action==101?L"已读取耳机设置":L"操作完成并回读确认");
        } catch(const Failure& failure) {result->message=T(failure.key);}
          catch(...) {result->message=T(L"蓝牙连接失败");}
        PostMessage(window,Completed,0,reinterpret_cast<LPARAM>(result.release()));
    }).detach();
}
void BuildControls() {
    if(font)DeleteObject(font);
    font=CreateFont(-Scale(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    Label(L"MOONDROP EDGE 2 · Windows 耳机控制面板",20,16,590,24);
    languageCombo=Control(L"COMBOBOX",L"",105,Scale(620),Scale(12),Scale(160),Scale(220),CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL);
    for(auto name:{L"简体中文",L"English",L"日本語",L"한국어"})SendMessage(languageCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    SendMessage(languageCombo,CB_SETCURSEL,language,0);
    Button(L"读取设置",101,20,52,165);
    statusLabel=Control(L"STATIC",T(L"请先读取耳机设置").c_str(),108,Scale(200),Scale(52),Scale(580),Scale(58));
    Label(L"环境声",20,120,160,25);
    modeCombo=Control(L"COMBOBOX",L"",0,Scale(200),Scale(116),Scale(340),Scale(240),CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL);
    Button(L"应用模式",102,560,115,220);
    Label(L"内置预设",20,166,160,25);
    presetCombo=Control(L"COMBOBOX",L"",0,Scale(200),Scale(162),Scale(340),Scale(240),CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL);
    Button(L"应用预设",103,560,161,220);
    Label(L"五段参数均衡器",20,216,470,26);
    Label(L"频率  ·  Hz",135,255,185,25);Label(L"增益  ·  dB",345,255,185,25);Label(L"Q 值",555,255,180,25);
    for(int i=0;i<5;i++) {
        Label((i==0?L"1":i==1?L"2":i==2?L"3":i==3?L"4":L"5"),40,292+i*38,70,26);
        for(int j=0;j<3;j++)editors[i][j]=Control(L"EDIT",L"",0,Scale(135+j*210),Scale(288+i*38),Scale(185),Scale(28),ES_AUTOHSCROLL|WS_TABSTOP);
    }
    Label(L"前级  ·  dB",20,490,180,26);
    preampEdit=Control(L"EDIT",L"",0,Scale(200),Scale(486),Scale(120),Scale(28),ES_AUTOHSCROLL|WS_TABSTOP);
    Button(L"写入耳机",104,560,484,220);
    Label(L"频率 20–20000 Hz，增益 −12 至 +3 dB，Q 值 0.2–10，前级 −12 至 0 dB。",20,536,760,46);
    Button(L"打开蓝牙设置",106,20,593,230);Button(L"关于",107,640,593,140);
    FillCombos();EnableActions();ShowState();
}
LRESULT CALLBACK WindowProcedure(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_CREATE){window=hwnd;BuildControls();return 0;}
    if(message==WM_COMMAND) {
        int id=LOWORD(w);
        if(id==105 && HIWORD(w)==CBN_SELCHANGE && !busy) {
            language=static_cast<int>(SendMessage(languageCombo,CB_GETCURSEL,0,0));
            auto value=std::to_wstring(language);
            bool saved=WritePrivateProfileString(L"Appearance",L"Language",value.c_str(),settingsPath.c_str())!=0;
            for(auto caption:captions)Text(caption.control,T(caption.key));
            FillCombos();Text(statusLabel,T(saved?L"请先读取耳机设置":L"设置文件无法保存"));return 0;
        }
        if(id==106){ShellExecute(hwnd,L"open",L"ms-settings:bluetooth",nullptr,nullptr,SW_SHOWNORMAL);return 0;}
        if(id==107){MessageBox(hwnd,(std::wstring(AppTitle)+L"\n\n"+SupportText()+L"\n\n"+T(L"作者  绘河-Huihe")+L"\n\n"+T(L"代码和非中文的翻译由AI生成。")+L"\n\n"+T(L"北溟鱼是面向水月雨 EDGE 2 的独立第三方 Windows 应用。它不属于 Windows 系统设置，也不代表微软、水月雨或任何设备销售方。本项目以非商业目的开发，由项目方免费提供，无须付费购买或激活。")).c_str(),T(L"关于").c_str(),MB_OK);return 0;}
        if(busy)return 0;
        if(id==101)Run(id);
        if(id==102)Run(id,static_cast<int>(SendMessage(modeCombo,CB_GETCURSEL,0,0)));
        if(id==103) {
            auto index=SendMessage(presetCombo,CB_GETCURSEL,0,0);
            if(index>=0 && static_cast<size_t>(index)<state.presets.size())Run(id,state.presets[index]);
        }
        if(id==104)try {
            Require(ValidCurve(state.curve),L"请先读取耳机设置");
            Bytes draft=state.curve;
            double preamp=Input(preampEdit);
            Require(preamp>=-12 && preamp<=0,L"请检查各频段参数");
            Put16(draft,2,static_cast<int>(std::round(preamp*60)));
            for(size_t i=0;i<5;i++){
                double hz=Input(editors[i][0]),gain=Input(editors[i][1]),q=Input(editors[i][2]);
                Require(hz>=20 && hz<=20000 && std::floor(hz)==hz && gain>=-12 && gain<=3 && q>=0.2 && q<=10,L"请检查各频段参数");
                Put16(draft,4+7*i,static_cast<int>(hz));Put16(draft,6+7*i,static_cast<int>(std::round(q*4096)));
                Put16(draft,9+7*i,static_cast<int>(std::round(gain*60)));
            }
            if(MessageBox(hwnd,T(L"写入会覆盖自定义曲线，是否继续？").c_str(),AppTitle,MB_YESNO|MB_ICONQUESTION)==IDYES)Run(id,-1,draft);
        }catch(const Failure& f){Text(statusLabel,T(f.key));}
        return 0;
    }
    if(message==Completed){
        std::unique_ptr<Outcome> result(reinterpret_cast<Outcome*>(l));
        busy=false;state=result->ok?result->next:State{};
        EnableActions();ShowState();
        auto text=result->message;
        if(result->ok)text+=L"\nFirmware "+state.firmware+L" · "+std::to_wstring(state.battery)+L"%";
        Text(statusLabel,text);
        if(closing)DestroyWindow(hwnd);
        return 0;
    }
    if(message==WM_CLOSE){
        if(busy){closing=true;ShowWindow(hwnd,SW_HIDE);}else DestroyWindow(hwnd);
        return 0;
    }
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    if(message==WM_DPICHANGED){
        dpi=HIWORD(w);auto rect=reinterpret_cast<RECT*>(l);
        SetWindowPos(hwnd,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,SWP_NOZORDER);
        for(auto item:widgets)DestroyWindow(item);
        widgets.clear();captions.clear();BuildControls();return 0;
    }
    return DefWindowProc(hwnd,message,w,l);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int show) {
    if(wcscmp(args,L"--self-test")==0){
        Bytes sample{0,4,255,64};
        for(int i=0;i<5;i++){sample.insert(sample.end(),{0,70,16,0,0,0,180});}
        auto packet=Frame(5,6,sample);
        if(!ValidCurve(sample)||packet.size()!=47||packet[3]!=39||packet[6]!=10||packet[7]!=6)return 1;
        if(static_cast<int16_t>(Read16(sample,2))!=-192)return 2;
        Put16(sample,9,-156);
        return static_cast<int16_t>(Read16(sample,9))==-156?0:3;
    }
    WSADATA ws{};if(WSAStartup(MAKEWORD(2,2),&ws)!=0)return 1;
    wchar_t path[32768];GetModuleFileName(nullptr,path,32768);
    settingsPath=path;settingsPath=settingsPath.substr(0,settingsPath.find_last_of(L"\\/")+1)+L"UserSettings.ini";
    language=std::clamp(static_cast<int>(GetPrivateProfileInt(L"Appearance",L"Language",0,settingsPath.c_str())),0,3);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};InitCommonControlsEx(&controls);
    WNDCLASSEX cls{};cls.cbSize=sizeof(cls);cls.hInstance=instance;cls.lpfnWndProc=WindowProcedure;
    cls.lpszClassName=L"BeimingyuLiteui";cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
    cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);cls.hIcon=LoadIcon(instance,MAKEINTRESOURCE(1));cls.hIconSm=cls.hIcon;
    RegisterClassEx(&cls);
    HDC dc=GetDC(nullptr);dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);
    RECT rect{0,0,Scale(800),Scale(645)};
    DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    AdjustWindowRectEx(&rect,style,FALSE,0);
    HWND main=CreateWindowEx(WS_EX_CONTROLPARENT,cls.lpszClassName,AppTitle,style,
        CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,instance,nullptr);
    ShowWindow(main,show);
    MSG msg;
    while(GetMessage(&msg,nullptr,0,0)>0)if(!IsDialogMessage(main,&msg)){TranslateMessage(&msg);DispatchMessage(&msg);}
    DeleteObject(font);WSACleanup();return 0;
}
