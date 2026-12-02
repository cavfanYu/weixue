param(
    [int]$Port = 8000,
    [string]$HostIp = ''
)

$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$bin  = Join-Path $root 'build\weather_clock.bin'
if (-not (Test-Path $bin)) {
    throw "Missing $bin . Run the build first (idf.py build)."
}

# Version comes from PROJECT_VER in CMakeLists.txt
$cmakePath = Join-Path $root 'CMakeLists.txt'
$cmake = Get-Content -Path $cmakePath -Raw
if ($cmake -notmatch 'set\(PROJECT_VER\s+"([^"]+)"\)') {
    throw "PROJECT_VER not found in $cmakePath"
}
$ver = $Matches[1]

# Pick the IPv4 of the interface holding the default route
if (-not $HostIp) {
    $route = Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue |
             Sort-Object RouteMetric | Select-Object -First 1
    if ($route) {
        $HostIp = (Get-NetIPAddress -AddressFamily IPv4 -InterfaceIndex $route.InterfaceIndex -ErrorAction SilentlyContinue |
                   Select-Object -First 1).IPAddress
    }
}
if (-not $HostIp) {
    throw "Cannot detect LAN IP. Pass it explicitly: -HostIp 192.168.1.20"
}

$otaDir = Join-Path $root 'ota_local'
New-Item -ItemType Directory -Force -Path $otaDir | Out-Null
Copy-Item -Path $bin -Destination (Join-Path $otaDir 'weather_clock.bin') -Force

$hash = (Get-FileHash -Path $bin -Algorithm SHA256).Hash.ToLower()
$size = (Get-Item -Path $bin).Length
$url  = 'http://' + $HostIp + ':' + $Port + '/weather_clock.bin'

$json = '{"version":"' + $ver + '","url":"' + $url + '","sha256":"' + $hash + '","size":' + $size + '}'

# Must be UTF-8 without BOM, otherwise the device JSON parser fails
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$manifestPath = Join-Path $otaDir 'latest.json'
[System.IO.File]::WriteAllText($manifestPath, $json, $utf8NoBom)

Write-Host ''
Write-Host '  manifest:'
Write-Host ('    ' + $json)
Write-Host ''
Write-Host ('  publish dir : ' + $otaDir)
Write-Host ('  device will GET : http://' + $HostIp + ':' + $Port + '/latest.json')
Write-Host ''
Write-Host ('  current PROJECT_VER = ' + $ver)
Write-Host '  To ship a new version: bump PROJECT_VER in CMakeLists.txt, rebuild, rerun this script.'
Write-Host '  Same or lower version -> device reports "Already latest".'
Write-Host ''
Write-Host '  Allow the firewall prompt on first run (private network).'
Write-Host '  Press Ctrl+C to stop the server.'
Write-Host ''

$py = 'C:\Espressif\python_env\idf5.5_py3.13_env\Scripts\python.exe'
if (-not (Test-Path $py)) {
    $py = 'python'
}

& $py -m http.server $Port --bind 0.0.0.0 --directory $otaDir
