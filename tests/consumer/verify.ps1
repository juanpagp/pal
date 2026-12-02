param(
    [Parameter(Mandatory)][string]$Sdk,
    [ValidateSet("y","n")][string]$Graphics,
    [ValidateSet("y","n")][string]$PlatformSDL,
    [ValidateSet("debug","release")][string]$Mode,
    [string]$OpenGL
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$work = Join-Path ([IO.Path]::GetTempPath()) ("pal-consumer-" + [guid]::NewGuid())
New-Item -Type Directory $work | Out-Null
try {
    Copy-Item -Recurse $Sdk "$work/sdk"
    $env:PAL_SDK = "$work/sdk"
    New-Item -Type Directory "$work/app" | Out-Null
    Copy-Item "$PSScriptRoot/*.cpp","$PSScriptRoot/xmake.lua","$PSScriptRoot/CMakeLists.txt" "$work/app"
    Push-Location "$work/app"
    try {
        cmake -S . -B out -A x64 "-DCMAKE_PREFIX_PATH=$env:PAL_SDK;$env:SDL3_ROOT"
        cmake --build out --config $Mode
        if ($OpenGL) { Copy-Item "$OpenGL/*.dll" "out/$Mode" }
        & "./out/$Mode/scene-only.exe"
        & "./out/$Mode/consumer.exe"
        xmake f -P . -y -m $Mode "--graphics=$Graphics" "--platform_sdl=$PlatformSDL"
        xmake -P . -y
        $exe = Get-ChildItem build -Recurse -Filter consumer.exe | Select-Object -First 1
        if ($OpenGL) { Copy-Item "$OpenGL/*.dll" $exe.DirectoryName }
        xmake run -P . consumer
    } finally { Pop-Location }
} finally { Remove-Item -Recurse -Force $work }
