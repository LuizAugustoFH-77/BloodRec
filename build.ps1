#Requires -Version 5.1
$ErrorActionPreference = "Stop"

$vcvarsCandidates = @(
    "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\VC\Auxiliary\Build\vcvars64.bat"
)
$vcvars = $vcvarsCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $vcvars) {
    throw "vcvars64.bat nao encontrado. Instale o Visual Studio C++ Build Tools e o Windows SDK."
}

$llvmBin = "C:\Program Files\LLVM\bin"
$bloodBin = "$env:USERPROFILE\.blood\toolchains\v0.0.23\bin"

New-Item -ItemType Directory -Force -Path build | Out-Null
& "$llvmBin\llvm-rc.exe" /fo build/bloodrec.res native/bloodrec.rc
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmd /c "call `"$vcvars`" >nul 2>&1 && set PATH=$llvmBin;$bloodBin;%PATH% && blood.exe check && blood.exe lint && blood.exe test && blood.exe build bloodrec.main -o BloodRec.exe"
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
& .\native\embed-resources.ps1 -Executable .\BloodRec.exe -ResourceFile .\build\bloodrec.res
Write-Host "Build concluido: BloodRec.exe ($((Get-Item .\BloodRec.exe).Length) bytes)" -ForegroundColor Green
