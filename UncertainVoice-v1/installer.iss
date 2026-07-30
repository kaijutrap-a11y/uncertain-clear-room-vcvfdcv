; Uncertain Voice - installeur VST3 Windows 64 bits
; Compile par le workflow avec :
;   /DAppVersion= /DSrcDir= /DOutName= /DOutDir=
;
; Installe dans le dossier VST3 STANDARD de Windows :
;   C:\Program Files\Common Files\VST3
; C'est l'emplacement scanne par defaut par Mixcraft ET FL Studio.

#define AppName "Uncertain Voice"

[Setup]
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Uncertain
AppPublisherURL=https://uncertain.fr
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
OutputBaseFilename={#OutName}
OutputDir={#OutDir}
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayName={#AppName}
WizardStyle=modern

[Files]
Source: "{#SrcDir}\*"; DestDir: "{commoncf64}\VST3\{#AppName}.vst3"; \
    Flags: recursesubdirs createallsubdirs ignoreversion

[Messages]
SetupWindowTitle=Installation - {#AppName}
FinishedLabel=Uncertain Voice est installe.%n%nOuvre Mixcraft ou FL Studio et relance un scan des plugins : il apparaitra dans la liste VST3.

[Code]
// Nettoie une eventuelle ancienne version avant de reinstaller
procedure CurStepChanged(CurStep: TSetupStep);
var
  OldDir: String;
begin
  if CurStep = ssInstall then
  begin
    OldDir := ExpandConstant('{commoncf64}\VST3\{#AppName}.vst3');
    if DirExists(OldDir) then
      DelTree(OldDir, True, True, True);
  end;
end;
