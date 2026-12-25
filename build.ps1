param([string]$Compiler = "g++", [string]$ResourceCompiler = "windres")
$ErrorActionPreference = "Stop"
Push-Location $PSScriptRoot
try {
    $null = New-Item -ItemType Directory -Force dist,obj
    & $ResourceCompiler -I . app.rc -O coff -o obj/app.o
    if ($LASTEXITCODE -ne 0) { throw "Resource compilation failed" }
    # Some MinGW distributions inject their own manifest, conflicting with app.rc.
    $specs = (& $Compiler -dumpspecs) -join [Environment]::NewLine
    $specs = $specs.Replace('%{!shared:%:if-exists(default-manifest.o%s)}', '')
    [IO.File]::WriteAllText((Join-Path $PSScriptRoot 'obj/compiler.specs'), $specs)
    & $Compiler '-specs=obj/compiler.specs' '-std=c++17' -O2 -s -municode -mwindows -static -static-libgcc -static-libstdc++ main.cpp obj/app.o -o dist/Beimingyu-Liteui-R1.0.exe -lws2_32 -lbthprops -lcomctl32 -lgdi32 -luser32 -lshell32
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
    Copy-Item LICENSE,THIRD_PARTY_NOTICES.md dist -Force
    Copy-Item ThirdParty dist -Recurse -Force
    Get-Item dist/Beimingyu-Liteui-R1.0.exe | Select-Object Name,Length
}
finally { Pop-Location }
