param([string]$ToolDirectory)
# Run the production updater in a disposable folder with its own singleton,
# notification icon and message loop. Never register global input hooks here.
$ErrorActionPreference='Stop'
$root=Join-Path ([IO.Path]::GetTempPath()) ("preme-setup-"+[guid]::NewGuid())
New-Item -Type Directory $root | Out-Null
$source=Join-Path $root 'PremeNative.exe'
$dest=Join-Path $root 'Preme Native.exe'
$log=Join-Path $root 'diagnostic.log'
function Invoke-SetupTest([int]$expect,[string]$argument='--install') {
    $process=Start-Process $source -ArgumentList $argument -Wait:$false -WindowStyle Hidden -PassThru
    if(!$process.WaitForExit(35000) -or $process.ExitCode -ne $expect) {
        # A misparsed switch can leave the isolated source running as a tray app.
        if(!$process.HasExited -and $process.Path -eq $source) {
            $process.Kill()
            $null=$process.WaitForExit(5000)
        }
        Get-Content $log -Tail 10
        throw "Unexpected setup result $($process.ExitCode), expected $expect"
    }
}
function Stop-SetupFixture {
    $running=Get-Process 'Preme Native' -ErrorAction SilentlyContinue | Where-Object Path -eq $dest
    if($running) {
        $signal=Start-Process $source -ArgumentList '--stop-fixture' -WindowStyle Hidden -PassThru
        if(!$signal.WaitForExit(3000) -or !$running.WaitForExit(5000)){throw 'Fixture did not close'}
    }
}
try {
    foreach($f in 'build.ps1','icon.ps1','PremeNative.rc','desk.h','taskbar.h','touchpad.h','scroll.h','guard.h','pace.h','feedback.h','rules.h','diagnostics.h','install.h','corners.cpp') {
        $s=[IO.File]::ReadAllText((Join-Path $PSScriptRoot $f))
        $s=$s.Replace('PremeCornersHost','PremeSetupFixtureHost').Replace('PremeNativeInstance','PremeFixtureInstance').Replace('PremeNativeSetup','PremeFixtureSetup')
        if($f -eq 'diagnostics.h'){
            $s=$s.Substring(0,$s.IndexOf('    if(FAILED(SHGetFolderPathW'))+'    GetModuleFileNameW(nullptr,dir,MAX_PATH); *wcsrchr(dir,92)=0;'+$s.Substring($s.IndexOf('    swprintf_s(file'))
        }
        if($f -eq 'corners.cpp'){
            $s=$s.Replace('    if (!lstrcmpW(args,L"--test"))', '    if(!lstrcmpW(args,L"--stop-fixture")){if(HWND w=setup::manager())PostMessageW(w,WM_CLOSE,0,0);return 0;} if (!lstrcmpW(args,L"--test"))')
            $s=$s.Substring(0,$s.IndexOf('    HRESULT hr=SHGetFolderPathW'))+'    lstrcpyW(programs,source); *wcsrchr(programs,92)=0;'+$s.Substring($s.IndexOf('    swprintf_s(destination'))
            $s=$s.Substring(0,$s.IndexOf('    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);',$s.IndexOf('int WINAPI wWinMain')))+'
    if(GetFileAttributesW(L"fail-once")!=INVALID_FILE_ATTRIBUTES && DeleteFileW(L"fail-once"))return 75;
    (void)preferences;(void)mouseButton;(void)activated;(void)moved;(void)guard::startup;(void)pad::startup;
    tray.hIcon=makeIcon();
    addTray();
    MSG m;
    while(GetMessageW(&m,nullptr,0,0)>0)DispatchMessageW(&m);
    return 0;
}'
        }
        [IO.File]::WriteAllText((Join-Path $root $f),$s)
    }
    & (Join-Path $root 'build.ps1') -ToolDirectory $ToolDirectory
    [IO.File]::WriteAllText($log,('x'*131072))
    Invoke-SetupTest 0
    if(!(Test-Path "$log.1")){throw 'Log rotation'}
    'Clean install, tray readiness and log rotation passed'
    Invoke-SetupTest 0 '--install '
    'Running update with trailing whitespace passed'
    Stop-SetupFixture
    $stream=[IO.File]::Open($dest,'Open','Read','Read')
    try {Invoke-SetupTest 81} finally {$stream.Dispose()}
    if(!(Select-String 'replace failed code=(5|32)' $log)){throw 'Sharing violation missing'}
    'Locked file preserved with error code'
    Invoke-SetupTest 0
    $hash=(Get-FileHash $dest).Hash
    [IO.File]::AppendAllText($source,'new build')
    New-Item -Type File (Join-Path $root 'fail-once')|Out-Null
    Invoke-SetupTest 81
    if((Get-FileHash $dest).Hash -ne $hash -or !(Select-String 'rollback completed' $log) -or
       !(Get-Process 'Preme Native' | Where-Object Path -eq $dest)){throw 'Rollback failed'}
    'Failed launch rolled back and old app restarted'
    Stop-SetupFixture
    [IO.File]::WriteAllText($dest,'unrelated')
    Invoke-SetupTest 81
    if([IO.File]::ReadAllText($dest) -ne 'unrelated'){throw 'Unrelated file modified'}
    if(Get-ChildItem $root -Filter '*.tmp'){throw 'Staging files left behind'}
    'Unrelated file protected and temporary files cleaned'
} finally {
    if(Test-Path $source){Stop-SetupFixture}
    if((Split-Path $root -Parent) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and (Split-Path $root -Leaf) -like 'preme-setup-*'){
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
