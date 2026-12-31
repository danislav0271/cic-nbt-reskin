<#
toolchain/build.ps1 - the CIC SH-4 toolchain in Docker (WSL2), from PowerShell.

  .\toolchain\build.ps1 image          build the cic-sh4 image (needs Docker Desktop running)
  .\toolchain\build.ps1 shell          interactive shell in the image, repo mounted at /work
  .\toolchain\build.ps1 run "<cmd>"    run one command in the image at /work
  .\toolchain\build.ps1 test           toolchain self test (hello program + module) -> build\sh4

Local inputs (never committed): an openqnx checkout (its folder `trunk`, in $env:OPENQNX) and four libraries of the car
in dumps\stick_v14\libs (RESOURCES.md).
#>
param([Parameter(Position = 0)][string]$Command = 'image', [Parameter(Position = 1)][string]$Arg = '')
$ErrorActionPreference = 'Stop'
$Repo    = Split-Path -Parent $PSScriptRoot
$OpenQnx = $env:OPENQNX
$CarLibs = @('dumps\stick_v14\libs\lib\libc.so.2', 'dumps\stick_v14\libs\lib\libm.so.2',
             'dumps\stick_v14\libs\usr\lib\libgf.so.1', 'dumps\stick_v14\libs\lib\libsocket.so.2')
$Image   = 'cic-sh4'

function Invoke-Docker([string[]]$DockerArgs) {
    # Docker writes progress to stderr; Windows PowerShell 5.1 would treat that as an error.
    $ErrorActionPreference = 'Continue'
    & docker @DockerArgs 2>&1 | ForEach-Object {
        if ($_ -is [System.Management.Automation.ErrorRecord]) { $_.Exception.Message } else { "$_" }
    } | Where-Object { $_ -ne 'System.Management.Automation.RemoteException' }
    if ($LASTEXITCODE -ne 0) { throw "docker $($DockerArgs[0]) failed ($LASTEXITCODE)" }
}

switch ($Command) {
    'image' {
        if (-not $OpenQnx) { throw 'Set $env:OPENQNX to the folder trunk of an openqnx checkout.' }
        $stage = Join-Path $Repo 'build\carlibs'
        New-Item -ItemType Directory -Force $stage | Out-Null
        Get-ChildItem $stage | Remove-Item -Force
        foreach ($l in $CarLibs) { Copy-Item (Join-Path $Repo $l) $stage }
        Invoke-Docker @('build', '-t', $Image,
            '--build-context', "qnx-libc-public=$OpenQnx\lib\c\public",
            '--build-context', "qnx-sys-public=$OpenQnx\services\system\public",
            '--build-context', "qnx-crt-sh=$OpenQnx\lib\c\startup\sh",
            '--build-context', "carlibs=$stage",
            (Join-Path $Repo 'toolchain'))
    }
    'shell' { Invoke-Docker @('run', '--rm', '-it', '-v', "${Repo}:/work", $Image, 'bash') }
    'run'   { Invoke-Docker @('run', '--rm', '-v', "${Repo}:/work", $Image, 'sh', '-c', $Arg) }
    'test' {
        Invoke-Docker @('run', '--rm', '-v', "${Repo}:/work", $Image, 'sh', '/work/toolchain/selftest.sh')
    }
    default { throw "unknown command $Command (image, shell, run, test)" }
}
