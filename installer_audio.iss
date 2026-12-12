; Inno Setup — trình cài đặt HTE ProPlayer Audio (bản chỉ âm thanh) để CÀI THỬ.
; Bản bán chính thức đi qua Microsoft Store (.msix). Cài bằng file này thì không
; có giấy phép Store, nên app chạy bình thường, không khoá dùng thử.
; Thư mục cài, tên, AppId riêng -> cài song song với HTE ProPlayer đầy đủ.
; Workflow windows-audio.yml dựng sẵn dist\HTEAudio rồi chạy ISCC installer_audio.iss.

#define AppName "HTE ProPlayer Audio"
#define AppVersion "0.8.1"
#define AppExe "HTEAudio.exe"

[Setup]
AppId={{28342816-9E4A-4DBA-AE7F-A2B444D01DAE}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Hai Tu Event
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
DefaultDirName={autopf}\HTE ProPlayer Audio
DisableProgramGroupPage=yes
OutputDir=dist
OutputBaseFilename=HTEAudioSetup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
SetupIconFile=resources\icon.ico
UninstallDisplayIcon={app}\{#AppExe}
UninstallDisplayName={#AppName}

[Files]
Source: "dist\HTEAudio\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Registry]
; .phatnhac: thêm vào "Mở bằng"; chỉ đặt làm mặc định nếu máy chưa có app nào nhận
; đuôi này (không giành của bản HTE đầy đủ).
Root: HKCU; Subkey: "Software\Classes\.phatnhac"; ValueType: string; ValueName: ""; ValueData: "HTEAudio.Project"; Flags: createvalueifdoesntexist
Root: HKCU; Subkey: "Software\Classes\.phatnhac\OpenWithProgids"; ValueType: string; ValueName: "HTEAudio.Project"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\HTEAudio.Project"; ValueType: string; ValueName: ""; ValueData: "Dự án HTE ProPlayer Audio"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\HTEAudio.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExe},0"
Root: HKCU; Subkey: "Software\Classes\HTEAudio.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExe}"" ""%1"""

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Tạo lối tắt ngoài màn hình Desktop"; GroupDescription: "Lối tắt:"

[Run]
Filename: "{app}\{#AppExe}"; Description: "Chạy {#AppName} ngay"; Flags: nowait postinstall skipifsilent
