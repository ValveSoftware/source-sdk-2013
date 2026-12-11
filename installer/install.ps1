<#
.SYNOPSIS
    Installs or updates the mod on Windows, or only adds songs.

.DESCRIPTION
    First asks whether to install/update the mod or only add songs to an
    installed mod. Installing:
    1. Asks Steam to install Source SDK Base 2013 Multiplayer if it isn't installed.
    2. Downloads the mod from the latest GitHub release.
    3. Unzips it into Steam's sourcemods folder. Files you've added (like your
       config.cfg) are left alone; files from the release are replaced.
    4. Optionally copies rhythm minigame songs (StepMania .sm songs) from a
       folder you pick into the mod.

    Run it through install.bat, or:
        powershell -ExecutionPolicy Bypass -File install.ps1

    Added for this mod; not part of Valve's Source SDK.
#>

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # the progress bar makes Invoke-WebRequest very slow

$Repo = 'bharp8/game'
$ModFolder = 'mod_hl2mp'
$SdkAppId = 243750
$ZipUrl = "https://github.com/$Repo/releases/latest/download/mod_hl2mp.zip"

# Windows PowerShell 5.1 defaults to old TLS versions that GitHub refuses.
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

function Get-SteamRegistry
{
    $steam = Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue
    if (-not $steam -or -not $steam.SteamPath)
    {
        throw "Couldn't find Steam. Install Steam, log in, and run this again."
    }
    return $steam
}

# Every Steam library folder, from steamapps\libraryfolders.vdf.
function Get-SteamLibraries([string]$SteamRoot)
{
    $libraries = @($SteamRoot)
    $vdf = Join-Path $SteamRoot 'steamapps\libraryfolders.vdf'
    if (Test-Path $vdf)
    {
        foreach ($match in [regex]::Matches((Get-Content $vdf -Raw), '"path"\s+"([^"]+)"'))
        {
            $libraries += $match.Groups[1].Value -replace '\\\\', '\'
        }
    }
    return $libraries | Select-Object -Unique
}

function Test-SdkInstalled([string[]]$Libraries)
{
    foreach ($library in $Libraries)
    {
        if (Test-Path (Join-Path $library "steamapps\appmanifest_$SdkAppId.acf"))
        {
            return $true
        }
    }
    return $false
}

# Asks for a folder with Windows' folder picker. Returns $null if cancelled.
function Select-Folder([string]$Description)
{
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
    $dialog.Description = $Description
    $owner = New-Object System.Windows.Forms.Form -Property @{ TopMost = $true }   # keeps the picker in front of this window
    try
    {
        if ($dialog.ShowDialog($owner) -eq [System.Windows.Forms.DialogResult]::OK)
        {
            return $dialog.SelectedPath
        }
        return $null
    }
    finally
    {
        $owner.Dispose()
        $dialog.Dispose()
    }
}

# Copies every song under $Source (one song's folder, or a folder of songs or packs) into the mod.
# A song is a folder with a .sm chart. The game reads songs\<name>\<name>.sm and plays the
# music (.mp3 or .wav) from sound\songs\<name>\, where <name> is the song's folder name.
function Import-Songs([string]$Source, [string]$ModDir)
{
    $count = 0
    $songFolders = Get-ChildItem -LiteralPath $Source -Filter '*.sm' -File -Recurse | Group-Object DirectoryName
    foreach ($song in $songFolders)
    {
        $chart = $song.Group[0]
        $name = $chart.Directory.Name
        $chartDir = Join-Path $ModDir "songs\$name"
        $musicDir = Join-Path $ModDir "sound\songs\$name"
        New-Item -ItemType Directory -Force -Path $chartDir, $musicDir | Out-Null

        Copy-Item -LiteralPath $chart.FullName -Destination (Join-Path $chartDir "$name.sm") -Force
        $music = @(Get-ChildItem -LiteralPath $chart.DirectoryName -File | Where-Object { $_.Extension -in '.mp3', '.wav' })
        $music | Copy-Item -Destination $musicDir -Force

        # Pre-cut clips (from tools/make_rhythm_clips.py) let the game start the song at a random point.
        $clips = Join-Path $chart.DirectoryName 'clips'
        if (Test-Path -LiteralPath $clips -PathType Container)
        {
            $clipsDest = Join-Path $musicDir 'clips'
            if (Test-Path -LiteralPath $clipsDest) { Remove-Item -LiteralPath $clipsDest -Recurse -Force }
            Copy-Item -LiteralPath $clips -Destination $clipsDest -Recurse -Force
        }

        if ($music.Count -eq 0)
        {
            Write-Host "  $name (no .mp3 or .wav, so it plays without music; the game can't play .ogg)" -ForegroundColor Yellow
        }
        else
        {
            Write-Host "  $name"
        }
        $count++
    }
    return $count
}

# Lets the player pick a folder and copies the songs in it into the mod.
function Add-SongsFromFolder([string]$ModDir)
{
    $folder = Select-Folder 'Pick a song folder: one song, or a folder full of songs (StepMania .sm songs).'
    if (-not $folder)
    {
        Write-Host 'No folder picked; skipping songs.'
        return
    }

    Write-Host "Copying songs from $folder ..."
    $count = Import-Songs $folder $ModDir
    Write-Host "Added $count song(s)."
}

try
{
    $steam = Get-SteamRegistry
    $steamRoot = $steam.SteamPath -replace '/', '\'
    $sourceMods = $steam.SourceModInstallPath
    if (-not $sourceMods)
    {
        $sourceMods = Join-Path $steamRoot 'steamapps\sourcemods'
    }
    $modDir = Join-Path $sourceMods $ModFolder

    Write-Host 'What do you want to do?'
    Write-Host '  1) Install or update the mod'
    Write-Host '  2) Only add songs for the rhythm minigame'
    $choice = Read-Host 'Pick 1 or 2 (default 1)'
    if ("$choice".Trim() -eq '2')
    {
        if (-not (Test-Path -LiteralPath $modDir))
        {
            throw "The mod isn't installed yet ($modDir). Run this again and pick 1 first."
        }
        Add-SongsFromFolder $modDir
        Write-Host ''
        Write-Host 'Done! The new songs are used the next time the game starts.'
        exit 0
    }

    if (Test-SdkInstalled (Get-SteamLibraries $steamRoot))
    {
        Write-Host 'Source SDK Base 2013 Multiplayer is already installed.'
    }
    else
    {
        Write-Host 'Asking Steam to install Source SDK Base 2013 Multiplayer (free). Accept the install in the Steam window.'
        Start-Process "steam://install/$SdkAppId"
    }

    $zip = Join-Path $env:TEMP 'mod_hl2mp.zip'
    Write-Host "Downloading the latest release from github.com/$Repo ..."
    Invoke-WebRequest -UseBasicParsing -Uri $ZipUrl -OutFile $zip

    New-Item -ItemType Directory -Force -Path $sourceMods | Out-Null
    Write-Host "Installing to $modDir ..."
    Expand-Archive -Path $zip -DestinationPath $sourceMods -Force
    Remove-Item $zip

    Write-Host ''
    $answer = Read-Host 'Add songs for the rhythm minigame from a folder on this PC? (y/N)'
    if ($answer -match '^\s*y')
    {
        Add-SongsFromFolder $modDir
    }

    Write-Host ''
    Write-Host 'Done! Restart Steam and the mod will show up in your library.'
    Write-Host 'If Steam is still installing Source SDK Base 2013 Multiplayer, let it finish first.'
}
catch
{
    Write-Host ''
    Write-Host "Install failed: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
