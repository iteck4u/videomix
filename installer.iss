; Inno Setup — trình cài đặt Hải Tú Event (Windows).
; Chạy qua package.ps1 (đã dựng sẵn thư mục dist\HaiTuEvent).

#define AppName "HTE ProPlayer"
#define AppVersion "0.8.1"
#define AppExe "hai_tu_event.exe"

[Setup]
AppId={{9F2B7C64-4B1E-4E5A-9C3D-A1B2C3D40007}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Hai Tu Event
; Cài theo từng người dùng, không cần quyền admin (kỹ thuật viên tự cài trên máy sự kiện).
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
DefaultDirName={autopf}\Hai Tu Event
DisableProgramGroupPage=yes
OutputDir=dist
OutputBaseFilename=HaiTuEventSetup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=resources\icon.ico
UninstallDisplayIcon={app}\{#AppExe}

[Files]
Source: "dist\HaiTuEvent\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Registry]
; Gắn đuôi .phatnhac với app (theo người dùng, không cần admin) -> bấm đúp là mở.
Root: HKCU; Subkey: "Software\Classes\.phatnhac"; ValueType: string; ValueName: ""; ValueData: "HaiTuEvent.Project"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\HaiTuEvent.Project"; ValueType: string; ValueName: ""; ValueData: "Dự án phát nhạc HTE ProPlayer"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\HaiTuEvent.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"
Root: HKCU; Subkey: "Software\Classes\HaiTuEvent.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Tạo lối tắt ngoài màn hình Desktop"; GroupDescription: "Lối tắt:"

[Run]
Filename: "{app}\{#AppExe}"; Description: "Chạy {#AppName} ngay"; Flags: nowait postinstall skipifsilent
