param([string]$ToolDirectory)
$ErrorActionPreference='Stop'
$env:PATH="C:\msys64\ucrt64\bin;$env:PATH"
$flags=@()
if ($ToolDirectory){$flags+="-B$ToolDirectory/"}
$stage=Join-Path ([IO.Path]::GetTempPath()) ("preme-build-"+[guid]::NewGuid())
New-Item -ItemType Directory $stage|Out-Null
Push-Location $stage
try {
    & "$PSScriptRoot\icon.ps1" -Output "$stage\PremeNative.ico"
    & g++.exe @flags -E -x c -DRC_INVOKED "$PSScriptRoot\PremeNative.rc" -o app.i
    if ($LASTEXITCODE){throw 'Resource preprocessing failed'}
    & windres.exe --preprocessor=more.com -J rc -O coff app.i app.o
    if ($LASTEXITCODE){throw 'Resource compilation failed'}
    & g++.exe @flags -std=c++17 -Os -Wall -Wextra -Werror -municode -mwindows -static -s "-Wl,--dynamicbase,--nxcompat,--high-entropy-va" $PSScriptRoot\corners.cpp app.o -o "$PSScriptRoot\PremeNative.exe" -ldwmapi -lshell32 -lgdi32 -ladvapi32 -lole32 -luuid -lversion -lhid -loleaut32 -liphlpapi -lgdiplus
    if ($LASTEXITCODE){throw 'Preme Native build failed'}
} finally {
    Pop-Location
    foreach($file in 'app.i','app.o','PremeNative.ico'){
        $item=Join-Path $stage $file
        if(Test-Path -LiteralPath $item){Remove-Item -LiteralPath $item}
    }
    if(!(Get-ChildItem -LiteralPath $stage -Force)){Remove-Item -LiteralPath $stage}
}
