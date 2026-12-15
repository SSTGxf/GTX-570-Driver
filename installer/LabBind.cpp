// Isolated-lab diagnostic binding only. Never changes trust or reboots.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <cfg.h>
#include <algorithm>
#include <iterator>
#include "../include/gtx570/install_policy.h"
#include <newdev.h>
#include <initguid.h>
#include <devguid.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <cwchar>
#include <cwctype>
#include <stdexcept>
namespace fs = std::filesystem;
struct DeviceSet {
    HDEVINFO h;
    ~DeviceSet(){ if(h!=INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(h); }
};
static bool fail(const wchar_t* text) {
    const DWORD error=GetLastError();
    std::wcerr<<text<<L" (Windows error "<<error<<L")\n";
    return false;
}
static bool matches(const std::wstring& id) {
    return _wcsicmp(id.c_str(),L"PCI\\VEN_10DE&DEV_1081&CC_0300")==0 ||
           _wcsicmp(id.c_str(),L"PCI\\VEN_10DE&DEV_1086&CC_0300")==0;
}
static bool oemInf(const std::wstring& s) {
    if(s.size()<8 || _wcsnicmp(s.c_str(),L"oem",3)!=0 ||
       _wcsicmp(s.c_str()+s.size()-4,L".inf")!=0)return false;
    for(size_t i=3;i<s.size()-4;++i)if(s[i]<L'0'||s[i]>L'9')return false;
    return true;
}
static bool matchingDevice(HDEVINFO set, SP_DEVINFO_DATA& d) {
    wchar_t ids[4096]={};
    DWORD type=0, needed=0;
    for(DWORD prop : {SPDRP_HARDWAREID,SPDRP_COMPATIBLEIDS}) {
        if(!SetupDiGetDeviceRegistryPropertyW(set,&d,prop,&type,
            reinterpret_cast<PBYTE>(ids),sizeof(ids),&needed) ||
           type!=REG_MULTI_SZ || needed<2*sizeof(wchar_t) ||
           needed>sizeof(ids) || needed%sizeof(wchar_t))continue;
        size_t n=needed/sizeof(wchar_t);
        if(ids[n-1] || ids[n-2])continue;
        for(size_t i=0;i<n && ids[i];) {
            std::wstring id(ids+i);
            if(matches(id))return true;
            i+=id.size()+1;
        }
    }
    return false;
}
static bool primaryIsAmd() {
    if(GetSystemMetrics(SM_REMOTESESSION))return false;
    unsigned primary=0;
    for(DWORD i=0;;++i) {
        DISPLAY_DEVICEW dd={};dd.cb=sizeof(dd);
        if(!EnumDisplayDevicesW(nullptr,i,&dd,0))break;
        if(dd.StateFlags&DISPLAY_DEVICE_PRIMARY_DEVICE) {
            ++primary;
            if(!(dd.StateFlags&DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) ||
               _wcsnicmp(dd.DeviceID,L"PCI\\VEN_1002&",13)!=0)return false;
        }
    }
    return primary==1;
}
static bool selectTarget(HDEVINFO set,SP_DEVINFO_DATA& selected,std::wstring& id) {
    unsigned count=0;
    for(DWORD i=0;;++i) {
        SP_DEVINFO_DATA d={};d.cbSize=sizeof(d);
        if(!SetupDiEnumDeviceInfo(set,i,&d)) {
            if(GetLastError()!=ERROR_NO_MORE_ITEMS)return fail(L"Device enumeration failed");
            break;
        }
        if(!matchingDevice(set,d))continue;
        wchar_t name[512]={};
        if(!SetupDiGetDeviceInstanceIdW(set,&d,name,512,nullptr))return fail(L"Cannot identify device");
        if(_wcsnicmp(name,L"PCI\\VEN_10DE&DEV_",17)!=0)return false;
        selected=d;id=name;++count;
    }
    return count==1;
}
static std::wstring driverValue(HDEVINFO set,SP_DEVINFO_DATA& d,const wchar_t* name) {
    HKEY key=SetupDiOpenDevRegKey(set,&d,DICS_FLAG_GLOBAL,0,DIREG_DRV,KEY_QUERY_VALUE);
    if(key==INVALID_HANDLE_VALUE)return L"";
    wchar_t value[260]={};
    DWORD type=0,size=sizeof(value);
    LSTATUS rc=RegQueryValueExW(key,name,nullptr,&type,reinterpret_cast<LPBYTE>(value),&size);
    RegCloseKey(key);
    if(rc!=ERROR_SUCCESS || type!=REG_SZ || size<sizeof(wchar_t) ||
       size>sizeof(value) || size%sizeof(wchar_t) || value[size/sizeof(wchar_t)-1])return L"";
    return value;
}
static std::wstring currentInf(HDEVINFO set,SP_DEVINFO_DATA& d) { return driverValue(set,d,L"InfPath"); }
static bool providerIs(HDEVINFO set,SP_DEVINFO_DATA& d,const wchar_t* name) {
    return _wcsicmp(driverValue(set,d,L"ProviderName").c_str(),name)==0;
}
static bool healthy(SP_DEVINFO_DATA& d) {
    ULONG status=0,problem=0;
    CONFIGRET cr=CM_Get_DevNode_Status(&status,&problem,d.DevInst,0);
    std::wcout<<L"Device status="<<status<<L" problem="<<problem<<L" config-result="<<cr<<L"\\n";
    return cr==CR_SUCCESS && (status&DN_STARTED)!=0 && (status&DN_HAS_PROBLEM)==0 && problem==0;
}
static bool backupDriver(const std::wstring& original,const fs::path& folder) {
    if(!oemInf(original))return false;
    if(!fs::create_directory(folder))return false;
    wchar_t system[MAX_PATH]={};
    const UINT n=GetSystemDirectoryW(system,MAX_PATH);
    if(!n || n>=MAX_PATH)return false;
    const std::wstring exe=(fs::path(system)/L"pnputil.exe").wstring();
    std::wstring cmd=L"\""+exe+L"\" /export-driver "+original+L" \""+folder.wstring()+L"\"";
    STARTUPINFOW si={};si.cb=sizeof(si);PROCESS_INFORMATION pi={};
    if(!CreateProcessW(exe.c_str(),&cmd[0],nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))
        return fail(L"Backup process failed");
    CloseHandle(pi.hThread);
    DWORD wait=WaitForSingleObject(pi.hProcess,INFINITE),code=1;
    if(wait==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);
    if(code)return false;
    for(const auto& entry:fs::recursive_directory_iterator(folder))
        if(entry.is_regular_file() && _wcsicmp(entry.path().extension().c_str(),L".inf")==0)return true;
    return false;
}
static bool bind(HDEVINFO set,SP_DEVINFO_DATA& d,const fs::path& inf,bool restore,bool& pending) {
    pending=false;
    SP_DEVINSTALL_PARAMS_W params={};params.cbSize=sizeof(params);
    if(!SetupDiGetDeviceInstallParamsW(set,&d,&params))return fail(L"Read install parameters");
    params.Flags|=DI_ENUMSINGLEINF;
    if(inf.wstring().size()>=MAX_PATH)return false;
    if(wcscpy_s(params.DriverPath,MAX_PATH,inf.c_str()))return false;
    if(!SetupDiSetDeviceInstallParamsW(set,&d,&params))return fail(L"Set single INF search");
    if(!SetupDiBuildDriverInfoList(set,&d,SPDIT_COMPATDRIVER))return fail(L"Build compatible driver list");
    SP_DRVINFO_DATA_W info={};info.cbSize=sizeof(info);
    bool ok=false;
    if(SetupDiEnumDriverInfoW(set,&d,SPDIT_COMPATDRIVER,0,&info) &&
       _wcsicmp(info.ProviderName,restore?L"NVIDIA":L"Ferrox Project")==0 &&
       (restore || info.DriverVersion==0x0000000500060000ULL)) {
        SP_DRVINFO_DATA_W second={};second.cbSize=sizeof(second);
        if(!SetupDiEnumDriverInfoW(set,&d,SPDIT_COMPATDRIVER,1,&second) &&
           GetLastError()==ERROR_NO_MORE_ITEMS && primaryIsAmd()) {
            BOOL reboot=FALSE;
            ok=DiInstallDevice(nullptr,set,&d,&info,0,&reboot)!=FALSE;
            pending=reboot!=FALSE;
            if(!ok)fail(L"DiInstallDevice returned failure");
            if(reboot)std::wcout<<L"Windows requests a reboot. No automatic reboot will occur.\n";
        } else std::wcerr<<L"Ambiguous driver or primary display changed.\n";
    } else std::wcerr<<L"No unique matching driver from the required provider/version.\n";
    SetupDiDestroyDriverInfoList(set,&d,SPDIT_COMPATDRIVER);
    return ok;
}
static bool restoreOriginal(const std::wstring& id,const std::wstring& old,bool pending) {
    if(!oemInf(old) || !primaryIsAmd())return false;
    DeviceSet set{SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY,nullptr,nullptr,DIGCF_PRESENT)};
    SP_DEVINFO_DATA d={};std::wstring found;
    const bool exact=set.h!=INVALID_HANDLE_VALUE && selectTarget(set.h,d,found) && found==id;
    const bool original=exact && _wcsicmp(currentInf(set.h,d).c_str(),old.c_str())==0 && providerIs(set.h,d,L"NVIDIA");
    const bool ferrox=exact && providerIs(set.h,d,L"Ferrox Project");
    const auto action=fx_install_recovery(exact,original,ferrox,original && healthy(d),pending);
    if(action==FxInstallNoChange)return true;
    if(action!=FxInstallRestore)return false;
    wchar_t windows[MAX_PATH]={};
    UINT n=GetWindowsDirectoryW(windows,MAX_PATH);
    if(!n || n>=MAX_PATH)return false;
    const fs::path originalPath=fs::path(windows)/L"INF"/old;
    bool reboot=false;
    if(!fs::is_regular_file(originalPath) || !bind(set.h,d,originalPath,true,reboot) || reboot)return false;
    DeviceSet verify{SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY,nullptr,nullptr,DIGCF_PRESENT)};
    SP_DEVINFO_DATA check={};std::wstring actual;
    return primaryIsAmd() && verify.h!=INVALID_HANDLE_VALUE && selectTarget(verify.h,check,actual) &&
        actual==id && _wcsicmp(currentInf(verify.h,check).c_str(),old.c_str())==0 &&
        providerIs(verify.h,check,L"NVIDIA") && healthy(check);
}
static int inspect() {
    if(!primaryIsAmd()){std::wcout<<L"AMD primary display not verified.\n";return 3;}
    DeviceSet set{SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY,nullptr,nullptr,DIGCF_PRESENT)};
    SP_DEVINFO_DATA d={};std::wstring id;
    if(set.h==INVALID_HANDLE_VALUE || !selectTarget(set.h,d,id)){
        std::wcout<<L"Exactly one present matching GTX 570 required.\n";return 3;
    }
    std::wcout<<L"AMD primary verified.\nGTX 570: "<<id<<L"\nCurrent INF: "<<currentInf(set.h,d)<<L"\n";
    return providerIs(set.h,d,L"NVIDIA") && healthy(d)?0:3;
}
static bool sameFile(const fs::path& a,const fs::path& b) {
    if(!fs::is_regular_file(a) || !fs::is_regular_file(b) || fs::file_size(a)!=fs::file_size(b))return false;
    std::ifstream x(a,std::ios::binary),y(b,std::ios::binary);
    if(!x || !y)return false;
    return std::equal(std::istreambuf_iterator<char>(x),std::istreambuf_iterator<char>(),
                      std::istreambuf_iterator<char>(y),std::istreambuf_iterator<char>()) && !x.bad() && !y.bad();
}
static int unstage(const fs::path& inf) {
    // Never remove a selected driver. Restrict removal to a unique package
    // with an exact INF, SYS and CAT match in the Windows driver store.
    if(inspect()!=0 || !inf.is_absolute() || _wcsicmp(inf.filename().c_str(),L"Ferrox.inf")!=0)return 3;
    wchar_t windows[MAX_PATH]={};
    UINT n=GetWindowsDirectoryW(windows,MAX_PATH);
    if(!n || n>=MAX_PATH)return 3;
    fs::path selected;
    for(const auto& entry:fs::directory_iterator(fs::path(windows)/L"INF")) {
        const auto name=entry.path().filename().wstring();
        if(!oemInf(name) || !sameFile(inf,entry.path()))continue;
        wchar_t store[1024]={};
        if(!SetupGetInfDriverStoreLocationW(entry.path().c_str(),nullptr,nullptr,store,1024,nullptr))continue;
        const fs::path stored(store);
        if(!sameFile(inf,stored) ||
           !sameFile(inf.parent_path()/L"Ferrox.sys",stored.parent_path()/L"Ferrox.sys") ||
           !sameFile(inf.parent_path()/L"Ferrox.cat",stored.parent_path()/L"Ferrox.cat"))continue;
        if(!selected.empty()){std::wcerr<<L"Ambiguous staged package. No removal.\n";return 9;}
        selected=entry.path().filename();
    }
    if(selected.empty()){std::wcerr<<L"No unique exact staged package found. No removal.\n";return 9;}
    if(inspect()!=0)return 9;
    if(!SetupUninstallOEMInfW(selected.c_str(),0,nullptr)){fail(L"Non-forced package removal refused");return 9;}
    if(fs::exists(fs::path(windows)/L"INF"/selected)){std::wcerr<<L"Package removal unverified.\n";return 9;}
    std::wcout<<L"Exact Ferrox package removed.\n";
    return 0;
}
static int run(const fs::path& inf) {
    if(!primaryIsAmd()) { std::wcerr<<L"Requires a local AMD primary display. No changes.\n";return 3; }
    if(!inf.is_absolute() || !fs::is_regular_file(inf) ||
       _wcsicmp(inf.filename().c_str(),L"Ferrox.inf")!=0)return 3;
    DeviceSet set{SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY,nullptr,nullptr,DIGCF_PRESENT)};
    if(set.h==INVALID_HANDLE_VALUE)return 3;
    SP_DEVINFO_DATA target={};std::wstring id;
    if(!selectTarget(set.h,target,id)) {
        std::wcerr<<L"Requires exactly one present matching GTX 570. No changes.\n";return 3;
    }
    const auto old=currentInf(set.h,target);
    if(!oemInf(old) || !providerIs(set.h,target,L"NVIDIA") || !healthy(target)) {std::wcerr<<L"No exportable original OEM driver. No changes.\n";return 3;}
    const fs::path root=inf.parent_path().parent_path(), backup=root/L"original-driver-backup";
    std::wcout<<L"Target: "<<id<<L"\nOriginal: "<<old
        <<L"\nBackup: "<<backup.c_str()
        <<L"\nThe diagnostic intentionally fails StartDevice. Expect Code 10 and no output on this card."
        <<L"\nOnly proceed on an isolated, reviewed Windows lab with debugger and recovery."
        <<L"\nType BIND DIAGNOSTIC to export the original and attempt binding: ";
    std::wstring confirmation;std::getline(std::wcin,confirmation);
    if(confirmation!=L"BIND DIAGNOSTIC")return 4;
    if(!backupDriver(old,backup)) {std::wcerr<<L"Backup failed. No binding attempted.\n";return 5;}
    {
        std::wofstream record(root/L"binding-record.txt");
        record<<L"Target: "<<id<<L"\nOriginal INF: "<<old<<L"\nBackup: "<<backup.c_str()<<L"\n";
        if(!record)return 5;
    }
    // Fresh device set prevents using a stale selection after backup.
    DeviceSet fresh{SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY,nullptr,nullptr,DIGCF_PRESENT)};
    SP_DEVINFO_DATA now={};std::wstring nowId;
    if(fresh.h==INVALID_HANDLE_VALUE || !primaryIsAmd() ||
       !selectTarget(fresh.h,now,nowId) || nowId!=id || currentInf(fresh.h,now)!=old)return 5;
    bool pending=false;
    const bool ok=bind(fresh.h,now,inf,false,pending);
    // StartDevice intentionally refuses. Restore the previously selected
    // NVIDIA package even if Windows accepted the diagnostic binding.
    const bool restored=restoreOriginal(id,old,pending);
    {
        std::wofstream record(root/L"binding-record.txt",std::ios::app);
        record<<L"DiInstallDevice result: "<<(ok?L"accepted":L"failed")<<L"\n"
              <<L"Original driver restored and started: "<<(restored?L"verified":L"UNVERIFIED")<<L"\n";
    }
    std::wcout<<L"Binding attempt "<<(ok?L"accepted":L"failed")
        <<L". Diagnostic only. Collect debugger output.\n"
        <<(restored?L"Original NVIDIA driver verified.\n":L"RESTORATION UNVERIFIED. Follow BRINGUP.md; do not retry automatically.\n");
    return restored?(ok?0:6):8;
}
int wmain(int argc,wchar_t** argv) {
    if(argc==2 && std::wstring(argv[1])==L"--self-test")
        return matches(L"PCI\\VEN_10DE&DEV_1081&CC_0300") &&
            matches(L"pci\\ven_10de&dev_1086&cc_0300") &&
            !matches(L"PCI\\VEN_1002&DEV_1081&CC_0300") &&
            oemInf(L"oem42.inf") && !oemInf(L"oem.inf") &&
            !oemInf(L"oem1.inf.bak") ? 0:1;
    int result=2;
    try {
        if(argc==2 && std::wstring(argv[1])==L"--inspect")return inspect();
        if(argc==3 && std::wstring(argv[1])==L"--unstage")return unstage(fs::path(argv[2]));
        if(argc==2)result=run(fs::path(argv[1]));
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=7;}
    std::wcout<<L"\nPress Enter to close. No automatic retry or reboot.\n";
    std::wstring line;std::getline(std::wcin,line);
    return result;
}
