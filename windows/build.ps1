# Builds the port on Windows 10 or 11, inside WSL, the Linux that comes with Windows.
#
#   build.cmd <folder with your game>            everything; steps that are done already are left out
#   build.cmd <folder with your game> <steps>    only these, made again: tools code shaders nro package
#   build.cmd nogame tools                       what needs no game: does this PC have everything?
#
# The first run makes a Linux of its own for this, "lego-movie-nx" (Arch Linux, from Microsoft's list), and installs the
# compilers in it. Nothing else on the PC changes. The result is the folder "sdcard" next to build.cmd.
# To remove that Linux with everything in it:  wsl --unregister lego-movie-nx

$Distro = 'lego-movie-nx'
$Repo = Split-Path -Parent $PSScriptRoot
$env:WSL_UTF8 = '1'  # plain text from wsl.exe

function Stop-Build($Text) {
    Write-Host ''
    Write-Host $Text -ForegroundColor Yellow
    exit 1
}

$Game = "$($args[0])".Trim('"')
$Steps = @($args | Select-Object -Skip 1)
if (-not $Game) {
    Add-Type -AssemblyName System.Windows.Forms
    $Dialog = New-Object System.Windows.Forms.FolderBrowserDialog
    $Dialog.Description = 'The folder with your game: default.xex, GAME.DAT, GAME.HDR, GAME0.*, GAME1.*'
    if ($Dialog.ShowDialog() -ne 'OK') { exit 1 }
    $Game = $Dialog.SelectedPath
}
if ($Game -ne 'nogame') {
    foreach ($File in 'default.xex', 'GAME.DAT', 'GAME.HDR') {
        if (-not (Test-Path -LiteralPath (Join-Path $Game $File))) { Stop-Build "There is no $File in $Game" }
    }
    $Game = (Resolve-Path -LiteralPath $Game).ProviderPath
}

$Version = (& wsl.exe --version | Out-String)
if ($LASTEXITCODE -ne 0 -or $Version -notmatch '(\d+)\.(\d+)\.(\d+)') {
    Stop-Build ("WSL is not installed. Start PowerShell as administrator, run`n`n    wsl --install --no-distribution`n`n" +
        'then restart Windows and start build.cmd again.')
}
if ([version]$Matches[0] -lt [version]'2.4.4') {
    Stop-Build "WSL $($Matches[0]) is too old. Run`n`n    wsl --update`n`nand start build.cmd again."
}

$Known = @(& wsl.exe --list --quiet | ForEach-Object { "$_".Trim() })
if ($Known -notcontains $Distro) {
    Write-Host 'Making a Linux for the build (once, a few minutes)'
    & wsl.exe --install archlinux --name $Distro --no-launch
    if ($LASTEXITCODE -ne 0) {
        Stop-Build ("Windows could not make the Linux (the message is above). If it speaks of virtualization, turn that on in " +
            "the PC's BIOS settings.")
    }
}

$env:PORT_GAME = $Game
$env:WSLENV = $(if ($Game -eq 'nogame') { 'PORT_GAME' } else { 'PORT_GAME/p' }) + $(if ($env:WSLENV) { ":$env:WSLENV" })
& wsl.exe -d $Distro -u root --cd $Repo -- bash windows/in-wsl.sh @Steps
$Result = $LASTEXITCODE
if ($Result -ne 0) { Stop-Build 'The build stopped: the reason is above. Start build.cmd again to go on from there.' }
if ($Game -ne 'nogame') { Write-Host "Done: copy the folder 'switch' in $Repo\sdcard to the SD card." -ForegroundColor Green }
exit 0
