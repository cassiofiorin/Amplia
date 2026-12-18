; Instalador do Amplia para Windows (Inno Setup 6).
;
; O conteúdo de {#SourceDir} é a pasta que o build deixa pronta (executável + as DLLs
; que o windeployqt copiou). Gerar com:
;   iscc /DMyAppVersion=1.4.0 /DSourceDir=...\dist\windows\Amplia packaging\windows\amplia.iss
;
; Instalação por usuário (PrivilegesRequired=lowest): sem UAC nenhum. É o que permite o
; atualizador do próprio app trocar os arquivos sem pedir senha — em Program Files
; cada atualização precisaria de elevação.

#ifndef MyAppVersion
  #define MyAppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\windows\Amplia"
#endif

#define MyAppName "Amplia"
#define MyAppPublisher "Cássio Fiorin"
#define MyAppURL "https://github.com/cassiofiorin/amplia"
#define MyAppExeName "amplia.exe"

[Setup]
AppId={{7F1B6A9E-2C7A-4D6E-9C1B-6E0B5F2D4A11}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesInstallIn64BitMode=x64compatible
ArchitecturesAllowed=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=Amplia-{#MyAppVersion}-x86_64-setup
SetupIconFile=amplia.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\..\COPYING
MinVersion=10.0
ChangesAssociations=yes

; O Inno não traz mensagem nativa "AssocChange" (só AssocFileExtension); define a
; descrição do grupo de tarefas de associação.
[CustomMessages]
AssocChange=Associar arquivos de áudio

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "associate"; Description: "{cm:AssocFileExtension,{#MyAppName},.mp3}"; GroupDescription: "{cm:AssocChange}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; ProgID do Amplia, com um verbo "Abrir" que passa o arquivo como argumento.
Root: HKCU; Subkey: "Software\Classes\Amplia.AudioFile"; ValueType: string; ValueName: ""; ValueData: "Arquivo de áudio do Amplia"; Flags: uninsdeletekey; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\Amplia.AudioFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#MyAppExeName},0"; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\Amplia.AudioFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#MyAppExeName}"" ""%1"""; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.ogg\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.opus\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKCU; Subkey: "Software\Classes\.wma\OpenWithProgids"; ValueType: string; ValueName: "Amplia.AudioFile"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Nada: a biblioteca e as preferências do usuário ficam em %APPDATA%\Amplia e são
; preservadas de propósito. Quem quiser apagar, apaga a pasta à mão.
